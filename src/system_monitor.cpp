#include "system_monitor.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QStringList>
#include <QtGlobal>
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <pwd.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace {

bool allAsciiLower(const QString &s, int from) {
    if (from >= s.size()) return false;
    for (int i = from; i < s.size(); ++i) {
        const char ch = s[i].toLatin1();
        if (ch < 'a' || ch > 'z') return false;
    }
    return true;
}

bool allAsciiDigits(const QString &s, int from, int to = -1) {
    const int end = (to < 0) ? s.size() : to;
    if (from >= end) return false;
    for (int i = from; i < end; ++i) {
        if (!s[i].isDigit()) return false;
    }
    return true;
}

bool readFileIntoBuffer(const char *path, QByteArray &out, int maxBytes = 65536) {
    out.resize(0);
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;

    char chunk[4096];
    while (out.size() < maxBytes) {
        const int want = std::min<int>(sizeof(chunk), maxBytes - out.size());
        const ssize_t n = ::read(fd, chunk, static_cast<size_t>(want));
        if (n > 0) {
            out.append(chunk, static_cast<int>(n));
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    ::close(fd);
    return !out.isEmpty();
}

ssize_t readFdFully(int fd, char *buf, size_t maxBytes) {
    size_t total = 0;
    while (total < maxBytes) {
        const ssize_t n = ::read(fd, buf + total, maxBytes - total);
        if (n > 0) {
            total += static_cast<size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    return static_cast<ssize_t>(total);
}

int parsePositivePid(const char *name) {
    if (!name || !name[0]) return -1;
    unsigned long long val = 0;
    for (const char *p = name; *p; ++p) {
        if (*p < '0' || *p > '9') return -1;
        val = val * 10 + static_cast<unsigned long long>(*p - '0');
        if (val > 0x7fffffffULL) return -1;
    }
    return (val > 0) ? static_cast<int>(val) : -1;
}

uint64_t parseU64Range(const char *start, const char *end) {
    uint64_t v = 0;
    for (const char *p = start; p < end; ++p) {
        if (*p >= '0' && *p <= '9') {
            v = v * 10 + static_cast<uint64_t>(*p - '0');
        }
    }
    return v;
}

const char *skipSpaces(const char *p, const char *end) {
    while (p < end && (*p == ' ' || *p == '\t')) ++p;
    return p;
}

const char *findTokenEnd(const char *p, const char *end) {
    while (p < end && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') ++p;
    return p;
}

} // namespace

SystemMonitor::SystemMonitor() {
    m_clockTicksPerSec = sysconf(_SC_CLK_TCK);
    if (m_clockTicksPerSec <= 0) m_clockTicksPerSec = 100;
    m_pageSizeKB = sysconf(_SC_PAGESIZE) / 1024;
    if (m_pageSizeKB <= 0) m_pageSizeKB = 4;

    m_ioBuf.reserve(32768);
    loadCpuStaticInfo();
    m_prevCpuTicks = readCpuTicks();
    m_lastSampleMs = QDateTime::currentMSecsSinceEpoch();
    m_lastProcSampleMs = m_lastSampleMs;
}

void SystemMonitor::loadCpuStaticInfo() {
    int cores = 0;
    if (readFileIntoBuffer("/proc/cpuinfo", m_ioBuf, 131072)) {
        const char *cur = m_ioBuf.constData();
        const char *end = cur + m_ioBuf.size();
        while (cur < end) {
            const char *nl = static_cast<const char *>(std::memchr(cur, '\n', static_cast<size_t>(end - cur)));
            const char *lineEnd = nl ? nl : end;
            const size_t len = static_cast<size_t>(lineEnd - cur);
            if (m_cpuModel.isEmpty() && len >= 10 && std::memcmp(cur, "model name", 10) == 0) {
                const char *colon = static_cast<const char *>(std::memchr(cur, ':', len));
                if (colon) {
                    m_cpuModel = QString::fromUtf8(colon + 1, static_cast<int>(lineEnd - (colon + 1))).trimmed();
                }
            } else if (len >= 9 && std::memcmp(cur, "processor", 9) == 0) {
                ++cores;
            }
            cur = nl ? (nl + 1) : end;
        }
    }
    if (cores > 0) m_cpuCores = cores;
    if (m_cpuModel.isEmpty()) m_cpuModel = QStringLiteral("Linux Processor");
}

SystemMonitor::CpuTicks SystemMonitor::readCpuTicks() {
    CpuTicks ticks;
    char buf[512];
    const int fd = ::open("/proc/stat", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return ticks;
    const ssize_t n = readFdFully(fd, buf, sizeof(buf) - 1);
    ::close(fd);
    if (n <= 0) return ticks;
    buf[n] = '\0';

    const char *end = buf + n;
    const char *nl = static_cast<const char *>(std::memchr(buf, '\n', static_cast<size_t>(n)));
    const char *lineEnd = nl ? nl : end;
    const char *p = skipSpaces(buf, lineEnd);
    const char *tokEnd = findTokenEnd(p, lineEnd);
    if (tokEnd - p != 3 || std::memcmp(p, "cpu", 3) != 0) return ticks;

    uint64_t sum = 0;
    uint64_t idle = 0;
    int fieldIdx = 0;
    p = skipSpaces(tokEnd, lineEnd);
    while (p < lineEnd) {
        tokEnd = findTokenEnd(p, lineEnd);
        const uint64_t val = parseU64Range(p, tokEnd);
        sum += val;
        if (fieldIdx == 3 || fieldIdx == 4) { // idle + iowait
            idle += val;
        }
        ++fieldIdx;
        p = skipSpaces(tokEnd, lineEnd);
    }
    if (fieldIdx >= 4) {
        ticks.total = sum;
        ticks.idle = idle;
    }
    return ticks;
}

QString SystemMonitor::lookupUser(uint32_t uid) {
    auto it = m_uidCache.find(uid);
    if (it != m_uidCache.end()) return *it;
    struct passwd pwd {};
    struct passwd *result = nullptr;
    char buf[1024];
    QString name;
    if (::getpwuid_r(uid, &pwd, buf, sizeof(buf), &result) == 0 && result) {
        name = QString::fromUtf8(result->pw_name);
    } else {
        name = QString::number(uid);
    }
    m_uidCache.insert(uid, name);
    return name;
}

SystemStats SystemMonitor::sampleSystem() {
    SystemStats stats;
    stats.cpuModel = m_cpuModel;
    stats.cpuCores = m_cpuCores;

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const double dtSec = std::max(0.1, (nowMs - m_lastSampleMs) / 1000.0);
    m_lastSampleMs = nowMs;

    // CPU usage
    const CpuTicks curTicks = readCpuTicks();
    if (curTicks.total > m_prevCpuTicks.total) {
        const uint64_t totalDiff = curTicks.total - m_prevCpuTicks.total;
        const uint64_t idleDiff = (curTicks.idle >= m_prevCpuTicks.idle)
            ? std::min(totalDiff, curTicks.idle - m_prevCpuTicks.idle)
            : 0;
        stats.cpuPercent = std::clamp(100.0 * (totalDiff - idleDiff) / static_cast<double>(totalDiff), 0.0, 100.0);
    }
    if (curTicks.total > 0) {
        m_prevCpuTicks = curTicks;
    }

    // CPU frequency (/proc/cpuinfo, with sysfs cpufreq fallback)
    {
        double sumMHz = 0.0;
        int count = 0;
        if (readFileIntoBuffer("/proc/cpuinfo", m_ioBuf, 131072)) {
            const char *cur = m_ioBuf.constData();
            const char *end = cur + m_ioBuf.size();
            while (cur < end) {
                const char *nl = static_cast<const char *>(std::memchr(cur, '\n', static_cast<size_t>(end - cur)));
                const char *lineEnd = nl ? nl : end;
                const size_t len = static_cast<size_t>(lineEnd - cur);
                if (len >= 7 && std::memcmp(cur, "cpu MHz", 7) == 0) {
                    const char *colon = static_cast<const char *>(std::memchr(cur, ':', len));
                    if (colon) {
                        sumMHz += std::strtod(colon + 1, nullptr);
                        ++count;
                    }
                }
                cur = nl ? (nl + 1) : end;
            }
        }
        if (count > 0) {
            stats.cpuFreqMHz = sumMHz / count;
        } else {
            QDir cpufreqDir(QStringLiteral("/sys/devices/system/cpu/cpufreq"));
            const QStringList policies = cpufreqDir.entryList({QStringLiteral("policy*")}, QDir::Dirs | QDir::NoDotAndDotDot);
            double sysSumMHz = 0.0;
            int sysCount = 0;
            for (const QString &pol : policies) {
                QFile sf(cpufreqDir.filePath(pol + QStringLiteral("/scaling_cur_freq")));
                if (sf.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    const double kHz = QString::fromUtf8(sf.readAll()).trimmed().toDouble();
                    if (kHz > 0.0) {
                        sysSumMHz += kHz / 1000.0;
                        ++sysCount;
                    }
                }
            }
            if (sysCount > 0) stats.cpuFreqMHz = sysSumMHz / sysCount;
        }
    }

    // Memory
    if (readFileIntoBuffer("/proc/meminfo", m_ioBuf, 8192)) {
        double totalKB = 0, availKB = 0, cachedKB = 0, swapTotalKB = 0, swapFreeKB = 0;
        int foundMask = 0;
        const char *cur = m_ioBuf.constData();
        const char *end = cur + m_ioBuf.size();
        while (cur < end && foundMask != 0x1f) {
            const char *nl = static_cast<const char *>(std::memchr(cur, '\n', static_cast<size_t>(end - cur)));
            const char *lineEnd = nl ? nl : end;
            const size_t len = static_cast<size_t>(lineEnd - cur);
            if (len >= 9 && std::memcmp(cur, "MemTotal:", 9) == 0) {
                totalKB = std::strtod(cur + 9, nullptr);
                foundMask |= 1;
            } else if (len >= 13 && std::memcmp(cur, "MemAvailable:", 13) == 0) {
                availKB = std::strtod(cur + 13, nullptr);
                foundMask |= 2;
            } else if (len >= 7 && std::memcmp(cur, "Cached:", 7) == 0) {
                cachedKB = std::strtod(cur + 7, nullptr);
                foundMask |= 4;
            } else if (len >= 10 && std::memcmp(cur, "SwapTotal:", 10) == 0) {
                swapTotalKB = std::strtod(cur + 10, nullptr);
                foundMask |= 8;
            } else if (len >= 9 && std::memcmp(cur, "SwapFree:", 9) == 0) {
                swapFreeKB = std::strtod(cur + 9, nullptr);
                foundMask |= 16;
            }
            cur = nl ? (nl + 1) : end;
        }
        stats.memTotalMB = totalKB / 1024.0;
        stats.memAvailableMB = availKB / 1024.0;
        stats.memUsedMB = std::max(0.0, stats.memTotalMB - stats.memAvailableMB);
        stats.memCachedMB = cachedKB / 1024.0;
        if (stats.memTotalMB > 0) stats.memPercent = (stats.memUsedMB / stats.memTotalMB) * 100.0;
        stats.swapTotalMB = swapTotalKB / 1024.0;
        stats.swapUsedMB = std::max(0.0, (swapTotalKB - swapFreeKB) / 1024.0);
    }

    // Disk space & I/O
    {
        struct statvfs vfs {};
        if (statvfs("/", &vfs) == 0) {
            const double totalBytes = static_cast<double>(vfs.f_blocks) * vfs.f_frsize;
            const double availBytes = static_cast<double>(vfs.f_bavail) * vfs.f_frsize;
            stats.diskTotalGB = totalBytes / (1024.0 * 1024.0 * 1024.0);
            stats.diskUsedGB = std::max(0.0, (totalBytes - availBytes) / (1024.0 * 1024.0 * 1024.0));
        }

        if (readFileIntoBuffer("/proc/diskstats", m_ioBuf, 65536)) {
            uint64_t readSectors = 0, writeSectors = 0;
            const char *cur = m_ioBuf.constData();
            const char *end = cur + m_ioBuf.size();
            while (cur < end) {
                const char *nl = static_cast<const char *>(std::memchr(cur, '\n', static_cast<size_t>(end - cur)));
                const char *lineEnd = nl ? nl : end;
                const char *p = skipSpaces(cur, lineEnd);
                const char *tokens[10];
                const char *tokenEnds[10];
                int tokCount = 0;
                while (p < lineEnd && tokCount < 10) {
                    const char *tEnd = findTokenEnd(p, lineEnd);
                    tokens[tokCount] = p;
                    tokenEnds[tokCount] = tEnd;
                    ++tokCount;
                    p = skipSpaces(tEnd, lineEnd);
                }
                if (tokCount >= 10) {
                    const QString dev = QString::fromLatin1(tokens[2], static_cast<int>(tokenEnds[2] - tokens[2]));
                    if (isWholeDiskDevice(dev)) {
                        readSectors += parseU64Range(tokens[5], tokenEnds[5]);
                        writeSectors += parseU64Range(tokens[9], tokenEnds[9]);
                    }
                }
                cur = nl ? (nl + 1) : end;
            }
            if (m_hasPrevDisk && readSectors >= m_prevDiskReadSectors && writeSectors >= m_prevDiskWriteSectors) {
                stats.diskReadKBps = ((readSectors - m_prevDiskReadSectors) * 0.5) / dtSec;
                stats.diskWriteKBps = ((writeSectors - m_prevDiskWriteSectors) * 0.5) / dtSec;
            }
            m_prevDiskReadSectors = readSectors;
            m_prevDiskWriteSectors = writeSectors;
            m_hasPrevDisk = true;
        }
    }

    // Network
    if (readFileIntoBuffer("/proc/net/dev", m_ioBuf, 16384)) {
        uint64_t rxBytes = 0, txBytes = 0;
        const char *bestStart = nullptr;
        int bestLen = 0;
        uint64_t bestTraffic = 0;

        const char *cur = m_ioBuf.constData();
        const char *end = cur + m_ioBuf.size();
        int lineIdx = 0;
        while (cur < end) {
            const char *nl = static_cast<const char *>(std::memchr(cur, '\n', static_cast<size_t>(end - cur)));
            const char *lineEnd = nl ? nl : end;
            if (lineIdx >= 2) {
                const char *colon = static_cast<const char *>(std::memchr(cur, ':', static_cast<size_t>(lineEnd - cur)));
                if (colon) {
                    const char *ifStart = skipSpaces(cur, colon);
                    const char *ifEnd = colon;
                    while (ifEnd > ifStart && (ifEnd[-1] == ' ' || ifEnd[-1] == '\t')) --ifEnd;
                    const int ifLen = static_cast<int>(ifEnd - ifStart);
                    if (!(ifLen == 2 && ifStart[0] == 'l' && ifStart[1] == 'o')) {
                        const char *p = skipSpaces(colon + 1, lineEnd);
                        uint64_t rx = 0, tx = 0;
                        int valIdx = 0;
                        while (p < lineEnd && valIdx <= 8) {
                            const char *tEnd = findTokenEnd(p, lineEnd);
                            if (valIdx == 0) rx = parseU64Range(p, tEnd);
                            else if (valIdx == 8) tx = parseU64Range(p, tEnd);
                            ++valIdx;
                            p = skipSpaces(tEnd, lineEnd);
                        }
                        if (valIdx >= 9) {
                            rxBytes += rx;
                            txBytes += tx;
                            if (rx + tx >= bestTraffic) {
                                bestTraffic = rx + tx;
                                bestStart = ifStart;
                                bestLen = ifLen;
                            }
                        }
                    }
                }
            }
            ++lineIdx;
            cur = nl ? (nl + 1) : end;
        }

        if (!bestStart || bestLen == 0) {
            stats.netInterface = QStringLiteral("Disconnected");
        } else {
            if (m_lastNetIface.size() == bestLen && m_lastNetIface == QLatin1String(bestStart, bestLen)) {
                stats.netInterface = m_lastNetIface;
            } else {
                m_lastNetIface = QString::fromLatin1(bestStart, bestLen);
                stats.netInterface = m_lastNetIface;
            }
        }
        if (m_hasPrevNet && rxBytes >= m_prevNetRxBytes && txBytes >= m_prevNetTxBytes) {
            stats.netRecvKBps = ((rxBytes - m_prevNetRxBytes) / 1024.0) / dtSec;
            stats.netSendKBps = ((txBytes - m_prevNetTxBytes) / 1024.0) / dtSec;
        }
        m_prevNetRxBytes = rxBytes;
        m_prevNetTxBytes = txBytes;
        m_hasPrevNet = true;
    }

    // Uptime
    {
        char upBuf[128];
        const int fd = ::open("/proc/uptime", O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            const ssize_t n = readFdFully(fd, upBuf, sizeof(upBuf) - 1);
            ::close(fd);
            if (n > 0) {
                upBuf[n] = '\0';
                stats.uptimeSeconds = static_cast<uint64_t>(std::strtod(upBuf, nullptr));
            }
        }
    }

    return stats;
}

QVector<ProcessInfo> SystemMonitor::sampleProcesses(double totalMemMB) {
    QVector<ProcessInfo> list;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const double dtSec = std::max(0.1, (nowMs - m_lastProcSampleMs) / 1000.0);
    m_lastProcSampleMs = nowMs;

    DIR *dir = ::opendir("/proc");
    if (!dir) return list;
    const int procFd = ::dirfd(dir);

    static const QString kStateRunning = QStringLiteral("Running");
    static const QString kStateSleeping = QStringLiteral("Sleeping");
    static const QString kStateDiskSleep = QStringLiteral("Disk sleep");
    static const QString kStateZombie = QStringLiteral("Zombie");
    static const QString kStateStopped = QStringLiteral("Stopped");
    static const QString kDashUser = QStringLiteral("-");

    QHash<int, uint64_t> nextTicks;
    QHash<int, CachedProcMeta> nextMeta;
    nextTicks.reserve(std::max(128, m_prevProcTicks.size() + 32));
    nextMeta.reserve(std::max(128, m_procMetaCache.size() + 32));
    list.reserve(std::max(128, m_procMetaCache.size() + 32));

    char statBuf[1024];
    char statusBuf[2048];
    char cmdBuf[4096];
    char relPath[48];

    struct dirent *ent = nullptr;
    while ((ent = ::readdir(dir)) != nullptr) {
        const int pid = parsePositivePid(ent->d_name);
        if (pid <= 0) continue;

        std::snprintf(relPath, sizeof(relPath), "%d/stat", pid);
        const int statFd = ::openat(procFd, relPath, O_RDONLY | O_CLOEXEC);
        if (statFd < 0) continue;

        struct stat st {};
        const bool hasStat = (::fstat(statFd, &st) == 0);
        const ssize_t statLen = readFdFully(statFd, statBuf, sizeof(statBuf) - 1);
        ::close(statFd);
        if (statLen <= 0) continue;
        statBuf[statLen] = '\0';

        const char *lParen = static_cast<const char *>(std::memchr(statBuf, '(', static_cast<size_t>(statLen)));
        if (!lParen) continue;
        const char *rParen = nullptr;
        for (const char *scan = statBuf + statLen - 1; scan > lParen; --scan) {
            if (*scan == ')') {
                rParen = scan;
                break;
            }
        }
        if (!rParen || rParen + 2 >= statBuf + statLen) continue;

        const char *commStart = lParen + 1;
        const int commLen = static_cast<int>(rParen - commStart);

        const char *cur = skipSpaces(rParen + 1, statBuf + statLen);
        const char *end = statBuf + statLen;

        char stateChar = '\0';
        const char *stateStart = nullptr;
        int stateLen = 0;
        uint64_t utime = 0;
        uint64_t stime = 0;
        int threads = 1;
        uint64_t startTimeTicks = 0;
        uint64_t rssPages = 0;

        int idx = 0;
        while (cur < end && idx <= 21) {
            const char *tokEnd = findTokenEnd(cur, end);
            switch (idx) {
            case 0:
                stateStart = cur;
                stateLen = static_cast<int>(tokEnd - cur);
                if (stateLen == 1) stateChar = *cur;
                break;
            case 11:
                utime = parseU64Range(cur, tokEnd);
                break;
            case 12:
                stime = parseU64Range(cur, tokEnd);
                break;
            case 17:
                threads = std::max(1, static_cast<int>(parseU64Range(cur, tokEnd)));
                break;
            case 19:
                startTimeTicks = parseU64Range(cur, tokEnd);
                break;
            case 21:
                rssPages = parseU64Range(cur, tokEnd);
                break;
            default:
                break;
            }
            ++idx;
            cur = skipSpaces(tokEnd, end);
        }
        if (idx < 22) continue;

        ProcessInfo p;
        p.pid = pid;
        p.threads = threads;
        switch (stateChar) {
        case 'R': p.state = kStateRunning; break;
        case 'S': p.state = kStateSleeping; break;
        case 'D': p.state = kStateDiskSleep; break;
        case 'Z': p.state = kStateZombie; break;
        case 'T': p.state = kStateStopped; break;
        default: p.state = QString::fromUtf8(stateStart, stateLen); break;
        }

        const uint64_t procTotalTicks = utime + stime;
        p.memoryMB = (rssPages * static_cast<double>(m_pageSizeKB)) / 1024.0;
        if (totalMemMB > 0) p.memoryPercent = (p.memoryMB / totalMemMB) * 100.0;

        auto prevIt = m_prevProcTicks.constFind(pid);
        if (prevIt != m_prevProcTicks.constEnd() && procTotalTicks >= *prevIt) {
            const uint64_t deltaTicks = procTotalTicks - *prevIt;
            const double cpuSec = static_cast<double>(deltaTicks) / static_cast<double>(m_clockTicksPerSec);
            p.cpuPercent = std::clamp((cpuSec / dtSec) * 100.0 / std::max(1, m_cpuCores), 0.0, 100.0);
        }
        nextTicks.insert(pid, procTotalTicks);

        // Reuse cached immutable metadata (comm, user, cmdline) when (pid, startTime, comm, st_uid) match.
        const QByteArray commRef = QByteArray::fromRawData(commStart, commLen);
        auto metaIt = m_procMetaCache.constFind(pid);
        const bool metaHit = (metaIt != m_procMetaCache.constEnd()) &&
                             (metaIt->startTimeTicks == startTimeTicks) &&
                             (metaIt->comm == commRef) &&
                             (!hasStat || !metaIt->hasStatUid || metaIt->statUid == st.st_uid);

        if (metaHit) {
            p.name = QString::fromUtf8(metaIt->comm);
            p.user = metaIt->user;
            p.cmdline = metaIt->cmdline;
            nextMeta.insert(pid, *metaIt);
        } else {
            p.name = QString::fromUtf8(commStart, commLen);

            // Real UID from /proc/<pid>/status
            std::snprintf(relPath, sizeof(relPath), "%d/status", pid);
            const int statusFd = ::openat(procFd, relPath, O_RDONLY | O_CLOEXEC);
            if (statusFd >= 0) {
                const ssize_t sLen = readFdFully(statusFd, statusBuf, sizeof(statusBuf) - 1);
                ::close(statusFd);
                if (sLen > 0) {
                    statusBuf[sLen] = '\0';
                    const char *sCur = statusBuf;
                    const char *sEnd = statusBuf + sLen;
                    while (sCur < sEnd) {
                        const char *nl = static_cast<const char *>(std::memchr(sCur, '\n', static_cast<size_t>(sEnd - sCur)));
                        const char *lineEnd = nl ? nl : sEnd;
                        if (lineEnd - sCur >= 4 && std::memcmp(sCur, "Uid:", 4) == 0) {
                            const char *uStart = skipSpaces(sCur + 4, lineEnd);
                            const char *uEnd = findTokenEnd(uStart, lineEnd);
                            if (uEnd > uStart) {
                                p.user = lookupUser(static_cast<uint32_t>(parseU64Range(uStart, uEnd)));
                            }
                            break;
                        }
                        sCur = nl ? (nl + 1) : sEnd;
                    }
                }
            }
            if (p.user.isEmpty()) p.user = kDashUser;

            // Command line from /proc/<pid>/cmdline (bounded to 4 KB)
            std::snprintf(relPath, sizeof(relPath), "%d/cmdline", pid);
            const int cmdFd = ::openat(procFd, relPath, O_RDONLY | O_CLOEXEC);
            if (cmdFd >= 0) {
                const ssize_t cLen = readFdFully(cmdFd, cmdBuf, sizeof(cmdBuf) - 1);
                ::close(cmdFd);
                if (cLen > 0) {
                    for (ssize_t k = 0; k < cLen; ++k) {
                        if (cmdBuf[k] == '\0') cmdBuf[k] = ' ';
                    }
                    ssize_t trimmedLen = cLen;
                    while (trimmedLen > 0 && std::isspace(static_cast<unsigned char>(cmdBuf[trimmedLen - 1]))) {
                        --trimmedLen;
                    }
                    ssize_t startOff = 0;
                    while (startOff < trimmedLen && std::isspace(static_cast<unsigned char>(cmdBuf[startOff]))) {
                        ++startOff;
                    }
                    if (trimmedLen > startOff) {
                        p.cmdline = QString::fromUtf8(cmdBuf + startOff, static_cast<int>(trimmedLen - startOff));
                    }
                }
            }
            if (p.cmdline.isEmpty()) p.cmdline = QStringLiteral("[%1]").arg(p.name);

            CachedProcMeta meta;
            meta.startTimeTicks = startTimeTicks;
            meta.hasStatUid = hasStat;
            meta.statUid = hasStat ? st.st_uid : 0;
            meta.comm = QByteArray(commStart, commLen);
            meta.user = p.user;
            meta.cmdline = p.cmdline;
            nextMeta.insert(pid, std::move(meta));
        }

        list.push_back(std::move(p));
    }

    ::closedir(dir);

    std::sort(list.begin(), list.end(), [](const ProcessInfo &a, const ProcessInfo &b) {
        return a.pid < b.pid;
    });

    m_prevProcTicks = std::move(nextTicks);
    m_procMetaCache = std::move(nextMeta);
    return list;
}

QVector<UserAggregate> SystemMonitor::aggregateUsers(const QVector<ProcessInfo> &procs) {
    QHash<QString, UserAggregate> map;
    for (const auto &p : procs) {
        auto it = map.find(p.user);
        if (it == map.end()) {
            UserAggregate agg;
            agg.user = p.user;
            agg.processCount = 1;
            agg.cpuPercent = p.cpuPercent;
            agg.memoryMB = p.memoryMB;
            map.insert(p.user, agg);
        } else {
            ++it->processCount;
            it->cpuPercent += p.cpuPercent;
            it->memoryMB += p.memoryMB;
        }
    }
    QVector<UserAggregate> users;
    users.reserve(map.size());
    for (auto it = map.begin(); it != map.end(); ++it) {
        users.push_back(it.value());
    }
    std::sort(users.begin(), users.end(), [](const UserAggregate &a, const UserAggregate &b) {
        return a.user < b.user;
    });
    return users;
}

bool SystemMonitor::terminateProcess(int pid, bool forceKill) {
    if (pid <= 1) return false;
    return ::kill(pid, forceKill ? SIGKILL : SIGTERM) == 0;
}

QString SystemMonitor::formatUptime(uint64_t seconds) {
    const uint64_t days = seconds / 86400;
    const uint64_t hours = (seconds % 86400) / 3600;
    const uint64_t mins = (seconds % 3600) / 60;
    const uint64_t secs = seconds % 60;
    return QString("%1:%2:%3:%4")
        .arg(days)
        .arg(hours, 2, 10, QChar('0'))
        .arg(mins, 2, 10, QChar('0'))
        .arg(secs, 2, 10, QChar('0'));
}

bool SystemMonitor::isWholeDiskDevice(const QString &dev) {
    if (dev.startsWith("xvd")) return allAsciiLower(dev, 3);
    if (dev.startsWith("sd") || dev.startsWith("vd") || dev.startsWith("hd")) {
        return allAsciiLower(dev, 2);
    }
    if (dev.startsWith("nvme")) {
        const int nIdx = dev.indexOf('n', 4);
        if (nIdx <= 4) return false;
        return allAsciiDigits(dev, 4, nIdx) && allAsciiDigits(dev, nIdx + 1);
    }
    if (dev.startsWith("mmcblk")) {
        return allAsciiDigits(dev, 6);
    }
    return false;
}

QStringList SystemMonitor::splitCommandLine(const QString &command) {
    QStringList args;
    QString current;
    bool inToken = false;
    bool inSingle = false;
    bool inDouble = false;

    for (int i = 0; i < command.size(); ++i) {
        const QChar c = command[i];
        if (inSingle) {
            if (c == '\'') {
                inSingle = false;
            } else {
                current.append(c);
            }
            continue;
        }
        if (inDouble) {
            if (c == '"') {
                inDouble = false;
            } else if (c == '\\' && i + 1 < command.size()) {
                const QChar next = command[i + 1];
                if (next == '"' || next == '\\' || next == '$') {
                    current.append(next);
                    ++i;
                } else {
                    current.append(c);
                }
            } else {
                current.append(c);
            }
            continue;
        }

        if (c.isSpace()) {
            if (inToken) {
                args.append(current);
                current.clear();
                inToken = false;
            }
        } else if (c == '\'') {
            inSingle = true;
            inToken = true;
        } else if (c == '"') {
            inDouble = true;
            inToken = true;
        } else if (c == '\\' && i + 1 < command.size()) {
            current.append(command[++i]);
            inToken = true;
        } else {
            current.append(c);
            inToken = true;
        }
    }

    if (inToken) args.append(current);
    return args;
}
