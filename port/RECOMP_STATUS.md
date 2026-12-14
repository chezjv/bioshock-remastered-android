# BioShock Remastered Android Port — Status

- **Target**: `ch.plum.bioshockremastered` (`arm64-v8a`, `versionCode 1`, `versionName 0.1.0`, `minSdk 29`, `targetSdk 35`, 16-KiB `PT_LOAD` & `zipalign -P 16` aligned, v2+v3 signed, `--v4-signing-enabled false`)
- **Engine**: Unreal Engine 2.5 (Vengeance), 32-bit x86 PE32 (`BioshockHD.exe`), Direct3D 11 (`ShaderCache.pcs11`), FMOD Ex (`fmodex.dll` → DirectSound8 → AAudio), Bink2 (`bink2w32.dll`), AMD AGS (`amd_ags_x86.dll`), Steam AppID `409710` (offline-stubbed).
- **Dual-Mode**:
  - **Clean-Room Lazy JIT (`./build.sh --lazy`, 13 MiB)**: `0` lifted symbols (`llvm-nm` verified), `0` audit findings (`tools/audit_clean_tree.py`), persistent ARM64 JIT cache (`bsrjit-v1-aarch64-*.bin`).
  - **Self-Build AOT (`./build.sh "<game>"`)**: Reproducible Docker AOT compilation (`bsr-aot`) of user's own PC `BioshockHD.exe` + runtime DLLs into ARM64 native code with seamless Lazy-JIT fallback.

## Key Port Fixes Implemented

1. **DXGI 1.2 + D3D11 Bridge (`gfx/d3d11/d3d11_bridge.cpp`)**: Implemented `IDXGIFactory2::CreateSwapChainForHwnd`, `IDXGISwapChain1` (`Present1`, `GetDesc1`, `GetFullscreenDesc`, `GetHwnd`), `IDXGIDevice1`, and fixed `dxgidev_GetParent`.
2. **Clean-Room DXBC SM4.0 Assembler & Universal `D3DReflect` (`runtime/src/bsr_d3dcompiler.c`)**:
   - Synthesizes DXBC SM4.0 shaders for all 6 inline Bink2/Flash HLSL entry points (`VSMain`, `PSMain`, `VSMainBitmapFill`, `PSMainBitmapFill`, `VSMainColorFill`, `PSMainColorFill`).
   - Universal `ISGN`/`OSGN`/`RDEF` parser for all precompiled 3D shaders in `ShaderCache.pcs11`.
   - Fixed 32-bit Win32 struct sizes (`D3D11_SHADER_INPUT_BIND_DESC = 32`, `D3D11_SHADER_BUFFER_DESC = 20`, `D3D11_SIGNATURE_PARAMETER_DESC = 28`) and full child COM/guest-string cleanup in `refl_dtor` (plus `MAX_SLOTS = 262144` in `com.c`).
3. **Android FUSE / SD-Card Read-Ahead & Directory Cache (`runtime/src/k32_file.c`)**: Thread-safe read-only `g_game_dir` directory cache, negative-lookup fast path, and 256 KiB per-file userspace read-ahead buffer with zero-syscall `SetFilePointer`/`GetFileSize` — cuts microSD FUSE cold boot from >3 minutes to ~3 seconds.
4. **FMOD Ex DirectSound8 Output (`runtime/src/ac_dsound.c`)**: Added `DirectSoundCaptureCreate8`/`DirectSoundCaptureCreate`/`DirectSoundCaptureEnumerateA/W` stubs and dual-entry `DirectSoundEnumerateA/W` (`Primary Sound Driver` + non-NULL speaker GUID) so `fmodex.dll` initializes full 44.1 kHz stereo DirectSound8 output + mixer/streaming threads into 48 kHz AAudio.
5. **Win32 & Input Fixes (`runtime/src/bsr_shims.c`, `android/native/jni_main.c`)**: Fixed `comctl32.dll!#17` (`InitCommonControls`, 0 args) & `acmStreamOpen` (8 args), added `IMM32.dll` shims, removed stale `Running.ini` lock on start, and auto-enabled `UseController=True` in `Bioshock.ini` so physical controllers and TouchPad work out of the box.

## Hardware Verification (`v0.1.0-lazy`)

- **Host (Linux x86-64, Xvfb 1280×720, Mesa Lavapipe)**: Boots through 2K + Blind Squirrel Games Bink2 intros (`44.8 fps`) into Flash UI (`40.4 fps`).
- **Android Hardware (Samsung Galaxy Tab S8 Ultra / SM-X900, Snapdragon 8 Gen 1, Adreno 730, Android 16, 4 KiB pages, 23.16 GB microSD exFAT install)**:
  - **Launcher**: EN/DE auto-localization verified (`hw_01_launcher.png`), 192 dp trimmed transparent Plum Productions logo with legible `https://github.com/zwaetschge`, live 1-tap `Droid-Deck/Drivers` download + SHA-256 verification of `DD-Turnip-Emu v1.6.0` (Mesa `27.0.0-devel (dbfb907dbf)`).
  - **Vulkan & Crash-Guard**: `Turnip Adreno (TM) 730` (`Vulkan 1.4.370`) loaded automatically via `DD-Turnip-Emu v1.6.0 [auto]`; `.vk_boot_pending` cleared on `Present #1`.
  - **Live 3D In-Game**: Passed 2K Legal Policies → Main Menu (`60.0 fps`) → New Game (`Welcome to Rapture`: underwater opening & burning Atlantic ocean with reflections, volumetric fire, smoke, lens droplets) at `22–41.8 fps` (`present 0.1–0.4 ms`, `~1.35–1.47 GB` RSS, `39,132` warm ARM64 JIT functions).
  - **Audio, Controls & Lifecycle**: Live 48 kHz AAudio (`fmodex.dll` + Bink2, `mix peak 1.000`, `0` underruns), live movement & camera look verified (`Benutze [L]` → `Verwende [R]`), clean Home → Resume swapchain rebuild without crash.
