// SF6VR eye size helper (MIT, scubasteve2365). Started by the mod on the first VR launch only, before the game reads its
// config.ini, so the game draws at the headset's eye size from the first launch (no restart).
// Asks the OpenXR runtime for the recommended eye size with a throwaway instance (no session, nothing drawn) and writes
// "width height" to the file named by the first argument. Runs as its own process: if the runtime hangs, the mod stops
// this process after a time limit and the game is not affected (build 2 hung the game doing this inside the game).
#include <Windows.h>
#include <cstdio>
#include <string>
#include <vector>
#include <openxr/openxr.h>

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 2;
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring dir{self};
    dir = dir.substr(0, dir.find_last_of(L'\\'));
    const auto lib = LoadLibraryW((dir + L"\\openxr_loader.dll").c_str());
    if (lib == nullptr) return 3;
    const auto gipa = (PFN_xrGetInstanceProcAddr)GetProcAddress(lib, "xrGetInstanceProcAddr");
    if (gipa == nullptr) return 4;

    PFN_xrCreateInstance create{};
    gipa(XR_NULL_HANDLE, "xrCreateInstance", (PFN_xrVoidFunction*)&create);
    if (create == nullptr) return 5;

    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
    strcpy_s(ci.applicationInfo.applicationName, "SF6VR eye size");
    ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    XrInstance inst{XR_NULL_HANDLE};
    if (XR_FAILED(create(&ci, &inst))) return 6;

    PFN_xrGetSystem get_system{};
    PFN_xrEnumerateViewConfigurationViews enum_views{};
    PFN_xrDestroyInstance destroy{};
    gipa(inst, "xrGetSystem", (PFN_xrVoidFunction*)&get_system);
    gipa(inst, "xrEnumerateViewConfigurationViews", (PFN_xrVoidFunction*)&enum_views);
    gipa(inst, "xrDestroyInstance", (PFN_xrVoidFunction*)&destroy);
    int rc = 7;
    if (get_system && enum_views && destroy) {
        XrSystemGetInfo gi{XR_TYPE_SYSTEM_GET_INFO};
        gi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XrSystemId sys{};
        uint32_t n = 0;
        if (XR_SUCCEEDED(get_system(inst, &gi, &sys)) &&
            XR_SUCCEEDED(enum_views(inst, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &n, nullptr)) && n > 0) {
            std::vector<XrViewConfigurationView> views(n, {XR_TYPE_VIEW_CONFIGURATION_VIEW});
            if (XR_SUCCEEDED(enum_views(inst, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, n, &n, views.data())) &&
                views[0].recommendedImageRectWidth > 0) {
                FILE* f{};
                if (_wfopen_s(&f, argv[1], L"w") == 0 && f) {
                    fprintf(f, "%u %u\n", views[0].recommendedImageRectWidth, views[0].recommendedImageRectHeight);
                    fclose(f);
                    rc = 0;
                } else {
                    rc = 8;
                }
            }
        }
    }
    if (destroy) destroy(inst);
    return rc;
}
