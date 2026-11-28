#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QVector>
#include <cstdint>

struct ProcessInfo {
    int pid = 0;
    QString name;
    QString cmdline;
    QString user;
    QString state;
    int threads = 1;
    double cpuPercent = 0.0;
    double memoryMB = 0.0;
    double memoryPercent = 0.0;
};

struct UserAggregate {
    QString user;
    int processCount = 0;
    double cpuPercent = 0.0;
    double memoryMB = 0.0;
};

struct SystemStats {
    // CPU
    double cpuPercent = 0.0;
    QString cpuModel;
    int cpuCores = 1;
    double cpuFreqMHz = 0.0;

    // Memory
    double memTotalMB = 0.0;
    double memUsedMB = 0.0;
    double memAvailableMB = 0.0;
    double memCachedMB = 0.0;
    double memPercent = 0.0;
    double swapTotalMB = 0.0;
    double swapUsedMB = 0.0;

    // Disk
    double diskReadKBps = 0.0;
    double diskWriteKBps = 0.0;
    double diskTotalGB = 0.0;
    double diskUsedGB = 0.0;

    // Network
    QString netInterface;
    double netRecvKBps = 0.0;
    double netSendKBps = 0.0;

    // System
    uint64_t uptimeSeconds = 0;
    int totalProcesses = 0;
    int totalThreads = 0;
};

class SystemMonitor {
public:
    SystemMonitor();

    SystemStats sampleSystem();
    QVector<ProcessInfo> sampleProcesses(double totalMemMB);

    static QVector<UserAggregate> aggregateUsers(const QVector<ProcessInfo> &procs);
    static bool terminateProcess(int pid, bool forceKill = false);
    static QString formatUptime(uint64_t seconds);
    static bool isWholeDiskDevice(const QString &dev);
    static QStringList splitCommandLine(const QString &command);

private:
    struct CpuTicks {
        uint64_t total = 0;
        uint64_t idle = 0;
    };

    struct CachedProcMeta {
        uint64_t startTimeTicks = 0;
        uint32_t statUid = 0;
        bool hasStatUid = false;
        QByteArray comm;
        QString user;
        QString cmdline;
    };

    CpuTicks readCpuTicks();
    QString lookupUser(uint32_t uid);
    void loadCpuStaticInfo();

    CpuTicks m_prevCpuTicks;
    bool m_hasPrevDisk = false;
    bool m_hasPrevNet = false;
    uint64_t m_prevDiskReadSectors = 0;
    uint64_t m_prevDiskWriteSectors = 0;
    uint64_t m_prevNetRxBytes = 0;
    uint64_t m_prevNetTxBytes = 0;
    qint64 m_lastSampleMs = 0;
    qint64 m_lastProcSampleMs = 0;

    QHash<int, uint64_t> m_prevProcTicks;
    QHash<int, CachedProcMeta> m_procMetaCache;
    QHash<uint32_t, QString> m_uidCache;
    QByteArray m_ioBuf;

    QString m_cpuModel;
    QString m_lastNetIface;
    int m_cpuCores = 1;
    long m_clockTicksPerSec = 100;
    long m_pageSizeKB = 4;
};
