# win11-task-manager-linux

True lightweight Windows 11-style Task Manager for Linux built natively in **C++17 and Qt5** — no Electron, Chromium, or heavy scripting runtime overhead.

## Lightweight Resource Footprint

Because all `/proc` and `/sys` sampling runs on a background worker thread with incremental `QTableView` updates, `win11-task-manager` stays responsive even with hundreds of processes while using **~0–1% CPU** and **~9.2 MiB memory** (verified in GNOME System Monitor on an Intel Core i3-4005U @ 1.70 GHz):

![GNOME System Monitor Resource Footprint](docs/screenshots/resource-footprint.png)

## Screenshots

![Task Manager Overview Collage](docs/screenshots/overview-collage.png)

### Pages

- **Processes** — Live process table sorted by CPU or memory usage with warm heat-map highlighting, instant search by name/user/PID, `End task` (`SIGTERM`), `Force kill` (`SIGKILL`), and `Copy PID`.

  ![Processes Page](docs/screenshots/processes.png)

- **Performance** — Real-time sidebar sparklines and 60-second area charts for **CPU**, **Memory**, **Disk (`/`)**, and **Network** read directly from Linux `/proc` and `/sys`.

  ![Performance Page](docs/screenshots/performance.png)

- **Users** — Per-user aggregated process count, total CPU utilization, and memory usage.

  ![Users Page](docs/screenshots/users.png)

- **Details** — Extended single-line process table showing PID, state, owner, thread count, memory footprint, and elided command line (full command visible on hover).

  ![Details Page](docs/screenshots/details.png)

- **Device Info (Widgets)** — Non-scrolling iOS-style squircle bento dashboard displaying device/BIOS identity, CPU load & temperature, memory & DIMM slots, SSD/HDD drive badges with semantic storage capacity bars, all GPUs, network adapters, and animated battery charging ring.

  ![Device Info Widgets](docs/screenshots/device-widgets.png)

- **Device Info (All Specs)** — Tap **All Specs** to view the complete, scrollable hardware and system specification sheet with one-click **Copy all specs**.

  ![Device Info All Specs](docs/screenshots/device-specs.png)

## Features

- **Processes & Details**: Fast incremental `QTableView` models powered by a background sampling thread so the UI stays responsive even with hundreds of processes.
- **Performance**: Live CPU, Memory, Disk (`/`), and Network telemetry with 60-second history charts.
- **Users**: Aggregated process, CPU, and memory stats per Linux user.
- **Device Info**: Dual-view hardware dashboard (**Widgets** & **All Specs**) with SSD/HDD detection, dual-GPU discovery, semantic usage color indicators, animated charging ring, and optional admin RAM slot scan.
- **Settings & Shortcuts**: Windows 11 Dark / Light themes, selectable refresh speed (`1.0s`, `1.5s`, `2.5s`), Always on Top toggle, `Ctrl+F` to search, `F5` to refresh, and `Delete` to terminate the selected process.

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
