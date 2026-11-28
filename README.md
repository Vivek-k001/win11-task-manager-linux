# win11-task-manager-linux

Lightweight Windows 11-style Task Manager for Linux built with C++17 and Qt5.

## Features

- **Processes**: Live sortable table of running processes with CPU/memory heat highlighting, search by name/user/PID, `End task` (`SIGTERM`), `Force kill` (`SIGKILL`), and `Copy PID`.
- **Performance**: Real-time sparklines and 60-second area charts for **CPU**, **Memory**, **Disk (`/`)**, and **Network**.
- **Users**: Per-user aggregated process count, CPU usage, and memory footprint.
- **Details**: Extended process view with threads, memory, user, state, and full command line.
- **Settings**: Windows 11 Dark / Light theme switching, configurable refresh speed (`1.0s`, `1.5s`, `2.5s`), and Always on Top toggle.
- **Device Info**: iOS-style **Widgets** overview and scrollable **All Specs** sheet showing system/BIOS, CPU, RAM slots, SSD/HDD drives with capacity bars, graphics cards, network adapters, and battery health.
- **Shortcuts**: `Ctrl+F` to search, `F5` to refresh, `Delete` to terminate the selected process.

## Download & Install

Download the latest release from the [GitHub Releases](https://github.com/Vivek-k001/win11-task-manager-linux/releases/latest) page:

- **Debian / Ubuntu (`.deb`)**: [win11-task-manager_0.1.0_amd64.deb](https://github.com/Vivek-k001/win11-task-manager-linux/releases/latest/download/win11-task-manager_0.1.0_amd64.deb)
- **Portable Archive (`.tar.gz`)**: [win11-task-manager_0.1.0_amd64.tar.gz](https://github.com/Vivek-k001/win11-task-manager-linux/releases/latest/download/win11-task-manager_0.1.0_amd64.tar.gz)

### Install `.deb` (Ubuntu / Debian)

```bash
sudo apt install ./win11-task-manager_0.1.0_amd64.deb
win11-task-manager
```

### Run Portable `.tar.gz` (Any Linux)

```bash
tar -xzf win11-task-manager_0.1.0_amd64.tar.gz
cd win11-task-manager_0.1.0_amd64
./win11-task-manager
```

## License

MIT License — see [LICENSE](LICENSE).
