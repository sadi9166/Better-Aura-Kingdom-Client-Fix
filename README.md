# Better Aura Kingdom Client Fix

Standalone, zero-offset 32-bit `version.dll` proxy for **Aura Kingdom Global (AKOS `game.bin`)** with four patch-proof quality-of-life and stutter fixes.

## Quick Start
Requires Windows 10 / 11 (x64 or x86). Built as a self-contained 32-bit DLL with no external runtimes required.

1. Download `version.dll` (and optionally `ak-fix.ini`) from the [Releases](https://github.com/sadi9166/Better-Aura-Kingdom-Client-Fix/releases) page.
2. Copy `version.dll` into your Aura Kingdom folder right next to `game.bin`.
3. Set your game resolution to your monitor's native resolution (via in-game settings or your launcher). *(Optional for 144 Hz+ monitors: raise `FpsForegroundValue` in `client.ini` from the default `120` to match your refresh rate.)*
4. Launch the game normally.

To uninstall, simply delete `version.dll` (and `ak-fix.ini` / `ak-fix.log` if present) from the game folder.

## Included Fixes (All Enabled by Default)
1. **Native-Hz Borderless Fullscreen (`PreserveRefreshRate=1`)**
   - Hooks `USER32.DLL!ChangeDisplaySettingsA`. When `game.bin` requests the current desktop resolution, returns `DISP_CHANGE_SUCCESSFUL (0)` without dropping the monitor to 60 Hz or flickering on startup/exit.
   - *Verified:* `requested 2560x1440@60Hz, kept desktop 2560x1440@120Hz`.
2. **Working-Set Eviction Guard (`BlockWorkingSetTrim=1`)**
   - Hooks `KERNEL32.DLL!SetProcessWorkingSetSize`. Blocks `(-1, -1)` RAM eviction calls on `game.bin` after map loads and resets, eliminating soft page-fault micro-stutters without affecting 32-bit virtual address space.
   - *Alternative:* You can also set `ClearProcessWorking=0` in `client.ini` (under `[Other]`) without this DLL.
   - *Verified:* blocked **8** full working-set evictions in a single 6-minute play session (including back-to-back trims ~1 second apart).
3. **User-Space Log Silencer (`BlockErrorLogs=1`)**
   - **Stops `(Not Responding)` freezes, micro-stutters, and sluggish map loads** caused by `game.bin` spamming synchronous disk writes on the main thread (same benefit as the community read-only `error.log` workaround, without modifying file attributes or hitting the OS filesystem).
   - Hooks `KERNEL32.DLL!CreateFileA` and `CreateFileW`. When `game.bin` opens `error.log`, `UI.log`, or `LoadFail.log` with write access, immediately returns `INVALID_HANDLE_VALUE` (`ERROR_ACCESS_DENIED`) in user space — skipping the kernel/NTFS syscall completely.
   - Leaves `CEGUI.log`, `main.log`, and `route_msg.log` untouched.
   - *Troubleshooting note:* Set `BlockErrorLogs=0` in `ak-fix.ini` if you need `error.log` written for a crash report.
   - *Verified:* blocked **1,800+** synchronous `error.log` writes in 6 minutes (peaking at **400 calls in 184 ms**).
4. **Per-Monitor DPI Awareness (`PerMonitorDpiAware=1`)**
   - Calls `SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)` (falling back to `SetProcessDPIAware()`). Fixes blurry or clipped borderless windows on scaled 1440p/4K displays.
   - *Trade-off:* Legacy CEGUI UI does not scale with Windows DPI, so UI/text appears physically smaller on scaled 4K displays. Set `PerMonitorDpiAware=0` in `ak-fix.ini` if you prefer Windows bitmap scaling.

## Configuration (`ak-fix.ini`)
Optional. If `ak-fix.ini` is omitted, all 4 fixes default to `1` (enabled) and `DebugLog` defaults to `0` (disabled).

```ini
[AKFix]
PreserveRefreshRate=1
BlockWorkingSetTrim=1
BlockErrorLogs=1
PerMonitorDpiAware=1
DebugLog=0
```

Set `DebugLog=1` to write a lightweight diagnostic log (`ak-fix.log`) next to `version.dll` using a single persistent file handle and throttled counters (1st + every 100th blocked log write).

## How It Works & Verification
- Forwards all **17** standard `version.dll` exports transparently to Windows' real `System32\version.dll` (WoW64-redirected to `SysWOW64\version.dll` for 32-bit processes).
- Hooks and DPI changes **only activate inside `game.bin`**. Any other 32-bit process in the folder that imports `version.dll` receives pure export forwarding only. *(Note: 64-bit programs in the same folder should be tested if they import `version.dll`.)*
- Uses **only** PE Import Address Table (IAT) hooks — **zero hardcoded offsets** and **zero byte-pattern scanning**, surviving X-Legend's 1–4 week `game.bin` updates as long as `game.bin` keeps the same static CRT/Win32 imports and log names. Enable `DebugLog=1` after major patches to verify `"IAT hook installed"` lines in `ak-fix.log`.
- `version.c` is plain, auditable C importing only `KERNEL32.dll` and `USER32.dll` (zero third-party libraries, zero networking, statically linked `/MT` CRT).

Release binaries are built exclusively by GitHub Actions (`.github/workflows/release.yml`) with reproducible MSVC flags (`/Brepro`, `/GS`, `/SAFESEH`, `/DYNAMICBASE`, `/NXCOMPAT`) and build provenance attestation. Verify downloaded files in PowerShell:
```powershell
Get-FileHash version.dll -Algorithm SHA256
Get-FileHash ak-fix.ini -Algorithm SHA256
certutil -hashfile version.dll SHA256
gh attestation verify version.dll --repo sadi9166/Better-Aura-Kingdom-Client-Fix
```

*Note: Unsigned proxy DLLs that install IAT hooks can occasionally trigger antivirus false positives. You can inspect `version.c` and build it locally with `build.bat`.*

## Compatibility & Disclaimer
- **Aura Kingdom Global (AKOS, 32-bit `game.bin`):** Supported and tested.
- **Aura Kingdom Taiwan (AKTW, 32-bit `game.bin`):** **Do not use** — ships XIGNCODE3 (`xigncode/`). Hooks and DPI changes automatically disable themselves if a `xigncode/` folder is detected next to `version.dll`. Use zero-DLL tweaks (`ClearProcessWorking=0`, `ParticlesInstancing=1`, read-only `error.log` / `UI.log` / `LoadFail.log`) instead.
- **AuraKingdom.TO (AKTO, 32-bit `game.bin`):** **Not needed** — already fixes the 60 Hz refresh-rate lock and synchronous log stutters natively.
- **Aura Kingdom: Allure of the Past (AKAP, 64-bit):** **Incompatible & not needed** — 64-bit client, and `ak.client.exe` already solves all of these issues natively.
- **Do not use with games that enforce anti-cheat** — dropping any proxy DLL into an anti-cheat-protected game folder can trigger blocks or bans.
- This project is provided **"as is"**, without warranty of any kind, express or implied. The author takes no responsibility for any issues, crashes, data loss, or account actions resulting from its use — use at your own risk.

## Building from Source
Requires Visual Studio Build Tools / Community with the **Desktop development with C++** (x86/x64) workload:
```bat
build.bat
```

## Privacy
This DLL makes **zero network connections**, collects **zero telemetry**, and writes to disk only if you explicitly set `DebugLog=1` in `ak-fix.ini`.

## Links & License
- GitHub: https://github.com/sadi9166/Better-Aura-Kingdom-Client-Fix
- Better Aura Kingdom Launcher: https://github.com/sadi9166/Better-Aura-Kingdom-Launcher
- Discord: https://discord.com/users/250930704911826944 (`sadi9166`)
- Ko-fi: https://ko-fi.com/sadi9166
- License: [LICENSE](LICENSE) (`GPL-3.0-only`)

> *Fan-made, non-commercial project. Licensed under GPL-3.0-only; Aura Kingdom belongs to X-Legend Entertainment.*
