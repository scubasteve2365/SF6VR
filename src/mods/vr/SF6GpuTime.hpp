#pragma once

// SF6VR: GPU time per stereo pair for the PERF line (standards TECHNIQUES.md "Performance log lines").
// A timestamp is written on the game's command queue at every eye's present (after the game's own work for that eye).
// Logged: the GPU-side interval between the right-eye timestamps of consecutive pairs. When the GPU is the limit this is the
// GPU time per pair; when the CPU or the cap is the limit it includes GPU idle (then compare with the cap wait). Read back
// when the fence says so, never waited on. Not a pure busy time (PIX or PresentMon give that).

#include <array>
#include <atomic>
#include <cstdint>

#include <d3d12.h>
#include <wrl.h>
#include <spdlog/spdlog.h>

namespace sf6vr {
struct GpuTime {
    static GpuTime& get() {
        static GpuTime g{};
        return g;
    }

    static constexpr int N = 16;
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> heap{};
    Microsoft::WRL::ComPtr<ID3D12Resource> readback{};
    std::array<Microsoft::WRL::ComPtr<ID3D12CommandAllocator>, N> alloc{};
    std::array<Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList>, N> lists{};
    Microsoft::WRL::ComPtr<ID3D12Fence> fence{};
    std::array<uint64_t, N> fence_value{};
    std::array<bool, N> is_right{};
    uint64_t next_fence{1};
    uint64_t freq{0};
    uint64_t written{0}, read{0};
    bool failed{false};
    uint64_t last_right_ts{0};

    // results for the PERF line (render thread writes, main thread reads; doubles are fine for a log)
    std::atomic<double> sum_ms{0.0}, max_ms{0.0};
    std::atomic<uint64_t> count{0};

    bool setup(ID3D12Device* device, ID3D12CommandQueue* queue) {
        if (heap != nullptr || failed) {
            return heap != nullptr;
        }
        D3D12_QUERY_HEAP_DESC qd{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, N, 0};
        D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_READBACK};
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = sizeof(uint64_t) * N;
        rd.Height = 1;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.SampleDesc.Count = 1;
        rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(device->CreateQueryHeap(&qd, IID_PPV_ARGS(&heap))) ||
            FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback))) ||
            FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) || FAILED(queue->GetTimestampFrequency(&freq))) {
            spdlog::error("[SF6VR] PERF GPU timing not available (query heap or fence failed)");
            failed = true;
            heap.Reset();
            return false;
        }
        for (int i = 0; i < N; ++i) {
            if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc[i]))) ||
                FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc[i].Get(), nullptr, IID_PPV_ARGS(&lists[i])))) {
                failed = true;
                heap.Reset();
                return false;
            }
            lists[i]->Close();
        }
        spdlog::info("[SF6VR] PERF GPU timing ready ({} ticks a second)", freq);
        return true;
    }

    // Called at each eye's present on the render thread.
    void on_present(ID3D12Device* device, ID3D12CommandQueue* queue, bool right_eye) {
        if (!setup(device, queue)) {
            return;
        }
        collect();
        const int slot = (int)(written % N);
        if (written - read >= N) {
            return; // all slots in flight; skip (never wait)
        }
        auto& l = lists[slot];
        alloc[slot]->Reset();
        l->Reset(alloc[slot].Get(), nullptr);
        l->EndQuery(heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot);
        l->ResolveQueryData(heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot, 1, readback.Get(), sizeof(uint64_t) * slot);
        l->Close();
        ID3D12CommandList* cl[] = {l.Get()};
        queue->ExecuteCommandLists(1, cl);
        fence_value[slot] = next_fence++;
        queue->Signal(fence.Get(), fence_value[slot]);
        is_right[slot] = right_eye;
        ++written;
    }

    void collect() {
        const auto done = fence->GetCompletedValue();
        while (read < written) {
            const int slot = (int)(read % N);
            if (fence_value[slot] > done) {
                break;
            }
            uint64_t* p = nullptr;
            D3D12_RANGE r{sizeof(uint64_t) * slot, sizeof(uint64_t) * (slot + 1)};
            if (SUCCEEDED(readback->Map(0, &r, (void**)&p)) && p != nullptr) {
                const uint64_t ts = p[slot];
                D3D12_RANGE w{0, 0};
                readback->Unmap(0, &w);
                if (is_right[slot]) {
                    if (last_right_ts != 0 && ts > last_right_ts) {
                        const double ms = (double)(ts - last_right_ts) * 1000.0 / (double)freq;
                        sum_ms = sum_ms.load() + ms;
                        if (ms > max_ms.load()) {
                            max_ms = ms;
                        }
                        ++count;
                    }
                    last_right_ts = ts;
                }
            }
            ++read;
        }
    }

    // average and maximum since the last call (main thread, PERF line)
    void take(double& avg, double& mx) {
        const auto n = count.exchange(0);
        avg = n ? sum_ms.exchange(0.0) / (double)n : 0.0;
        mx = max_ms.exchange(0.0);
        if (!n) {
            sum_ms = 0.0;
        }
    }
};
}
