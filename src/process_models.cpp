#include "process_models.h"

#include <QColor>
#include <QtGlobal>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

constexpr int kMaxDisplayCmdlineLen = 280;

QColor heatColor(double ratio, bool dark) {
    if (ratio < 0.05) return QColor();
    const double clamped = std::clamp(ratio, 0.0, 1.0);
    if (dark) {
        return QColor(255, 160, 40, static_cast<int>(30 + clamped * 110));
    }
    return QColor(255, 190, 90, static_cast<int>(45 + clamped * 125));
}

bool rowDisplayChanged(const ProcessInfo &a, const ProcessInfo &b, ProcessTableModel::Mode mode) {
    if (a.name != b.name ||
        a.state != b.state ||
        a.user != b.user ||
        qRound(a.memoryMB * 10.0) != qRound(b.memoryMB * 10.0)) {
        return true;
    }
    if (mode == ProcessTableModel::Mode::Processes) {
        return qRound(a.cpuPercent * 10.0) != qRound(b.cpuPercent * 10.0) ||
               qRound(a.memoryPercent * 10.0) != qRound(b.memoryPercent * 10.0);
    }
    return a.threads != b.threads || a.cmdline != b.cmdline;
}

bool pidContainsAscii(int pid, const char *needle) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d", pid);
    return std::strstr(buf, needle) != nullptr;
}

} // namespace

ProcessTableModel::ProcessTableModel(Mode mode, QObject *parent)
    : QAbstractTableModel(parent), m_mode(mode) {}

void ProcessTableModel::setDarkMode(bool dark) {
    if (m_darkMode == dark) return;
    m_darkMode = dark;
    if (m_mode == Mode::Processes && !m_rows.isEmpty()) {
        emit dataChanged(index(0, 3), index(m_rows.size() - 1, 4), {Qt::BackgroundRole});
    }
}

void ProcessTableModel::updateProcesses(const QVector<ProcessInfo> &sortedByPid) {
    if (m_rows.isEmpty()) {
        if (sortedByPid.isEmpty()) return;
        beginInsertRows(QModelIndex(), 0, sortedByPid.size() - 1);
        m_rows = sortedByPid;
        endInsertRows();
        return;
    }
    if (sortedByPid.isEmpty()) {
        beginRemoveRows(QModelIndex(), 0, m_rows.size() - 1);
        m_rows.clear();
        endRemoveRows();
        return;
    }

    // Phase 1: Collect exited PID ranges and remove them in reverse order so persistent indices stay valid.
    QVector<QPair<int, int>> remRanges;
    {
        int i = 0;
        int j = 0;
        int remStart = -1;
        while (i < m_rows.size()) {
            while (j < sortedByPid.size() && sortedByPid[j].pid < m_rows[i].pid) {
                ++j;
            }
            if (j >= sortedByPid.size() || m_rows[i].pid < sortedByPid[j].pid) {
                if (remStart == -1) remStart = i;
            } else {
                if (remStart != -1) {
                    remRanges.push_back({remStart, i - 1});
                    remStart = -1;
                }
                ++j;
            }
            ++i;
        }
        if (remStart != -1) {
            remRanges.push_back({remStart, m_rows.size() - 1});
        }
    }

    for (int k = remRanges.size() - 1; k >= 0; --k) {
        const int rStart = remRanges[k].first;
        const int rEnd = remRanges[k].second;
        beginRemoveRows(QModelIndex(), rStart, rEnd);
        m_rows.remove(rStart, rEnd - rStart + 1);
        endRemoveRows();
    }

    // Phase 2: Update surviving rows in-place and collect contiguous new-PID insertion groups.
    struct InsertGroup {
        int beforeOldRow;
        int newStart;
        int count;
    };
    QVector<InsertGroup> inserts;
    QVector<QPair<int, int>> changedRanges;

    {
        int i = 0;
        int j = 0;
        int changeStart = -1;
        while (i < m_rows.size() || j < sortedByPid.size()) {
            if (i < m_rows.size() && j < sortedByPid.size() && m_rows[i].pid == sortedByPid[j].pid) {
                if (rowDisplayChanged(m_rows[i], sortedByPid[j], m_mode)) {
                    m_rows[i] = sortedByPid[j];
                    if (changeStart == -1) changeStart = i;
                } else {
                    if (changeStart != -1) {
                        changedRanges.push_back({changeStart, i - 1});
                        changeStart = -1;
                    }
                }
                ++i;
                ++j;
            } else {
                if (changeStart != -1) {
                    changedRanges.push_back({changeStart, i - 1});
                    changeStart = -1;
                }
                const int jStart = j;
                while (j < sortedByPid.size() && (i == m_rows.size() || sortedByPid[j].pid < m_rows[i].pid)) {
                    ++j;
                }
                if (j > jStart) {
                    inserts.push_back({i, jStart, j - jStart});
                }
            }
        }
        if (changeStart != -1) {
            changedRanges.push_back({changeStart, m_rows.size() - 1});
        }
    }

    const int lastCol = columnCount() - 1;
    if (changedRanges.size() > 8) {
        emit dataChanged(index(changedRanges.first().first, 0),
                         index(changedRanges.last().second, lastCol));
    } else {
        for (const auto &range : changedRanges) {
            emit dataChanged(index(range.first, 0), index(range.second, lastCol));
        }
    }

    // Phase 3: Apply insertions in reverse order so earlier indices stay invariant.
    for (int k = inserts.size() - 1; k >= 0; --k) {
        const InsertGroup &g = inserts[k];
        beginInsertRows(QModelIndex(), g.beforeOldRow, g.beforeOldRow + g.count - 1);
        const int oldSize = m_rows.size();
        m_rows.resize(oldSize + g.count);
        if (g.beforeOldRow < oldSize) {
            std::move_backward(m_rows.begin() + g.beforeOldRow,
                               m_rows.begin() + oldSize,
                               m_rows.end());
        }
        for (int offset = 0; offset < g.count; ++offset) {
            m_rows[g.beforeOldRow + offset] = sortedByPid[g.newStart + offset];
        }
        endInsertRows();
    }
}

int ProcessTableModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

int ProcessTableModel::columnCount(const QModelIndex &parent) const {
    if (parent.isValid()) return 0;
    return (m_mode == Mode::Processes) ? 6 : 7;
}

QVariant ProcessTableModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size()) return QVariant();
    const ProcessInfo &p = m_rows[index.row()];
    const int col = index.column();

    if (m_mode == Mode::Processes) {
        if (role == Qt::DisplayRole) {
            switch (col) {
            case 0: return p.name;
            case 1: return QString::number(p.pid);
            case 2: return p.state;
            case 3: return QString("%1%").arg(p.cpuPercent, 0, 'f', 1);
            case 4: return QString("%1 MB").arg(p.memoryMB, 0, 'f', 1);
            case 5: return p.user;
            default: return QVariant();
            }
        }
        if (role == Qt::TextAlignmentRole) {
            if (col == 1 || col == 3 || col == 4) {
                return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
            }
            return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
        }
        if (role == Qt::BackgroundRole) {
            if (col == 3) {
                const QColor c = heatColor(p.cpuPercent / 40.0, m_darkMode);
                return c.isValid() ? QVariant(c) : QVariant();
            }
            if (col == 4) {
                const QColor c = heatColor(p.memoryPercent / 25.0, m_darkMode);
                return c.isValid() ? QVariant(c) : QVariant();
            }
        }
        return QVariant();
    }

    // Mode::Details
    if (role == Qt::DisplayRole) {
        switch (col) {
        case 0: return p.name;
        case 1: return QString::number(p.pid);
        case 2: return p.state;
        case 3: return p.user;
        case 4: return QString::number(p.threads);
        case 5: return QString("%1 MB").arg(p.memoryMB, 0, 'f', 1);
        case 6:
            if (p.cmdline.size() > kMaxDisplayCmdlineLen) {
                return p.cmdline.left(kMaxDisplayCmdlineLen) + QStringLiteral("...");
            }
            return p.cmdline;
        default: return QVariant();
        }
    }
    if (role == Qt::ToolTipRole && col == 6) {
        return p.cmdline;
    }
    if (role == Qt::TextAlignmentRole) {
        if (col == 1 || col == 4 || col == 5) {
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        }
        return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
    }
    return QVariant();
}

QVariant ProcessTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return QVariant();
    if (m_mode == Mode::Processes) {
        static const char *headers[] = {"Name", "PID", "Status", "CPU", "Memory", "User"};
        if (section >= 0 && section < 6) return QLatin1String(headers[section]);
        return QVariant();
    }
    static const char *headers[] = {"Name", "PID", "Status", "User", "Threads", "Memory", "Command"};
    if (section >= 0 && section < 7) return QLatin1String(headers[section]);
    return QVariant();
}

ProcessProxyModel::ProcessProxyModel(ProcessTableModel *source, QObject *parent)
    : QSortFilterProxyModel(parent), m_source(source) {
    setSourceModel(source);
    setDynamicSortFilter(true);
}

void ProcessProxyModel::setSearchText(const QString &text) {
    const QString trimmed = text.trimmed();
    if (trimmed == m_searchText) return;
    m_searchText = trimmed;
    m_searchNumeric = !m_searchText.isEmpty();
    for (const QChar c : m_searchText) {
        if (c < '0' || c > '9') {
            m_searchNumeric = false;
            break;
        }
    }
    m_searchAscii = m_searchNumeric ? m_searchText.toLatin1() : QByteArray();
    invalidateFilter();
}

int ProcessProxyModel::pidAtProxyRow(int proxyRow) const {
    if (!m_source || proxyRow < 0 || proxyRow >= rowCount()) return -1;
    const QModelIndex srcIdx = mapToSource(index(proxyRow, 0));
    if (!srcIdx.isValid() || srcIdx.row() >= m_source->sourceRowCount()) return -1;
    return m_source->processAt(srcIdx.row()).pid;
}

bool ProcessProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex &) const {
    if (m_searchText.isEmpty() || !m_source) return true;
    const ProcessInfo &p = m_source->processAt(sourceRow);
    if (p.name.contains(m_searchText, Qt::CaseInsensitive)) return true;
    if (m_source->mode() == ProcessTableModel::Mode::Processes) {
        if (p.user.contains(m_searchText, Qt::CaseInsensitive)) return true;
    } else {
        if (p.cmdline.contains(m_searchText, Qt::CaseInsensitive)) return true;
    }
    if (m_searchNumeric && pidContainsAscii(p.pid, m_searchAscii.constData())) return true;
    return false;
}

bool ProcessProxyModel::lessThan(const QModelIndex &left, const QModelIndex &right) const {
    const ProcessInfo &a = m_source->processAt(left.row());
    const ProcessInfo &b = m_source->processAt(right.row());
    const int col = left.column();

    if (m_source->mode() == ProcessTableModel::Mode::Processes) {
        switch (col) {
        case 0: {
            const int cmp = QString::compare(a.name, b.name, Qt::CaseInsensitive);
            return cmp != 0 ? (cmp < 0) : (a.pid < b.pid);
        }
        case 1: return a.pid < b.pid;
        case 2: {
            const int cmp = QString::compare(a.state, b.state, Qt::CaseInsensitive);
            return cmp != 0 ? (cmp < 0) : (a.pid < b.pid);
        }
        case 3: return (a.cpuPercent != b.cpuPercent) ? (a.cpuPercent < b.cpuPercent) : (a.pid < b.pid);
        case 4: return (a.memoryMB != b.memoryMB) ? (a.memoryMB < b.memoryMB) : (a.pid < b.pid);
        case 5: {
            const int cmp = QString::compare(a.user, b.user, Qt::CaseInsensitive);
            return cmp != 0 ? (cmp < 0) : (a.pid < b.pid);
        }
        default: return a.pid < b.pid;
        }
    }

    switch (col) {
    case 0: {
        const int cmp = QString::compare(a.name, b.name, Qt::CaseInsensitive);
        return cmp != 0 ? (cmp < 0) : (a.pid < b.pid);
    }
    case 1: return a.pid < b.pid;
    case 2: {
        const int cmp = QString::compare(a.state, b.state, Qt::CaseInsensitive);
        return cmp != 0 ? (cmp < 0) : (a.pid < b.pid);
    }
    case 3: {
        const int cmp = QString::compare(a.user, b.user, Qt::CaseInsensitive);
        return cmp != 0 ? (cmp < 0) : (a.pid < b.pid);
    }
    case 4: return (a.threads != b.threads) ? (a.threads < b.threads) : (a.pid < b.pid);
    case 5: return (a.memoryMB != b.memoryMB) ? (a.memoryMB < b.memoryMB) : (a.pid < b.pid);
    case 6: {
        const int cmp = QString::compare(a.cmdline, b.cmdline, Qt::CaseInsensitive);
        return cmp != 0 ? (cmp < 0) : (a.pid < b.pid);
    }
    default: return a.pid < b.pid;
    }
}

UsersTableModel::UsersTableModel(QObject *parent) : QAbstractTableModel(parent) {}

void UsersTableModel::updateUsers(const QVector<UserAggregate> &sortedUsers) {
    bool sameUsers = (m_rows.size() == sortedUsers.size());
    if (sameUsers) {
        for (int i = 0; i < m_rows.size(); ++i) {
            if (m_rows[i].user != sortedUsers[i].user) {
                sameUsers = false;
                break;
            }
        }
    }

    if (!sameUsers) {
        beginResetModel();
        m_rows = sortedUsers;
        endResetModel();
        return;
    }

    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].processCount != sortedUsers[i].processCount ||
            qRound(m_rows[i].cpuPercent * 10.0) != qRound(sortedUsers[i].cpuPercent * 10.0) ||
            qRound(m_rows[i].memoryMB * 10.0) != qRound(sortedUsers[i].memoryMB * 10.0)) {
            m_rows[i] = sortedUsers[i];
            emit dataChanged(index(i, 1), index(i, 3));
        }
    }
}

int UsersTableModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

int UsersTableModel::columnCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : 4;
}

QVariant UsersTableModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size()) return QVariant();
    const UserAggregate &u = m_rows[index.row()];
    const int col = index.column();

    if (role == Qt::DisplayRole) {
        switch (col) {
        case 0: return u.user;
        case 1: return QString::number(u.processCount);
        case 2: return QString("%1%").arg(u.cpuPercent, 0, 'f', 1);
        case 3: return QString("%1 MB").arg(u.memoryMB, 0, 'f', 1);
        default: return QVariant();
        }
    }
    if (role == Qt::TextAlignmentRole) {
        if (col >= 1) return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
    }
    return QVariant();
}

QVariant UsersTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return QVariant();
    static const char *headers[] = {"User", "Processes", "CPU", "Memory"};
    if (section >= 0 && section < 4) return QLatin1String(headers[section]);
    return QVariant();
}

UsersProxyModel::UsersProxyModel(UsersTableModel *source, QObject *parent)
    : QSortFilterProxyModel(parent), m_source(source) {
    setSourceModel(source);
    setDynamicSortFilter(true);
}

bool UsersProxyModel::lessThan(const QModelIndex &left, const QModelIndex &right) const {
    const UserAggregate &a = m_source->userAt(left.row());
    const UserAggregate &b = m_source->userAt(right.row());
    switch (left.column()) {
    case 0: return QString::compare(a.user, b.user, Qt::CaseInsensitive) < 0;
    case 1: return (a.processCount != b.processCount) ? (a.processCount < b.processCount) : (a.user < b.user);
    case 2: return (a.cpuPercent != b.cpuPercent) ? (a.cpuPercent < b.cpuPercent) : (a.user < b.user);
    case 3: return (a.memoryMB != b.memoryMB) ? (a.memoryMB < b.memoryMB) : (a.user < b.user);
    default: return a.user < b.user;
    }
}
