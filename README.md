# Zero Manager (Zero 管家)

<p align="center">
  <img src="assets/images/zero-manager.png" width="112" alt="Zero Manager Icon" />
</p>

A lightweight, beginner-friendly **bilingual (EN / 中文) app manager & system guardian** built for **M5Stack Cardputer Zero** (320×170 px / 46-key keyboard / Debian ARM64 / `APPLaunch`).

## Features (v1.2.3)

- **Health Check (0–100 Score)**: Detects broken packages, orphan desktop icons, leftover configs, APT cache size, low disk space, and high memory usage — click any issue to jump straight to the matching fix screen.
- **App Manager**: Fast batched scanning (`~3s` for 40+ apps), live search, hide/unhide, uninstall, purge, and protected-package locking (including `zero-manager` and `applaunch`).
- **Fix Center**: Repair interrupted `dpkg` installs, force-purge broken packages, clean orphan `.desktop` icons, purge leftover config packages, and restart `APPLaunch.service`.
- **Network Rescue**: 4-step diagnostic checking Wi-Fi link, IP address, DNS resolution, and `cardputer.cc` reachability, plus one-click Wi-Fi rescan.
- **Storage Cleaner**: Clean APT cache and unused dependencies (`autoremove`) with animated progress and stage detection.
- **Startup Manager**: Inspect enabled system & user services; essential services (`APPLaunch`, `systemd`, `NetworkManager`, `ssh`, etc.) are locked from accidental disable.
- **App List Backup**: Export installed non-system packages to `~/.config/zero-manager/apps-backup.txt`.
- **Status & Power**: Live temperature, RAM, and disk summary + one-click **NTP Time Sync**, **Safe Reboot**, and **Safe Shutdown**.
- **Native Cardputer Zero Controls**: Works without holding `Fn`!
  - `F` = Up · `X` = Down · `Z` = Left · `C` = Right
  - `Enter` / `Space` = Confirm · `Esc` = Back / Exit
  - `Tab` (on Home screen) = Instant **EN ↔ 中文** toggle
  - `Tab` (in Apps screen) = Toggle search filter

## Scoped Permissions (`sudoers.d`)

For non-interactive GUI operation launched from `APPLaunch`, the `.deb` package ships a narrow, `visudo`-validated policy at `/etc/sudoers.d/zero-manager` permitting only the exact package-management, time-sync, and safe-power commands used by Zero Manager (no unrestricted `ALL` rule).

## Build & Test

### Core Unit Tests (CMake / Linux / Windows / CI)

```bash
cmake -B build -DZEROMANAGER_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

### Native ARM64 Build (Cardputer Zero Debian 13)

```bash
FT_FLAGS=$(pkg-config --cflags --libs freetype2)
g++ -std=c++17 -O1 -Wall -Wextra -Isrc -pthread \
  src/model/*.cpp src/viewmodel/MainViewModel.cpp src/main_fb.cpp \
  $FT_FLAGS -o zero-manager
```

## License

[MIT](LICENSE)
