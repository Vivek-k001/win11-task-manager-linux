#include "monitor_worker.h"

#include <QMutexLocker>

MonitorWorker::MonitorWorker(QObject *parent) : QObject(parent) {}

void MonitorWorker::requestStop() {
    m_stopRequested.store(true, std::memory_order_release);
}

bool MonitorWorker::takePendingSnapshot(MonitorSnapshot &out) {
    QMutexLocker locker(&m_snapshotMutex);
    m_deliveryQueued = false;
    if (!m_hasPendingSnapshot) return false;
    out = std::move(m_pendingSnapshot);
    m_hasPendingSnapshot = false;
    return true;
}

void MonitorWorker::start() {
    if (m_stopRequested.load(std::memory_order_acquire)) return;

    if (!m_timer) {
        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, [this]() { sampleNow(false); });
    }
    m_timer->start(m_intervalMs);

    sampleNow(true);
    probeDeviceInfo();
    QTimer::singleShot(350, this, [this]() { sampleNow(false); });
}

void MonitorWorker::probeDeviceInfo() {
    if (m_stopRequested.load(std::memory_order_acquire)) return;
    const DeviceHardwareInfo hw = DeviceProbe::probeStaticInfo();
    if (!m_stopRequested.load(std::memory_order_acquire)) {
        emit deviceInfoReady(hw);
    }
}

void MonitorWorker::setInterval(int intervalMs) {
    m_intervalMs = std::max(100, intervalMs);
    if (m_timer) m_timer->setInterval(m_intervalMs);
}

void MonitorWorker::setPaused(bool paused) {
    m_paused = paused;
}

void MonitorWorker::requestImmediateRefresh(bool ignorePause) {
    sampleNow(ignorePause);
}

void MonitorWorker::sampleNow(bool ignorePause) {
    if (m_stopRequested.load(std::memory_order_acquire)) return;
    if (!ignorePause && m_paused) return;

    MonitorSnapshot snap;
    snap.stats = m_monitor.sampleSystem();
    if (m_stopRequested.load(std::memory_order_acquire)) return;

    snap.processes = m_monitor.sampleProcesses(snap.stats.memTotalMB);
    if (m_stopRequested.load(std::memory_order_acquire)) return;

    snap.stats.totalProcesses = snap.processes.size();
    int threads = 0;
    for (const auto &p : snap.processes) threads += p.threads;
    snap.stats.totalThreads = threads;
    snap.users = SystemMonitor::aggregateUsers(snap.processes);

    bool shouldEmit = false;
    {
        QMutexLocker locker(&m_snapshotMutex);
        m_pendingSnapshot = std::move(snap);
        m_hasPendingSnapshot = true;
        if (!m_deliveryQueued) {
            m_deliveryQueued = true;
            shouldEmit = true;
        }
    }
    if (shouldEmit) {
        emit snapshotAvailable();
    }
}
