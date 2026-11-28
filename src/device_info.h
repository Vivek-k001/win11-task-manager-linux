#pragma once

#include "system_monitor.h"

#include <QMetaType>
#include <QString>
#include <QVector>
#include <cstdint>

struct RamSlotInfo {
    QString locator;
    QString sizeText;
    uint64_t sizeMB = 0;
    bool populated = false;
    QString type;
    QString speedText;
    QString formFactor;
    QString manufacturer;
};

struct StorageDriveInfo {
    QString name;
    QString model;
    QString mediaType;   // e.g. "NVMe SSD", "SATA SSD", "SSD", "HDD"
    QString transport;
    uint64_t sizeBytes = 0;
    bool rotational = false;
};

struct StorageVolumeInfo {
    QString mountPoint;
    QString device;
    QString fsType;
    uint64_t totalBytes = 0;
    uint64_t usedBytes = 0;
    uint64_t freeBytes = 0;
};

struct GpuDeviceInfo {
    QString name;
    QString vendor;
    QString driver;
    QString pciSlot;
    uint64_t vramMB = 0;
};

struct NetworkAdapterInfo {
    QString iface;
    QString kind; // "Wi-Fi" or "Ethernet"
    QString model;
    QString state;
    int speedMbps = -1;
    QString mac;
    QString ipv4;
};

struct BatteryInfo {
    bool present = false;
    QString model;
    QString manufacturer;
    int percent = 0;
    QString status;
    double healthPercent = 0.0;
    double fullWh = 0.0;
    double designWh = 0.0;
};

struct DisplayInfo {
    QString name;
    int width = 0;
    int height = 0;
    double refreshHz = 0.0;
};

enum class RamSlotProbeStatus {
    NeedsAdmin,
    Detected,
    Unavailable
};

struct DeviceHardwareInfo {
    // System / Identity
    QString hostname;
    QString vendor;
    QString model;
    QString boardVendor;
    QString boardName;
    QString biosVersion;
    QString biosDate;
    QString osName;
    QString kernelVersion;
    QString arch;

    // Processor
    QString cpuModel;
    int physicalCores = 1;
    int logicalCores = 1;
    double cpuMaxFreqMHz = 0.0;
    QString cpuCache;

    // Memory & RAM slots
    double totalRamMB = 0.0;
    RamSlotProbeStatus ramSlotStatus = RamSlotProbeStatus::NeedsAdmin;
    int ramTotalSlots = 0;
    int ramUsedSlots = 0;
    QString ramMaxCapacity;
    QString ramTypeSummary;
    QVector<RamSlotInfo> ramSlots;

    // Storage, Graphics, Network, Power, Displays
    QVector<StorageDriveInfo> drives;
    QVector<StorageVolumeInfo> volumes;
    QVector<GpuDeviceInfo> gpus;
    QVector<NetworkAdapterInfo> networkAdapters;
    BatteryInfo battery;
    QVector<DisplayInfo> displays;
};

struct DeviceDynamicInfo {
    double cpuPercent = 0.0;
    double cpuFreqMHz = 0.0;
    double cpuTempC = -1.0;
    double memTotalMB = 0.0;
    double memUsedMB = 0.0;
    double memAvailableMB = 0.0;
    double memCachedMB = 0.0;
    double memPercent = 0.0;
    double swapTotalMB = 0.0;
    double swapUsedMB = 0.0;
    uint64_t uptimeSeconds = 0;
    int batteryPercent = -1;
    QString batteryStatus;
};

Q_DECLARE_METATYPE(DeviceHardwareInfo)
Q_DECLARE_METATYPE(DeviceDynamicInfo)

class DeviceProbe {
public:
    static DeviceHardwareInfo probeStaticInfo();
    static DeviceDynamicInfo sampleDynamicInfo(const SystemStats &stats);
    static QVector<DisplayInfo> probeDisplays();
    static QVector<StorageVolumeInfo> probeMountedVolumes();

    static QString formatBytesGB(uint64_t bytes);
    static QString formatMemoryMB(double mb);
    static QString buildPlainTextSummary(const DeviceHardwareInfo &hw, const DeviceDynamicInfo &dyn);

    // Pure parsers exposed for unit testing
    static QVector<StorageDriveInfo> parseLsblkJson(const QByteArray &json);
    static QHash<QString, QString> parseLspciMap(const QString &lspciOutput);
    static bool parseDmidecodeMemory(const QString &output, DeviceHardwareInfo &hw);
};
