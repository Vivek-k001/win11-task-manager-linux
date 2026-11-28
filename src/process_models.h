#pragma once

#include "system_monitor.h"

#include <QAbstractTableModel>
#include <QSortFilterProxyModel>
#include <QVector>

class ProcessTableModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum class Mode {
        Processes,
        Details
    };

    explicit ProcessTableModel(Mode mode, QObject *parent = nullptr);

    Mode mode() const { return m_mode; }
    void setDarkMode(bool dark);
    void updateProcesses(const QVector<ProcessInfo> &sortedByPid);

    const ProcessInfo &processAt(int row) const { return m_rows[row]; }
    int sourceRowCount() const { return m_rows.size(); }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    Mode m_mode;
    bool m_darkMode = true;
    QVector<ProcessInfo> m_rows;
};

class ProcessProxyModel : public QSortFilterProxyModel {
    Q_OBJECT
public:
    explicit ProcessProxyModel(ProcessTableModel *source, QObject *parent = nullptr);

    void setSearchText(const QString &text);
    const QString &searchText() const { return m_searchText; }
    int pidAtProxyRow(int proxyRow) const;

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    ProcessTableModel *m_source = nullptr;
    QString m_searchText;
    bool m_searchNumeric = false;
    QByteArray m_searchAscii;
};

class UsersTableModel : public QAbstractTableModel {
    Q_OBJECT
public:
    explicit UsersTableModel(QObject *parent = nullptr);

    void updateUsers(const QVector<UserAggregate> &sortedUsers);
    const UserAggregate &userAt(int row) const { return m_rows[row]; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    QVector<UserAggregate> m_rows;
};

class UsersProxyModel : public QSortFilterProxyModel {
    Q_OBJECT
public:
    explicit UsersProxyModel(UsersTableModel *source, QObject *parent = nullptr);

protected:
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    UsersTableModel *m_source = nullptr;
};
