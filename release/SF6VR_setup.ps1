# Street Fighter 6 VR installer (called by SF6VR_install.bat). MIT, scubasteve2365.
# Install: finds Street Fighter 6 through Steam's library list, refuses while the game runs, backs up any file it would replace
# that is not ours, copies the files from .\files, checks every copy by SHA-256, removes the "downloaded from the internet" mark,
# and warns about a missing OpenXR runtime or the Visual C++ runtime. Uninstall removes our files and puts the backups back.
param(
    [Parameter(Mandatory = $true)][ValidateSet('install', 'uninstall')][string]$Mode,
    [Parameter(Mandatory = $true)][string]$Here
)
$ErrorActionPreference = 'Stop'
$AppId = '1364780'
$Exe = 'StreetFighter6.exe'
$Files = @('dinput8.dll', 'openxr_loader.dll', 'sf6vr_eyesize.exe')
$BackupDir = 'SF6VR_backup'
$Marker = 'SF6VR_installed.txt'

function Say($text) { Write-Host "  $text" }

function Find-Game {
    $steam = $null
    foreach ($key in @('HKCU:\Software\Valve\Steam', 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam', 'HKLM:\SOFTWARE\Valve\Steam')) {
        try {
            $p = (Get-ItemProperty -Path $key -ErrorAction Stop)
            if ($p.SteamPath) { $steam = $p.SteamPath } elseif ($p.InstallPath) { $steam = $p.InstallPath }
            if ($steam) { break }
        } catch { }
    }
    $libraries = @()
    if ($steam) {
        $steam = $steam -replace '/', '\'
        $libraries += $steam
        $vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
        if (Test-Path -LiteralPath $vdf) {
            foreach ($m in [regex]::Matches((Get-Content -LiteralPath $vdf -Raw), '"path"\s+"([^"]+)"')) {
                $libraries += ($m.Groups[1].Value -replace '\\\\', '\')
            }
        }
    }
    foreach ($lib in ($libraries | Select-Object -Unique)) {
        $acf = Join-Path $lib "steamapps\appmanifest_$AppId.acf"
        if (Test-Path -LiteralPath $acf) {
            $dir = [regex]::Match((Get-Content -LiteralPath $acf -Raw), '"installdir"\s+"([^"]+)"').Groups[1].Value
            $game = Join-Path $lib "steamapps\common\$dir"
            if (Test-Path -LiteralPath (Join-Path $game $Exe)) { return $game }
        }
    }
    # Fallback: the zip was extracted into the game folder itself.
    if (Test-Path -LiteralPath (Join-Path $Here $Exe)) { return (Resolve-Path -LiteralPath $Here).Path }
    $parent = Split-Path -Parent (Resolve-Path -LiteralPath $Here).Path
    if ($parent -and (Test-Path -LiteralPath (Join-Path $parent $Exe))) { return $parent }
    return $null
}

function Get-Sha($path) { return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash }

function Check-Runtime {
    try {
        $rt = (Get-ItemProperty -Path 'HKLM:\SOFTWARE\Khronos\OpenXR\1' -ErrorAction Stop).ActiveRuntime
        if (-not $rt -or -not (Test-Path -LiteralPath $rt)) { throw 'missing' }
        $name = Split-Path -Leaf $rt
        Say "OpenXR runtime: $rt"
        if ($rt -notmatch 'SteamVR|steamxr|VirtualDesktop|Pimax|oculus') {
            Say "Note: that is not SteamVR or Virtual Desktop. If VR does not start, set SteamVR (or Virtual Desktop) as the OpenXR runtime."
        }
    } catch {
        Say "WARNING: no OpenXR runtime is set on this PC. In SteamVR: Settings > OpenXR > Set SteamVR as OpenXR runtime."
        Say "         (Virtual Desktop sets itself when it is running.) The game will start flat until a runtime is set."
    }
}

function Check-VCRuntime {
    $ok = $false
    foreach ($key in @('HKLM:\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64', 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\VisualStudio\14.0\VC\Runtimes\x64')) {
        try { if ((Get-ItemProperty -Path $key -ErrorAction Stop).Installed -eq 1) { $ok = $true } } catch { }
    }
    if (-not $ok) {
        Say "The Microsoft Visual C++ runtime (x64) seems to be missing. The mod needs it."
        $a = Read-Host "  Open Microsoft's download page now? (y/n)"
        if ($a -match '^[yY]') { Start-Process 'https://aka.ms/vs/17/release/vc_redist.x64.exe' }
    }
}

Write-Host ''
$game = Find-Game
if (-not $game) {
    Say "Street Fighter 6 was not found through Steam."
    Say "Extract this zip into the game folder (Steam: right-click Street Fighter 6, Manage, Browse local files) and run the bat again."
    exit 1
}
Say "Game folder: $game"

if (Get-Process -Name ([IO.Path]::GetFileNameWithoutExtension($Exe)) -ErrorAction SilentlyContinue) {
    Say "Street Fighter 6 is running. Close it, then run this again."
    exit 1
}

$backup = Join-Path $game $BackupDir
$marker = Join-Path $game $Marker

if ($Mode -eq 'install') {
    $src = Join-Path $Here 'files'
    foreach ($f in $Files) {
        if (-not (Test-Path -LiteralPath (Join-Path $src $f))) {
            Say "Missing from the zip: files\$f. Extract the whole zip again."
            Say "If Windows Defender or your antivirus removed it, restore it (only if you downloaded the mod from github.com/scubasteve2365)."
            exit 1
        }
    }
    $installedBefore = Test-Path -LiteralPath $marker
    foreach ($f in $Files) {
        $dst = Join-Path $game $f
        if ((Test-Path -LiteralPath $dst) -and -not $installedBefore) {
            # A file we did not put there (another mod, or praydog's REFramework): keep it to put back on uninstall.
            if (-not (Test-Path -LiteralPath $backup)) { New-Item -ItemType Directory -Path $backup | Out-Null }
            Copy-Item -LiteralPath $dst -Destination (Join-Path $backup $f) -Force
            Say "Backed up your existing $f to $BackupDir"
        }
        Copy-Item -LiteralPath (Join-Path $src $f) -Destination $dst -Force
        Unblock-File -LiteralPath $dst -ErrorAction SilentlyContinue
        if ((Get-Sha $dst) -ne (Get-Sha (Join-Path $src $f))) {
            Say "ERROR: $f did not copy correctly (checksum differs). Nothing else was changed; run the uninstall, then try again."
            exit 1
        }
        Say "Installed $f (checked)"
    }
    if (-not $installedBefore) {
        # The mod sets the game's window to the headset's eye size and turns some effects off; keep the game's settings file
        # as it was, so uninstall can offer to put it back.
        $cfg = Join-Path $game 'config.ini'
        if (Test-Path -LiteralPath $cfg) {
            if (-not (Test-Path -LiteralPath $backup)) { New-Item -ItemType Directory -Path $backup | Out-Null }
            Copy-Item -LiteralPath $cfg -Destination (Join-Path $backup 'config.ini') -Force
        }
        # Remember whether REFramework's folder was already there (another REFramework mod), so uninstall only removes ours.
        $hadRf = Test-Path -LiteralPath (Join-Path $game 'reframework')
        Set-Content -LiteralPath $marker -Value ("Street Fighter 6 VR installed " + (Get-Date -Format s) + "`r`nFiles: " + ($Files -join ', ') + "`r`nreframework folder existed before: " + $hadRf)
    }
    Write-Host ''
    Check-Runtime
    Check-VCRuntime
    Write-Host ''
    Say "Done. Start SteamVR (Pimax) or Virtual Desktop (Quest) first, then launch Street Fighter 6 from Steam."
    Say "Open the mod menu: hold both thumbsticks in for half a second, or press Insert."
    Say "Online play is blocked while the mod is installed. Run this again and choose 2 to uninstall before playing online."
    exit 0
}

# uninstall
foreach ($f in $Files) {
    $dst = Join-Path $game $f
    $saved = Join-Path $backup $f
    if (Test-Path -LiteralPath $saved) {
        Copy-Item -LiteralPath $saved -Destination $dst -Force
        Say "Put back your original $f"
    } elseif (Test-Path -LiteralPath $dst) {
        Remove-Item -LiteralPath $dst -Force
        Say "Removed $f"
    }
}
$cfgSaved = Join-Path $backup 'config.ini'
if (Test-Path -LiteralPath $cfgSaved) {
    $a = Read-Host "  Put the game's graphics and window settings back to how they were before the mod? (y/n)"
    if ($a -match '^[yY]') { Copy-Item -LiteralPath $cfgSaved -Destination (Join-Path $game 'config.ini') -Force; Say "Game settings put back." }
    else { Say "Kept your current game settings. If the game window is very large, change Resolution in the game's Graphics options." }
}
$hadRf = $true
if (Test-Path -LiteralPath $marker) { $hadRf = (Get-Content -LiteralPath $marker -Raw) -match 'existed before: True' }
if (-not $hadRf) {
    # The reframework folder and REFramework's own config and logs came with this mod: remove them too.
    foreach ($p in @('reframework', 're2_fw_config.txt', 're2_framework_log.txt', 're2_framework_log.prev.txt', 'reframework_crash.dmp', 'reframework_accessed_files.txt', 'reframework_loose_files.txt')) {
        $q = Join-Path $game $p
        if (Test-Path -LiteralPath $q) { Remove-Item -LiteralPath $q -Recurse -Force; Say "Removed $p" }
    }
} else {
    Say "Kept the reframework folder (it was there before this mod: another REFramework mod uses it)."
}
foreach ($p in @($backup, $marker)) {
    if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Recurse -Force }
}
Say "Uninstalled. Street Fighter 6 is back as it was."
exit 0
