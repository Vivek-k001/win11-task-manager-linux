#pragma once

#include "device_info.h"
#include "device_info_page.h"
#include "monitor_worker.h"
#include "perf_chart.h"
#include "process_models.h"
#include "system_monitor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableView>
#include <QThread>

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void setActiveTab(int index);
    void setDarkModeEnabled(bool dark);
    int activeTab() const;
    int processRowCount() const;
    int usersRowCount() const;
    int detailsRowCount() const;
    DeviceInfoPage *deviceInfoPage() const { return m_devicePage; }

    void applySnapshot(MonitorSnapshot snapshot);

public slots:
    void refreshData();
    void onSnapshotAvailable();
    void onDeviceInfoReady(const DeviceHardwareInfo &hw);
    void onNavChanged(int index);
    void onPerfDeviceChanged(int index);
    void onSearchChanged(const QString &text);
    void onEndTask();
    void onForceKill();
    void onRunNewTask();
    void onTogglePause();
    void onProcessContextMenu(const QPoint &pos);
    void applyTheme(bool dark);

private:
    void setupUi();
    void startMonitorWorker();
    void stopMonitorWorker();
    QWidget *buildProcessesPage();
    QWidget *buildPerformancePage();
    QWidget *buildUsersPage();
    QWidget *buildDetailsPage();
    QWidget *buildSettingsPage();
    QWidget *createPerfCard(const QString &title, const QColor &accent, SparklineWidget **outSpark, QLabel **outSub);

    void syncActiveTab(bool forcePerfCards = false);
    void syncProcessesTab();
    void syncUsersTab();
    void syncDetailsTab();
    void updatePerformanceCards(const SystemStats &stats);
    void updatePerformanceView(const SystemStats &stats);
    int selectedPidFromActiveTable() const;

    QThread *m_workerThread = nullptr;
    MonitorWorker *m_worker = nullptr;
    bool m_paused = false;
    bool m_darkMode = true;
    int m_activePerfDevice = 0; // 0=CPU, 1=Mem, 2=Disk, 3=Net
    QString m_searchText;
    bool m_hasSnapshot = false;
    SystemStats m_lastStats;
    QVector<ProcessInfo> m_lastProcs;
    QVector<UserAggregate> m_lastUsers;
    bool m_procDirty = false;
    bool m_usersDirty = false;
    bool m_detailsDirty = false;
    bool m_perfDirty = false;

    // Navigation & Header
    QListWidget *m_navList = nullptr;
    QLabel *m_pageTitle = nullptr;
    QLineEdit *m_searchBox = nullptr;
    QPushButton *m_runTaskBtn = nullptr;
    QPushButton *m_endTaskBtn = nullptr;
    QPushButton *m_pauseBtn = nullptr;
    QStackedWidget *m_stack = nullptr;

    // Fast Table Views & Models
    QTableView *m_procView = nullptr;
    ProcessTableModel *m_procModel = nullptr;
    ProcessProxyModel *m_procProxy = nullptr;

    QTableView *m_usersView = nullptr;
    UsersTableModel *m_usersModel = nullptr;
    UsersProxyModel *m_usersProxy = nullptr;

    QTableView *m_detailsView = nullptr;
    ProcessTableModel *m_detailsModel = nullptr;
    ProcessProxyModel *m_detailsProxy = nullptr;

    // Performance tab
    QListWidget *m_perfList = nullptr;
    DeviceInfoPage *m_devicePage = nullptr;
    SparklineWidget *m_cpuSpark = nullptr;
    SparklineWidget *m_memSpark = nullptr;
    SparklineWidget *m_diskSpark = nullptr;
    SparklineWidget *m_netSpark = nullptr;
    QLabel *m_cpuCardSub = nullptr;
    QLabel *m_memCardSub = nullptr;
    QLabel *m_diskCardSub = nullptr;
    QLabel *m_netCardSub = nullptr;

    QLabel *m_perfHeaderTitle = nullptr;
    QLabel *m_perfHeaderSub = nullptr;
    PerfChartWidget *m_mainChart = nullptr;
    QVector<QLabel *> m_statNames;
    QVector<QLabel *> m_statValues;

    QVector<double> m_cpuHist;
    QVector<double> m_memHist;
    QVector<double> m_diskHist;
    QVector<double> m_netHist;

    // Settings
    QComboBox *m_themeCombo = nullptr;
    QComboBox *m_intervalCombo = nullptr;
    QCheckBox *m_onTopCheck = nullptr;
};
