#include "device_info.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QSet>
#include <QStorageInfo>
#include <QSysInfo>
#include <QTextStream>
#include <algorithm>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <unistd.h>

namespace {

#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
constexpr auto kSkipEmpty = Qt::SkipEmptyParts;
#else
constexpr auto kSkipEmpty = QString::SkipEmptyParts;
#endif

QString readTrimmedFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return QString();
    return QString::fromUtf8(f.readAll()).trimmed();
}

QString runQuickCommand(const QString &program, const QStringList &args, int timeoutMs = 2000) {
    QProcess proc;
    proc.start(program, args);
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        return QString();
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return QString();
    }
    return QString::fromUtf8(proc.readAllStandardOutput());
}

QString cleanPciDeviceName(QString desc) {
    static const QRegularExpression revRe(QStringLiteral("\\s*\\(rev\\s+[0-9a-fA-F]+\\)\\s*$"));
    desc.remove(revRe);
    return desc.trimmed();
}

QString pciVendorName(const QString &vendorHex) {
    const QString v = vendorHex.trimmed().toLower();
    if (v == QLatin1String("0x8086")) return QStringLiteral("Intel");
    if (v == QLatin1String("0x10de")) return QStringLiteral("NVIDIA");
    if (v == QLatin1String("0x1002") || v == QLatin1String("0x1022")) return QStringLiteral("AMD");
    if (v == QLatin1String("0x15ad")) return QStringLiteral("VMware");
    if (v == QLatin1String("0x1af4")) return QStringLiteral("Red Hat / VirtIO");
    if (v == QLatin1String("0x1234")) return QStringLiteral("QEMU");
    return v;
}

QString normalizePciSlot(const QString &slot) {
    QString s = slot.trimmed().toLower();
    if (s.startsWith(QLatin1String("0000:"))) {
        s = s.mid(5);
    }
    return s;
}

QString pciSlotFromDeviceSymlink(const QString &sysDevicePath) {
    const QString target = QFileInfo(sysDevicePath).canonicalFilePath();
    if (target.isEmpty()) return QString();
    const QStringList parts = target.split('/', kSkipEmpty);
    for (int i = parts.size() - 1; i >= 0; --i) {
        if (parts[i].contains(':') && parts[i].contains('.')) {
            return normalizePciSlot(parts[i]);
        }
    }
    return QString();
}

QString readOsPrettyName() {
    QFile f(QStringLiteral("/etc/os-release"));
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString content = QString::fromUtf8(f.readAll());
        for (const QString &rawLine : content.split('\n', kSkipEmpty)) {
            const QString line = rawLine.trimmed();
            if (line.startsWith(QLatin1String("PRETTY_NAME="))) {
                QString val = line.mid(12).trimmed();
                if (val.startsWith('"') && val.endsWith('"') && val.size() >= 2) {
                    val = val.mid(1, val.size() - 2);
                }
                return val;
            }
        }
    }
    return QSysInfo::prettyProductName();
}

double readCpuTemperatureC() {
    QDir thermalDir(QStringLiteral("/sys/class/thermal"));
    const QStringList zones = thermalDir.entryList({QStringLiteral("thermal_zone*")}, QDir::Dirs | QDir::NoDotAndDotDot);
    double fallbackTemp = -1.0;
    for (const QString &z : zones) {
        const QString base = thermalDir.filePath(z);
        const QString type = readTrimmedFile(base + QStringLiteral("/type")).toLower();
        bool ok = false;
        const double milli = readTrimmedFile(base + QStringLiteral("/temp")).toDouble(&ok);
        if (!ok || milli <= 0.0 || milli >= 150000.0) continue;
        const double degC = milli / 1000.0;
        if (type.contains(QLatin1String("pkg")) ||
            type.contains(QLatin1String("coretemp")) ||
            type.contains(QLatin1String("k10temp")) ||
            type.contains(QLatin1String("cpu"))) {
            return degC;
        }
        if (fallbackTemp < 0.0) fallbackTemp = degC;
    }
    return fallbackTemp;
}

BatteryInfo probeBattery() {
    BatteryInfo bat;
    QDir psDir(QStringLiteral("/sys/class/power_supply"));
    const QStringList supplies = psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &name : supplies) {
        if (!name.startsWith(QLatin1String("BAT"))) continue;
        const QString base = psDir.filePath(name);
        if (readTrimmedFile(base + QStringLiteral("/present")) == QLatin1String("0")) continue;

        bat.present = true;
        bat.model = readTrimmedFile(base + QStringLiteral("/model_name"));
        bat.manufacturer = readTrimmedFile(base + QStringLiteral("/manufacturer"));
        bat.percent = readTrimmedFile(base + QStringLiteral("/capacity")).toInt();
        bat.status = readTrimmedFile(base + QStringLiteral("/status"));
        if (bat.status.isEmpty()) bat.status = readTrimmedFile(base + QStringLiteral("/capacity_level"));

        double full = readTrimmedFile(base + QStringLiteral("/energy_full")).toDouble();
        double design = readTrimmedFile(base + QStringLiteral("/energy_full_design")).toDouble();
        if (full > 0.0 && design > 0.0) {
            bat.fullWh = full / 1e6;
            bat.designWh = design / 1e6;
            bat.healthPercent = std::clamp((full / design) * 100.0, 0.0, 100.0);
        } else {
            full = readTrimmedFile(base + QStringLiteral("/charge_full")).toDouble();
            design = readTrimmedFile(base + QStringLiteral("/charge_full_design")).toDouble();
            const double volt = readTrimmedFile(base + QStringLiteral("/voltage_min_design")).toDouble();
            if (full > 0.0 && design > 0.0) {
                bat.healthPercent = std::clamp((full / design) * 100.0, 0.0, 100.0);
                if (volt > 0.0) {
                    bat.fullWh = (full / 1e6) * (volt / 1e6);
                    bat.designWh = (design / 1e6) * (volt / 1e6);
                }
            }
        }
        break;
    }
    return bat;
}

QHash<QString, QString> readIpv4Addresses() {
    QHash<QString, QString> out;
    struct ifaddrs *ifap = nullptr;
    if (::getifaddrs(&ifap) != 0 || !ifap) return out;

    for (struct ifaddrs *ifa = ifap; ifa; ifa = ifa->ifa_next) {
        if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
        const QString name = QString::fromLatin1(ifa->ifa_name);
        if (name == QLatin1String("lo") || out.contains(name)) continue;
        char buf[INET_ADDRSTRLEN] = {};
        auto *sin = reinterpret_cast<struct sockaddr_in *>(ifa->ifa_addr);
        if (::inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf))) {
            out.insert(name, QString::fromLatin1(buf));
        }
    }
    ::freeifaddrs(ifap);
    return out;
}

} // namespace

DeviceHardwareInfo DeviceProbe::probeStaticInfo() {
    DeviceHardwareInfo info;

    // System identity
    info.hostname = QSysInfo::machineHostName();
    info.vendor = readTrimmedFile(QStringLiteral("/sys/class/dmi/id/sys_vendor"));
    info.model = readTrimmedFile(QStringLiteral("/sys/class/dmi/id/product_name"));
    info.boardVendor = readTrimmedFile(QStringLiteral("/sys/class/dmi/id/board_vendor"));
    info.boardName = readTrimmedFile(QStringLiteral("/sys/class/dmi/id/board_name"));
    info.biosVersion = readTrimmedFile(QStringLiteral("/sys/class/dmi/id/bios_version"));
    info.biosDate = readTrimmedFile(QStringLiteral("/sys/class/dmi/id/bios_date"));
    info.osName = readOsPrettyName();
    info.kernelVersion = QSysInfo::kernelVersion();
    info.arch = QSysInfo::currentCpuArchitecture();

    // CPU details from /proc/cpuinfo & cpufreq
    {
        QSet<QString> coreIds;
        int logical = 0;
        const QString cpuText = readTrimmedFile(QStringLiteral("/proc/cpuinfo"));
        QString curPhysId;
        for (const QString &rawLine : cpuText.split('\n')) {
            const QString line = rawLine.trimmed();
            if (line.isEmpty()) {
                curPhysId.clear();
                continue;
            }
            const int colon = line.indexOf(':');
            if (colon == -1) continue;
            const QString key = line.left(colon).trimmed();
            const QString val = line.mid(colon + 1).trimmed();
            if (key == QLatin1String("model name") && info.cpuModel.isEmpty()) info.cpuModel = val;
            else if (key == QLatin1String("cache size") && info.cpuCache.isEmpty()) info.cpuCache = val;
            else if (key == QLatin1String("processor")) ++logical;
            else if (key == QLatin1String("physical id")) curPhysId = val;
            else if (key == QLatin1String("core id")) coreIds.insert(curPhysId + QLatin1Char(':') + val);
        }
        info.logicalCores = std::max(1, logical);
        info.physicalCores = !coreIds.isEmpty() ? coreIds.size() : info.logicalCores;

        QDir cpufreqDir(QStringLiteral("/sys/devices/system/cpu/cpufreq"));
        const QStringList policies = cpufreqDir.entryList({QStringLiteral("policy*")}, QDir::Dirs | QDir::NoDotAndDotDot);
        double maxMHz = 0.0;
        for (const QString &pol : policies) {
            const double kHz = readTrimmedFile(cpufreqDir.filePath(pol + QStringLiteral("/cpuinfo_max_freq"))).toDouble();
            maxMHz = std::max(maxMHz, kHz / 1000.0);
        }
        info.cpuMaxFreqMHz = maxMHz;
    }

    // Total RAM from /proc/meminfo
    {
        const QString memText = readTrimmedFile(QStringLiteral("/proc/meminfo"));
        for (const QString &rawLine : memText.split('\n', kSkipEmpty)) {
            const QString line = rawLine.trimmed();
            if (line.startsWith(QLatin1String("MemTotal:"))) {
                const QStringList parts = line.split(' ', kSkipEmpty);
                if (parts.size() >= 2) {
                    info.totalRamMB = parts[1].toDouble() / 1024.0;
                }
                break;
            }
        }
    }

    // RAM slot probing: try direct dmidecode (succeeds when running as root / permitted),
    // otherwise try EDAC sysfs if exposed; else NeedsAdmin (triggerable via UI button).
    {
        const QString dmiOut = runQuickCommand(QStringLiteral("dmidecode"), {QStringLiteral("-t"), QStringLiteral("16,17")}, 1500);
        if (!dmiOut.isEmpty() && parseDmidecodeMemory(dmiOut, info)) {
            info.ramSlotStatus = RamSlotProbeStatus::Detected;
        } else {
            QDir edacDir(QStringLiteral("/sys/devices/system/edac/mc"));
            const QStringList mcs = edacDir.entryList({QStringLiteral("mc*")}, QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QString &mc : mcs) {
                QDir mcDir(edacDir.filePath(mc));
                const QStringList dimms = mcDir.entryList({QStringLiteral("dimm*")}, QDir::Dirs | QDir::NoDotAndDotDot);
                for (const QString &d : dimms) {
                    const QString dPath = mcDir.filePath(d);
                    RamSlotInfo slot;
                    slot.locator = readTrimmedFile(dPath + QStringLiteral("/dimm_label"));
                    if (slot.locator.isEmpty()) slot.locator = d.toUpper();
                    const uint64_t mb = readTrimmedFile(dPath + QStringLiteral("/size")).toULongLong();
                    slot.sizeMB = mb;
                    slot.populated = (mb > 0);
                    slot.sizeText = slot.populated ? formatMemoryMB(static_cast<double>(mb)) : QStringLiteral("Empty");
                    slot.type = readTrimmedFile(dPath + QStringLiteral("/dimm_mem_type"));
                    info.ramSlots.push_back(slot);
                    ++info.ramTotalSlots;
                    if (slot.populated) ++info.ramUsedSlots;
                }
            }
            if (info.ramTotalSlots > 0) {
                info.ramSlotStatus = RamSlotProbeStatus::Detected;
            }
        }
    }

    // Physical storage drives via lsblk JSON, fallback to /sys/block
    {
        const QString lsblkOut = runQuickCommand(
            QStringLiteral("lsblk"),
            {QStringLiteral("-b"), QStringLiteral("-J"), QStringLiteral("-o"),
             QStringLiteral("NAME,TYPE,SIZE,ROTA,TRAN,MODEL")},
            2500);
        if (!lsblkOut.isEmpty()) {
            info.drives = parseLsblkJson(lsblkOut.toUtf8());
        }
        if (info.drives.isEmpty()) {
            QDir blockDir(QStringLiteral("/sys/block"));
            for (const QString &dev : blockDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                if (!SystemMonitor::isWholeDiskDevice(dev)) continue;
                const QString base = blockDir.filePath(dev);
                StorageDriveInfo d;
                d.name = dev;
                d.model = readTrimmedFile(base + QStringLiteral("/device/model"));
                if (d.model.isEmpty()) d.model = dev;
                d.sizeBytes = readTrimmedFile(base + QStringLiteral("/size")).toULongLong() * 512ULL;
                d.rotational = (readTrimmedFile(base + QStringLiteral("/queue/rotational")).toInt() != 0);
                d.transport = dev.startsWith(QLatin1String("nvme")) ? QStringLiteral("NVMe") : QStringLiteral("SATA");
                d.mediaType = d.rotational
                    ? QStringLiteral("HDD")
                    : (dev.startsWith(QLatin1String("nvme")) ? QStringLiteral("NVMe SSD") : QStringLiteral("SSD"));
                info.drives.push_back(d);
            }
        }
    }

    info.volumes = probeMountedVolumes();

    // PCI lookup via lspci + DRM + Net
    const QString lspciOut = runQuickCommand(QStringLiteral("lspci"), {}, 2000);
    const QHash<QString, QString> pciMap = parseLspciMap(lspciOut);

    // Graphics cards (/sys/class/drm/card*)
    {
        QSet<QString> seenSlots;
        QDir drmDir(QStringLiteral("/sys/class/drm"));
        const QStringList cards = drmDir.entryList({QStringLiteral("card*")}, QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &card : cards) {
            if (card.contains('-')) continue; // skip connector entries like card0-eDP-1
            const QString devPath = drmDir.filePath(card + QStringLiteral("/device"));
            if (!QFileInfo::exists(devPath)) continue;

            const QString slot = pciSlotFromDeviceSymlink(devPath);
            if (!slot.isEmpty() && seenSlots.contains(slot)) continue;
            if (!slot.isEmpty()) seenSlots.insert(slot);

            GpuDeviceInfo gpu;
            gpu.pciSlot = slot;
            gpu.vendor = pciVendorName(readTrimmedFile(devPath + QStringLiteral("/vendor")));
            const QString driverTarget = QFileInfo(devPath + QStringLiteral("/driver")).canonicalFilePath();
            gpu.driver = driverTarget.isEmpty() ? QStringLiteral("unknown") : QFileInfo(driverTarget).fileName();

            if (!slot.isEmpty() && pciMap.contains(slot)) {
                gpu.name = pciMap.value(slot);
            } else {
                const QString devId = readTrimmedFile(devPath + QStringLiteral("/device"));
                gpu.name = QStringLiteral("%1 Graphics (%2)").arg(gpu.vendor, devId);
            }

            const QString amdVram = readTrimmedFile(devPath + QStringLiteral("/mem_info_vram_total"));
            if (!amdVram.isEmpty()) {
                gpu.vramMB = amdVram.toULongLong() / (1024ULL * 1024ULL);
            }
            info.gpus.push_back(gpu);
        }

        // Fallback if DRM didn't list a PCI VGA/3D controller
        if (info.gpus.isEmpty()) {
            for (const QString &line : lspciOut.split('\n', kSkipEmpty)) {
                if (line.contains(QLatin1String("VGA compatible controller"), Qt::CaseInsensitive) ||
                    line.contains(QLatin1String("3D controller"), Qt::CaseInsensitive) ||
                    line.contains(QLatin1String("Display controller"), Qt::CaseInsensitive)) {
                    const int sp = line.indexOf(' ');
                    const int col = line.indexOf(':', sp + 1);
                    if (sp > 0 && col > sp) {
                        GpuDeviceInfo gpu;
                        gpu.pciSlot = normalizePciSlot(line.left(sp));
                        gpu.name = cleanPciDeviceName(line.mid(col + 1));
                        info.gpus.push_back(gpu);
                    }
                }
            }
        }
    }

    // Network adapters
    {
        const QHash<QString, QString> ipv4s = readIpv4Addresses();
        QDir netDir(QStringLiteral("/sys/class/net"));
        for (const QString &iface : netDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (iface == QLatin1String("lo")) continue;
            const QString base = netDir.filePath(iface);
            const QString devPath = base + QStringLiteral("/device");
            if (!QFileInfo::exists(devPath)) continue; // skip virtual bridges/veth

            NetworkAdapterInfo net;
            net.iface = iface;
            const bool isWifi = QFileInfo::exists(base + QStringLiteral("/wireless")) ||
                                iface.startsWith(QLatin1String("wl"));
            net.kind = isWifi ? QStringLiteral("Wi-Fi") : QStringLiteral("Ethernet");
            net.state = readTrimmedFile(base + QStringLiteral("/operstate"));
            if (net.state.isEmpty()) net.state = QStringLiteral("unknown");
            bool speedOk = false;
            const int spd = readTrimmedFile(base + QStringLiteral("/speed")).toInt(&speedOk);
            net.speedMbps = (speedOk && spd > 0) ? spd : -1;
            net.mac = readTrimmedFile(base + QStringLiteral("/address")).toUpper();
            net.ipv4 = ipv4s.value(iface);

            const QString slot = pciSlotFromDeviceSymlink(devPath);
            if (!slot.isEmpty() && pciMap.contains(slot)) {
                net.model = pciMap.value(slot);
            } else {
                net.model = net.kind + QStringLiteral(" Adapter");
            }
            info.networkAdapters.push_back(net);
        }
    }

    info.battery = probeBattery();
    return info;
}

DeviceDynamicInfo DeviceProbe::sampleDynamicInfo(const SystemStats &stats) {
    DeviceDynamicInfo dyn;
    dyn.cpuPercent = stats.cpuPercent;
    dyn.cpuFreqMHz = stats.cpuFreqMHz;
    dyn.cpuTempC = readCpuTemperatureC();
    dyn.memTotalMB = stats.memTotalMB;
    dyn.memUsedMB = stats.memUsedMB;
    dyn.memAvailableMB = stats.memAvailableMB;
    dyn.memCachedMB = stats.memCachedMB;
    dyn.memPercent = stats.memPercent;
    dyn.swapTotalMB = stats.swapTotalMB;
    dyn.swapUsedMB = stats.swapUsedMB;
    dyn.uptimeSeconds = stats.uptimeSeconds;

    const BatteryInfo bat = probeBattery();
    if (bat.present) {
        dyn.batteryPercent = bat.percent;
        dyn.batteryStatus = bat.status;
    }
    return dyn;
}

QVector<DisplayInfo> DeviceProbe::probeDisplays() {
    QVector<DisplayInfo> out;
    for (QScreen *scr : QGuiApplication::screens()) {
        if (!scr) continue;
        DisplayInfo d;
        d.name = scr->name();
        const QSize sz = scr->size();
        d.width = sz.width();
        d.height = sz.height();
        d.refreshHz = scr->refreshRate();
        out.push_back(d);
    }
    return out;
}

QVector<StorageVolumeInfo> DeviceProbe::probeMountedVolumes() {
    QVector<StorageVolumeInfo> vols;
    QSet<QString> seenDevices;

    for (const QStorageInfo &st : QStorageInfo::mountedVolumes()) {
        if (!st.isValid() || !st.isReady()) continue;
        const QString fs = QString::fromUtf8(st.fileSystemType());
        const QString dev = QString::fromUtf8(st.device());
        const QString mount = st.rootPath();

        if (fs == QLatin1String("tmpfs") || fs == QLatin1String("devtmpfs") ||
            fs == QLatin1String("squashfs") || fs == QLatin1String("overlay") ||
            fs.isEmpty()) {
            continue;
        }
        if (dev.startsWith(QLatin1String("/dev/loop")) || !dev.startsWith(QLatin1Char('/'))) {
            continue;
        }
        if (mount.startsWith(QLatin1String("/snap/")) || mount.startsWith(QLatin1String("/run/"))) {
            continue;
        }
        if (st.bytesTotal() <= 0) continue;

        // Avoid duplicate bind-mounted device entries; prefer "/" if present.
        if (seenDevices.contains(dev)) {
            if (mount == QLatin1String("/")) {
                for (auto &existing : vols) {
                    if (existing.device == dev) {
                        existing.mountPoint = mount;
                        break;
                    }
                }
            }
            continue;
        }
        seenDevices.insert(dev);

        StorageVolumeInfo v;
        v.mountPoint = mount;
        v.device = dev;
        v.fsType = fs;
        v.totalBytes = static_cast<uint64_t>(st.bytesTotal());
        v.freeBytes = static_cast<uint64_t>(std::max<qint64>(0, st.bytesAvailable()));
        v.usedBytes = (v.totalBytes >= v.freeBytes) ? (v.totalBytes - v.freeBytes) : 0ULL;
        vols.push_back(v);
    }

    std::sort(vols.begin(), vols.end(), [](const StorageVolumeInfo &a, const StorageVolumeInfo &b) {
        if (a.mountPoint == QLatin1String("/")) return true;
        if (b.mountPoint == QLatin1String("/")) return false;
        return a.totalBytes > b.totalBytes;
    });
    return vols;
}

QVector<StorageDriveInfo> DeviceProbe::parseLsblkJson(const QByteArray &json) {
    QVector<StorageDriveInfo> drives;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject()) return drives;

    const QJsonArray arr = doc.object().value(QStringLiteral("blockdevices")).toArray();
    for (const QJsonValue &val : arr) {
        const QJsonObject obj = val.toObject();
        if (obj.value(QStringLiteral("type")).toString() != QLatin1String("disk")) continue;
        const QString name = obj.value(QStringLiteral("name")).toString();
        if (name.startsWith(QLatin1String("loop")) || name.startsWith(QLatin1String("ram")) ||
            name.startsWith(QLatin1String("zram"))) {
            continue;
        }

        StorageDriveInfo d;
        d.name = name;
        d.model = obj.value(QStringLiteral("model")).toString().trimmed();
        if (d.model.isEmpty()) d.model = name;
        d.sizeBytes = static_cast<uint64_t>(std::max(0.0, obj.value(QStringLiteral("size")).toDouble()));
        d.rotational = obj.value(QStringLiteral("rota")).toBool(false);
        const QString tran = obj.value(QStringLiteral("tran")).toString().trimmed().toUpper();
        d.transport = tran.isEmpty() ? (name.startsWith(QLatin1String("nvme")) ? QStringLiteral("NVMe") : QStringLiteral("Disk")) : tran;

        if (d.rotational) {
            d.mediaType = QStringLiteral("HDD");
        } else if (d.transport == QLatin1String("NVME") || name.startsWith(QLatin1String("nvme"))) {
            d.mediaType = QStringLiteral("NVMe SSD");
        } else if (d.transport == QLatin1String("SATA")) {
            d.mediaType = QStringLiteral("SATA SSD");
        } else {
            d.mediaType = QStringLiteral("SSD");
        }
        drives.push_back(d);
    }
    return drives;
}

QHash<QString, QString> DeviceProbe::parseLspciMap(const QString &lspciOutput) {
    QHash<QString, QString> map;
    for (const QString &line : lspciOutput.split('\n', kSkipEmpty)) {
        const int sp = line.indexOf(' ');
        if (sp <= 0) continue;
        const int col = line.indexOf(':', sp + 1);
        if (col <= sp) continue;
        const QString slot = normalizePciSlot(line.left(sp));
        const QString name = cleanPciDeviceName(line.mid(col + 1));
        if (!slot.isEmpty() && !name.isEmpty()) {
            map.insert(slot, name);
        }
    }
    return map;
}

bool DeviceProbe::parseDmidecodeMemory(const QString &output, DeviceHardwareInfo &hw) {
    QVector<RamSlotInfo> parsedSlots;
    int arrayDevices = 0;
    QString maxCap;
    QString typeSummary;

    const QStringList lines = output.split('\n');
    enum Section { None, ArraySec, DeviceSec };
    Section sec = None;
    RamSlotInfo curSlot;

    auto flushSlot = [&]() {
        if (sec == DeviceSec && (!curSlot.locator.isEmpty() || !curSlot.sizeText.isEmpty())) {
            parsedSlots.push_back(curSlot);
        }
        curSlot = RamSlotInfo{};
    };

    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty()) continue;

        if (line == QLatin1String("Physical Memory Array")) {
            flushSlot();
            sec = ArraySec;
            continue;
        }
        if (line == QLatin1String("Memory Device")) {
            flushSlot();
            sec = DeviceSec;
            continue;
        }
        if (line.startsWith(QLatin1String("Handle "))) {
            flushSlot();
            sec = None;
            continue;
        }

        const int colon = line.indexOf(':');
        if (colon == -1) continue;
        const QString key = line.left(colon).trimmed();
        const QString val = line.mid(colon + 1).trimmed();

        if (sec == ArraySec) {
            if (key == QLatin1String("Maximum Capacity")) maxCap = val;
            else if (key == QLatin1String("Number Of Devices")) arrayDevices = val.toInt();
        } else if (sec == DeviceSec) {
            if (key == QLatin1String("Locator")) {
                curSlot.locator = val;
            } else if (key == QLatin1String("Bank Locator") && curSlot.locator.isEmpty()) {
                curSlot.locator = val;
            } else if (key == QLatin1String("Size")) {
                if (val.contains(QLatin1String("No Module"), Qt::CaseInsensitive) ||
                    val.startsWith(QLatin1String("0 "))) {
                    curSlot.populated = false;
                    curSlot.sizeText = QStringLiteral("Empty");
                    curSlot.sizeMB = 0;
                } else {
                    curSlot.populated = true;
                    curSlot.sizeText = val;
                    const QStringList p = val.split(' ', kSkipEmpty);
                    if (!p.isEmpty()) {
                        const uint64_t num = p[0].toULongLong();
                        if (p.size() >= 2 && p[1].compare(QLatin1String("GB"), Qt::CaseInsensitive) == 0) {
                            curSlot.sizeMB = num * 1024ULL;
                        } else {
                            curSlot.sizeMB = num;
                        }
                    }
                }
            } else if (key == QLatin1String("Form Factor") && val != QLatin1String("Unknown")) {
                curSlot.formFactor = val;
            } else if (key == QLatin1String("Type") && val != QLatin1String("Unknown")) {
                curSlot.type = val;
            } else if (key == QLatin1String("Configured Memory Speed") && val != QLatin1String("Unknown")) {
                curSlot.speedText = val;
            } else if (key == QLatin1String("Speed") && curSlot.speedText.isEmpty() && val != QLatin1String("Unknown")) {
                curSlot.speedText = val;
            } else if (key == QLatin1String("Manufacturer") &&
                       !val.contains(QLatin1String("Not Specified"), Qt::CaseInsensitive) &&
                       val != QLatin1String("Unknown")) {
                curSlot.manufacturer = val;
            }
        }
    }
    flushSlot();

    if (parsedSlots.isEmpty() && arrayDevices <= 0) return false;

    hw.ramSlots = parsedSlots;
    hw.ramTotalSlots = !parsedSlots.isEmpty() ? parsedSlots.size() : arrayDevices;
    hw.ramUsedSlots = 0;
    for (const auto &s : parsedSlots) {
        if (s.populated) {
            ++hw.ramUsedSlots;
            if (typeSummary.isEmpty() && !s.type.isEmpty()) {
                typeSummary = s.type;
                if (!s.speedText.isEmpty()) typeSummary += QStringLiteral(" • ") + s.speedText;
            }
        }
    }
    hw.ramMaxCapacity = maxCap;
    hw.ramTypeSummary = typeSummary;
    hw.ramSlotStatus = RamSlotProbeStatus::Detected;
    return true;
}

QString DeviceProbe::formatBytesGB(uint64_t bytes) {
    const double gb = static_cast<double>(bytes) / 1e9;
    if (gb >= 1000.0) {
        return QString("%1 TB").arg(gb / 1000.0, 0, 'f', 2);
    }
    if (gb >= 100.0) {
        return QString("%1 GB").arg(gb, 0, 'f', 0);
    }
    return QString("%1 GB").arg(gb, 0, 'f', 1);
}

QString DeviceProbe::formatMemoryMB(double mb) {
    if (mb >= 1024.0) {
        return QString("%1 GB").arg(mb / 1024.0, 0, 'f', 1);
    }
    return QString("%1 MB").arg(mb, 0, 'f', 0);
}

QString DeviceProbe::buildPlainTextSummary(const DeviceHardwareInfo &hw, const DeviceDynamicInfo &dyn) {
    QString out;
    QTextStream ts(&out);
    ts << "=== SYSTEM & MOTHERBOARD ===\n";
    ts << "Device: " << (hw.vendor + " " + hw.model).trimmed() << "\n";
    ts << "Hostname: " << hw.hostname << "\n";
    ts << "Board: " << (hw.boardVendor + " " + hw.boardName).trimmed() << "\n";
    ts << "BIOS: " << hw.biosVersion << (hw.biosDate.isEmpty() ? QString() : (" (" + hw.biosDate + ")")) << "\n";
    ts << "OS: " << hw.osName << " | Kernel: " << hw.kernelVersion << " (" << hw.arch << ")\n\n";

    ts << "=== PROCESSOR ===\n";
    ts << "CPU: " << hw.cpuModel << "\n";
    ts << "Cores / Threads: " << hw.physicalCores << " / " << hw.logicalCores << "\n";
    if (dyn.cpuFreqMHz > 0) ts << "Current Clock: " << QString::number(dyn.cpuFreqMHz / 1000.0, 'f', 2) << " GHz\n";
    if (dyn.cpuTempC > 0) ts << "Temperature: " << QString::number(dyn.cpuTempC, 'f', 1) << " C\n";
    ts << "\n";

    ts << "=== MEMORY ===\n";
    ts << "Total RAM: " << formatMemoryMB(hw.totalRamMB > 0 ? hw.totalRamMB : dyn.memTotalMB) << "\n";
    if (hw.ramSlotStatus == RamSlotProbeStatus::Detected) {
        ts << "Slots: " << hw.ramUsedSlots << " of " << hw.ramTotalSlots << " used";
        if (!hw.ramTypeSummary.isEmpty()) ts << " (" << hw.ramTypeSummary << ")";
        ts << "\n";
        for (const auto &s : hw.ramSlots) {
            ts << "  - " << s.locator << ": " << s.sizeText
               << (s.type.isEmpty() ? QString() : (" " + s.type))
               << (s.speedText.isEmpty() ? QString() : (" " + s.speedText)) << "\n";
        }
    } else {
        ts << "Slots: Admin probe required\n";
    }
    ts << "\n";

    ts << "=== STORAGE ===\n";
    for (const auto &d : hw.drives) {
        ts << "Drive: " << d.model << " (" << d.mediaType << ", " << formatBytesGB(d.sizeBytes) << ")\n";
    }
    for (const auto &v : hw.volumes) {
        ts << "Volume " << v.mountPoint << " (" << v.fsType << "): "
           << formatBytesGB(v.usedBytes) << " used / " << formatBytesGB(v.totalBytes)
           << " (" << formatBytesGB(v.freeBytes) << " free)\n";
    }
    ts << "\n";

    ts << "=== GRAPHICS ===\n";
    for (const auto &g : hw.gpus) {
        ts << "GPU: " << g.name << " [driver: " << g.driver << "]\n";
    }
    for (const auto &disp : hw.displays) {
        ts << "Display (" << disp.name << "): " << disp.width << "x" << disp.height
           << " @ " << QString::number(disp.refreshHz, 'f', 0) << " Hz\n";
    }
    ts << "\n";

    ts << "=== NETWORK ===\n";
    for (const auto &n : hw.networkAdapters) {
        ts << n.iface << " (" << n.kind << "): " << n.model << " [" << n.state << "]";
        if (!n.ipv4.isEmpty()) ts << " IP " << n.ipv4;
        if (!n.mac.isEmpty()) ts << " MAC " << n.mac;
        ts << "\n";
    }
    if (hw.battery.present) {
        ts << "\n=== BATTERY ===\n";
        ts << "Battery: " << hw.battery.model << " (" << hw.battery.manufacturer << ") "
           << dyn.batteryPercent << "% (" << dyn.batteryStatus << ")";
        if (hw.battery.healthPercent > 0) {
            ts << " Health: " << QString::number(hw.battery.healthPercent, 'f', 0) << "%";
        }
        ts << "\n";
    }
    return out;
}
