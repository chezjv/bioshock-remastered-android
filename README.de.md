# BioShock Remastered — Android-Port (`arm64-v8a`)

[English](README.md)

Clean-Room-Win32-Kompatibilitätsport (`x86-32` PE32) von **BioShock Remastered** (Unreal Engine 2.5, Direct3D 11, Steam-AppID `409710`) für Android (`arm64-v8a`).

> **Rechtlicher Hinweis:** Dieses Repository und alle vorgefertigten GitHub-Release-APKs enthalten **keinerlei urheberrechtlich geschützte Spieldateien, keine Spiel-Binaries und keinen gelifteten Spielcode**. Zum Spielen wird eine eigene, legale PC-Version von BioShock Remastered (Steam / GOG / Epic) benötigt.

## Screenshots (Echtes Android-Gerät — Galaxy Tab S8 Ultra, Adreno 730, `DD-Turnip-Emu v1.6.0`)

| Launcher & Branding (EN/DE) | Einstellungen & On-Demand `DD-Turnip-Emu` |
| :---: | :---: |
| ![Launcher](docs/images/launcher.jpg) | ![Einstellungen](docs/images/settings.jpg) |

| Hauptmenü (`60,0 FPS`) | Live-3D-Gameplay — Brennender Atlantik |
| :---: | :---: |
| ![Hauptmenü](docs/images/menu.jpg) | ![Live-3D-Gameplay](docs/images/gameplay-ocean.jpg) |

![Live-3D-Steuerung und Kamera](docs/images/gameplay-ocean-look.jpg)

## Dual-Mode-Editionen

- **Clean-Room Lazy-JIT APK (Standard-Release auf GitHub, `./build.sh --lazy`, ~13 MiB)**: 100 % Clean-Room-APK (`0` geliftete Symbole, `0` Spielassets) mit On-Device-`iced-x86`-+Cranelift-ARM64-JIT und persistentem Disk-Cache (`user/jit-cache/`).
- **Self-Build AOT APK (`./build.sh "/pfad/zu/BioShock Remastered"`)**: Reproduzierbarer Docker-Build, der deine eigene PC-Installation (`BioshockHD.exe`, `bink2w32.dll`, `fmodex.dll`, `amd_ags_x86.dll`) per `bsr-aot` vorab in nativen ARM64-Maschinencode übersetzt — mit nahtlosem Lazy-JIT-Fallback.

## Features

- **Grafik**: D3D11 + DXGI 1.2 (`IDXGIFactory2::CreateSwapChainForHwnd`, `IDXGISwapChain1`, `IDXGIDevice1`) → DXVK Native 1.9.2b → Vulkan, mit Clean-Room-DXBC-SM4.0-Assembler & universellem `ISGN`/`OSGN`/`RDEF`-`D3DReflect` (`runtime/src/bsr_d3dcompiler.c`) für alle Bink2-/Flash-UI- und `ShaderCache.pcs11`-3D-Shader.
- **Dynamisches Display & Seitenverhältnisse (4:3 / 16:10 / 31:27 / 16:9 / Ultrawide)**: Kein festes 16:9 — skaliert `Nativ / 1080p / 900p / 720p / 540p` dynamisch auf das gewählte Seitenverhältnis (`Auto (Gerät) | 4:3 | 16:10 | 16:9 | Strecken`) inkl. voller 4:3-, 3:2-, 16:10- und 16:9-Modus-Enumeration in DXGI/D3D9/Win32, verzerrungsfreiem zentriertem Letterbox/Pillarbox auf schwarzem Hintergrund und 1:1-Touch-Mapping auf die aktive Spielfläche.
- **Audio**: `fmodex.dll` (44,1-kHz-Stereo-Mixer- + Streaming-Threads) & `bink2w32.dll` → DirectSound8-Software-Mixer (`runtime/src/ac_dsound.c`) → Android AAudio (`48 kHz` Stereo-Float, `LOW_LATENCY`, `0` Underruns).
- **Steuerung**: Physische/Bluetooth-Controller (`XInput` + Rumble, `UseController=True` automatisch aktiv), optionales On-Screen-TouchPad (mit Menü-Klick-Durchreichung & Auto-Hide bei physischem Controller) sowie **Gyro-Zielen** (`Sensor.TYPE_GYROSCOPE`, Aus / Beim Zielen L2/LT / Immer an, Empfindlichkeit & Y-Invertierung, `0,03 rad/s` Totzone, sauberes `onPause`-Abmelden).
- **Schneller Android-/SD-Karten-I/O**: Thread-sicherer Case-Insensitive-Verzeichniscache + Negativ-Cache + 256-KiB-Userspace-Read-Ahead-Puffer für schreibgeschützte Spieldateien (`runtime/src/k32_file.c`) — verkürzt SD-Karten-FUSE-Ladezeiten von >3 Minuten auf wenige Sekunden.
- **On-Demand-Vulkan-Treiber**: 1-Tap-Downloader/Updater für `Droid-Deck/Drivers` (`DD-Turnip-Emu` + verpflichtende `.sha256`-Prüfung) + Custom-`.zip`/`.so`-SAF-Import (`Auto | Turnip (DD-Turnip) | System | Custom`) mit Adreno-6xx/7xx/8xx-Auto-Turnip, `minApi`/`PT_LOAD`-Seitengrößenprüfung und `.vk_boot_pending`-Absturzschutz auf System-Vulkan. Keine gebündelten Turnip-Binaries in der APK.
- **Launcher**: Vollständig lokalisiert in **Deutsch** & **Englisch**, 3-Wege-Import (SAF-Ordner, ZIP/ZIP64, direkte SD-/Intern-Kopie via `getExternalFilesDirs`), zugängliche Spielstände (`Android/media/ch.plum.bioshockremastered/saves/`), Auflösung/Preset/FPS/Cache-Leeren und **1-Tap Log kopieren + Log für GitHub exportieren** (mit 6-zeiligem Diagnose-Header).

## Spieldaten importieren

APK installieren, Launcher öffnen und deine eigene PC-Installation von **BioShock Remastered** (`Build/Final/BioshockHD.exe`, `ContentBaked/pc/`, `ShaderCache/`) auf einem von drei Wegen einbinden:
1. **Ordner wählen** (SAF-Ordnerauswahl)
2. **ZIP importieren** (Streaming-ZIP/ZIP64-Entpacker für 23+ GB Archive)
3. **Direkt kopieren / SD-Karte** — Spielordner nach `/Android/data/ch.plum.bioshockremastered/files/BioShockRemastered/` (intern oder microSD-Karte) kopieren (wird beim Start automatisch erkannt).

## Selbst bauen

```bash
# Clean-Room Lazy-JIT APK (ohne PC-Spieldateien)
./build.sh --lazy

# Lokale Self-Build AOT APK (aus eigener PC-Installation oder ZIP)
./build.sh "/pfad/zu/BioShock Remastered"
```

## Hardware-Verifikation (`v0.1.0-lazy`)

Vollständig verifiziert auf echter Android-Hardware (**Samsung Galaxy Tab S8 Ultra / SM-X900**, Snapdragon 8 Gen 1, Adreno 730, Android 16, 4-KiB-Seiten, microSD-exFAT-Installation):
- **Aktiver Vulkan-Treiber**: On-Demand `DD-Turnip-Emu v1.6.0` (`Turnip Adreno (TM) 730`, Mesa `27.0.0-devel (dbfb907dbf)`, Vulkan `1.4.370`) direkt im Launcher geladen & per SHA-256 geprüft; `.vk_boot_pending` bei `Present #1` gelöscht.
- **Clean-Room-Prüfung**: `tools/audit_clean_tree.py` PASS (`0` Funde), `0` geliftete Symbole in `libbioshockremastered.so`, 16-KiB-`PT_LOAD` & `zipalign -P 16`, v2+v3-signiert (`v4=false`), kein Turnip in `jniLibs/`.
- **Performance**: `60,0 FPS` stabil in Menüs & Zwischensequenzen (`present 0,1–0,2 ms`), `22–41,8 FPS` im Live-3D-Gameplay „Willkommen in Rapture“ (Unterwasser-Absturz & brennender Atlantik mit Wasserreflexionen, volumetrischem Feuer, Rauch & Linsentropfen bei `1152×720`, `~1,35–1,47 GB` RSS, warmer Lazy-JIT-Cache `39.132` Funktionen).
- **Audio & Steuerung**: Live 48-kHz-AAudio (`fmodex.dll` 44,1-kHz-DirectSound8-Mixer + Bink2, `0` Underruns), Live-Bewegung & Kamera-Umschauen verifiziert (`Benutze [L]` → `Verwende [R]`), sauberes Home → Resume ohne Absturz.

## Lizenz

Siehe [LICENSE](LICENSE) und [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
