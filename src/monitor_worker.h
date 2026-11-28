#pragma once

#include "device_info.h"
#include "system_monitor.h"

#include <QMutex>
#include <QObject>
#include <QTimer>
#include <QVector>
#include <atomic>

struct MonitorSnapshot {
    SystemStats stats;
    QVector<ProcessInfo> processes;
    QVector<UserAggregate> users;
};

Q_DECLARE_METATYPE(SystemStats)
Q_DECLARE_METATYPE(ProcessInfo)
Q_DECLARE_METATYPE(UserAggregate)
Q_DECLARE_METATYPE(MonitorSnapshot)

class MonitorWorker : public QObject {
    Q_OBJECT
public:
    explicit MonitorWorker(QObject *parent = nullptr);
    ~MonitorWorker() override = default;

    void requestStop();
    bool takePendingSnapshot(MonitorSnapshot &out);

public slots:
    void start();
    void setInterval(int intervalMs);
    void setPaused(bool paused);
    void requestImmediateRefresh(bool ignorePause = true);
    void probeDeviceInfo();

signals:
    void snapshotAvailable();
    void deviceInfoReady(const DeviceHardwareInfo &hw);

private:
    void sampleNow(bool ignorePause);

    SystemMonitor m_monitor;
    QTimer *m_timer = nullptr;
    int m_intervalMs = 1500;
    bool m_paused = false;
    std::atomic<bool> m_stopRequested{false};

    QMutex m_snapshotMutex;
    MonitorSnapshot m_pendingSnapshot;
    bool m_hasPendingSnapshot = false;
    bool m_deliveryQueued = false;
};
