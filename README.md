# win11-task-manager-linux

Lightweight Windows 11-style Task Manager for Linux built with C++17 and Qt5.

## Features

- **Processes**: Live sortable table of running processes with CPU/memory heat highlighting, search by name/user/PID, `End task` (`SIGTERM`), `Force kill` (`SIGKILL`), and `Copy PID`.
- **Performance**: Real-time sparklines and 60-second area charts for **CPU**, **Memory**, **Disk (`/`)**, and **Network** read directly from Linux `/proc`, `/sys`, and `statvfs`.
- **Users**: Per-user aggregated process count, CPU usage, and memory footprint.
- **Details**: Extended process view including threads, memory, user, state, and full command line.
- **Settings**: Windows 11 Dark / Light theme switching, configurable refresh interval (`1.0s`, `1.5s`, `2.5s`), and Always on Top window toggle.
- **Device Info**: iOS-style squircle **Widgets** overview and scrollable **All Specs** sheet showing system/BIOS, CPU, RAM slots, SSD/HDD drives with semantic capacity bars, dual/integrated GPUs, network adapters, and battery health.
- **Shortcuts**: `Ctrl+F` to search, `F5` to refresh, `Delete` to send `SIGTERM` to the selected process.

## Dependencies

On Debian / Ubuntu:

```bash
sudo apt install build-essential qt5-qmake qtbase5-dev
```

Optional for regenerating PNG icons from SVG or building `.deb` packages:

```bash
sudo apt install inkscape fakeroot dpkg-dev desktop-file-utils
```

## Build & Run

```bash
mkdir -p build/app && cd build/app
qmake ../../win11-task-manager.pro
make -j"$(nproc)"
./win11-task-manager
```

## Run Tests

```bash
mkdir -p build/tests && cd build/tests
qmake ../../tests/tests.pro
make -j"$(nproc)"
QT_QPA_PLATFORM=offscreen ./win11-task-manager-tests
```

## Install / Package (`.deb`)

System install from a build directory:

```bash
sudo make install
```

Build a `.deb` package into `dist/`:

```bash
./packaging/build-deb.sh
```

Regenerate multi-size PNG icons from `assets/win11-task-manager.svg`:

```bash
./packaging/generate-icons.sh
```

## License

MIT License — see [LICENSE](LICENSE).
