#include "main_window.h"

#include <QApplication>
#include <QClipboard>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QMenu>
#include <QMessageBox>
#include <QMetaObject>
#include <QProcess>
#include <QShortcut>
#include <QVBoxLayout>
#include <algorithm>

namespace {

void configureDataTableView(QTableView *view) {
    view->setObjectName(QStringLiteral("DataTable"));
    view->verticalHeader()->setVisible(false);
    view->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    view->verticalHeader()->setDefaultSectionSize(30);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setSelectionMode(QAbstractItemView::SingleSelection);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setAlternatingRowColors(false);
    view->setShowGrid(false);
    view->setWordWrap(false);
    view->setTextElideMode(Qt::ElideRight);
    view->setSortingEnabled(true);
    view->horizontalHeader()->setStretchLastSection(false);
}

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("Task Manager"));
    resize(1120, 700);
    setMinimumSize(860, 560);

    qRegisterMetaType<SystemStats>("SystemStats");
    qRegisterMetaType<ProcessInfo>("ProcessInfo");
    qRegisterMetaType<UserAggregate>("UserAggregate");
    qRegisterMetaType<MonitorSnapshot>("MonitorSnapshot");
    qRegisterMetaType<DeviceHardwareInfo>("DeviceHardwareInfo");
    qRegisterMetaType<DeviceDynamicInfo>("DeviceDynamicInfo");

    m_cpuHist.fill(0.0, 60);
    m_memHist.fill(0.0, 60);
    m_diskHist.fill(0.0, 60);
    m_netHist.fill(0.0, 60);

    setupUi();
    applyTheme(true);

    auto *findShortcut = new QShortcut(QKeySequence::Find, this);
    connect(findShortcut, &QShortcut::activated, this, [this]() {
        if (m_searchBox->isVisible()) {
            m_searchBox->setFocus();
            m_searchBox->selectAll();
        }
    });
    auto *refreshShortcut = new QShortcut(QKeySequence(Qt::Key_F5), this);
    connect(refreshShortcut, &QShortcut::activated, this, [this]() {
        if (m_worker) {
            QMetaObject::invokeMethod(m_worker, "requestImmediateRefresh", Qt::QueuedConnection, Q_ARG(bool, true));
        }
    });

    startMonitorWorker();
}

MainWindow::~MainWindow() {
    stopMonitorWorker();
}

void MainWindow::startMonitorWorker() {
    m_workerThread = new QThread(this);
    m_worker = new MonitorWorker();
    m_worker->moveToThread(m_workerThread);

    connect(m_workerThread, &QThread::started, m_worker, &MonitorWorker::start);
    connect(m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &MonitorWorker::snapshotAvailable, this, &MainWindow::onSnapshotAvailable, Qt::QueuedConnection);
    connect(m_worker, &MonitorWorker::deviceInfoReady, this, &MainWindow::onDeviceInfoReady, Qt::QueuedConnection);

    m_workerThread->start();
}

void MainWindow::stopMonitorWorker() {
    if (m_worker) {
        m_worker->requestStop();
    }
    if (m_workerThread) {
        m_workerThread->quit();
        m_workerThread->wait();
        m_worker = nullptr;
        delete m_workerThread;
        m_workerThread = nullptr;
    }
}

void MainWindow::setActiveTab(int index) {
    if (index >= 0 && index < m_navList->count()) {
        m_navList->setCurrentRow(index);
    }
}

void MainWindow::setDarkModeEnabled(bool dark) {
    if (m_themeCombo) {
        m_themeCombo->setCurrentIndex(dark ? 0 : 1);
    } else {
        applyTheme(dark);
    }
}

int MainWindow::activeTab() const {
    return m_stack ? m_stack->currentIndex() : -1;
}

int MainWindow::processRowCount() const {
    return m_procProxy ? m_procProxy->rowCount() : 0;
}

int MainWindow::usersRowCount() const {
    return m_usersProxy ? m_usersProxy->rowCount() : 0;
}

int MainWindow::detailsRowCount() const {
    return m_detailsProxy ? m_detailsProxy->rowCount() : 0;
}

void MainWindow::setupUi() {
    auto *central = new QWidget(this);
    auto *rootLayout = new QHBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // Left Navigation Rail (Device Info placed last)
    auto *navPanel = new QFrame(central);
    navPanel->setObjectName("NavPanel");
    navPanel->setFixedWidth(210);
    auto *navLayout = new QVBoxLayout(navPanel);
    navLayout->setContentsMargins(8, 12, 8, 12);
    navLayout->setSpacing(8);

    auto *appBadge = new QLabel("  Task Manager", navPanel);
    appBadge->setObjectName("AppBadge");
    navLayout->addWidget(appBadge);

    m_navList = new QListWidget(navPanel);
    m_navList->setObjectName("NavList");
    m_navList->addItem("  Processes");
    m_navList->addItem("  Performance");
    m_navList->addItem("  Users");
    m_navList->addItem("  Details");
    m_navList->addItem("  Settings");
    m_navList->addItem("  Device Info");
    m_navList->setCurrentRow(0);
    connect(m_navList, &QListWidget::currentRowChanged, this, &MainWindow::onNavChanged);
    navLayout->addWidget(m_navList, 1);

    rootLayout->addWidget(navPanel);

    // Right Content Area
    auto *rightPanel = new QWidget(central);
    rightPanel->setObjectName("RightPanel");
    auto *rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(16, 12, 16, 12);
    rightLayout->setSpacing(10);

    // Top Command Bar
    auto *topBar = new QHBoxLayout();
    topBar->setSpacing(10);

    m_pageTitle = new QLabel("Processes", rightPanel);
    m_pageTitle->setObjectName("PageTitle");
    topBar->addWidget(m_pageTitle);

    topBar->addStretch(1);

    m_searchBox = new QLineEdit(rightPanel);
    m_searchBox->setObjectName("SearchBox");
    m_searchBox->setPlaceholderText("Type a name, user, or PID to search");
    m_searchBox->setClearButtonEnabled(true);
    m_searchBox->setFixedWidth(300);
    connect(m_searchBox, &QLineEdit::textChanged, this, &MainWindow::onSearchChanged);
    topBar->addWidget(m_searchBox);

    topBar->addStretch(1);

    m_runTaskBtn = new QPushButton("Run new task", rightPanel);
    m_runTaskBtn->setObjectName("CmdButton");
    connect(m_runTaskBtn, &QPushButton::clicked, this, &MainWindow::onRunNewTask);
    topBar->addWidget(m_runTaskBtn);

    m_endTaskBtn = new QPushButton("End task", rightPanel);
    m_endTaskBtn->setObjectName("AccentButton");
    connect(m_endTaskBtn, &QPushButton::clicked, this, &MainWindow::onEndTask);
    topBar->addWidget(m_endTaskBtn);

    m_pauseBtn = new QPushButton("Pause", rightPanel);
    m_pauseBtn->setObjectName("CmdButton");
    connect(m_pauseBtn, &QPushButton::clicked, this, &MainWindow::onTogglePause);
    topBar->addWidget(m_pauseBtn);

    rightLayout->addLayout(topBar);

    // Stacked Pages
    m_devicePage = new DeviceInfoPage(this);
    connect(m_devicePage, &DeviceInfoPage::refreshRequested, this, [this]() {
        if (m_worker) {
            QMetaObject::invokeMethod(m_worker, "probeDeviceInfo", Qt::QueuedConnection);
        }
    });

    m_stack = new QStackedWidget(rightPanel);
    m_stack->addWidget(buildProcessesPage());
    m_stack->addWidget(buildPerformancePage());
    m_stack->addWidget(buildUsersPage());
    m_stack->addWidget(buildDetailsPage());
    m_stack->addWidget(buildSettingsPage());
    m_stack->addWidget(m_devicePage);
    rightLayout->addWidget(m_stack, 1);

    rootLayout->addWidget(rightPanel, 1);
    setCentralWidget(central);
}

QWidget *MainWindow::buildProcessesPage() {
    auto *w = new QWidget(this);
    auto *lay = new QVBoxLayout(w);
    lay->setContentsMargins(0, 0, 0, 0);

    m_procModel = new ProcessTableModel(ProcessTableModel::Mode::Processes, this);
    m_procProxy = new ProcessProxyModel(m_procModel, this);

    m_procView = new QTableView(w);
    m_procView->setModel(m_procProxy);
    configureDataTableView(m_procView);
    m_procView->sortByColumn(3, Qt::DescendingOrder);
    m_procView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_procView, &QTableView::customContextMenuRequested, this, &MainWindow::onProcessContextMenu);

    auto *hh = m_procView->horizontalHeader();
    hh->setSectionResizeMode(0, QHeaderView::Stretch);
    const int colWidths[] = {0, 80, 105, 85, 105, 115};
    for (int col = 1; col <= 5; ++col) {
        hh->setSectionResizeMode(col, QHeaderView::Interactive);
        m_procView->setColumnWidth(col, colWidths[col]);
    }

    auto *delShortcut = new QShortcut(QKeySequence::Delete, m_procView);
    delShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(delShortcut, &QShortcut::activated, this, &MainWindow::onEndTask);

    lay->addWidget(m_procView);
    return w;
}

QWidget *MainWindow::createPerfCard(const QString &title, const QColor &accent, SparklineWidget **outSpark, QLabel **outSub) {
    auto *card = new QWidget();
    auto *lay = new QHBoxLayout(card);
    lay->setContentsMargins(8, 8, 8, 8);
    lay->setSpacing(10);

    auto *spark = new SparklineWidget(card);
    spark->setAccentColor(accent);
    *outSpark = spark;
    lay->addWidget(spark);

    auto *textCol = new QVBoxLayout();
    textCol->setSpacing(2);
    auto *tLbl = new QLabel(title, card);
    tLbl->setObjectName("CardTitle");
    auto *sLbl = new QLabel("0%", card);
    sLbl->setObjectName("CardSub");
    *outSub = sLbl;
    textCol->addWidget(tLbl);
    textCol->addWidget(sLbl);
    lay->addLayout(textCol, 1);

    return card;
}

QWidget *MainWindow::buildPerformancePage() {
    auto *w = new QWidget(this);
    auto *lay = new QHBoxLayout(w);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(14);

    m_perfList = new QListWidget(w);
    m_perfList->setObjectName("PerfList");
    m_perfList->setFixedWidth(220);

    auto addCardItem = [this](const QString &title, const QColor &accent, SparklineWidget **spark, QLabel **sub) {
        auto *item = new QListWidgetItem(m_perfList);
        item->setSizeHint(QSize(200, 60));
        auto *card = createPerfCard(title, accent, spark, sub);
        m_perfList->setItemWidget(item, card);
    };

    addCardItem("CPU", QColor("#0A84FF"), &m_cpuSpark, &m_cpuCardSub);
    addCardItem("Memory", QColor("#AF52DE"), &m_memSpark, &m_memCardSub);
    addCardItem("Disk", QColor("#30D158"), &m_diskSpark, &m_diskCardSub);
    addCardItem("Network", QColor("#FF9F0A"), &m_netSpark, &m_netCardSub);
    m_perfList->setCurrentRow(0);
    connect(m_perfList, &QListWidget::currentRowChanged, this, &MainWindow::onPerfDeviceChanged);
    lay->addWidget(m_perfList);

    auto *detailCard = new QFrame(w);
    detailCard->setObjectName("CardFrame");
    auto *detailLay = new QVBoxLayout(detailCard);
    detailLay->setContentsMargins(16, 14, 16, 14);
    detailLay->setSpacing(10);

    auto *hdrRow = new QHBoxLayout();
    m_perfHeaderTitle = new QLabel("CPU", detailCard);
    m_perfHeaderTitle->setObjectName("PerfBigTitle");
    m_perfHeaderSub = new QLabel("", detailCard);
    m_perfHeaderSub->setObjectName("PerfSubTitle");
    hdrRow->addWidget(m_perfHeaderTitle);
    hdrRow->addStretch(1);
    hdrRow->addWidget(m_perfHeaderSub);
    detailLay->addLayout(hdrRow);

    m_mainChart = new PerfChartWidget(detailCard);
    detailLay->addWidget(m_mainChart, 1);

    auto *statsGrid = new QGridLayout();
    statsGrid->setHorizontalSpacing(24);
    statsGrid->setVerticalSpacing(8);
    for (int i = 0; i < 6; ++i) {
        auto *n = new QLabel("", detailCard);
        n->setObjectName("StatName");
        auto *v = new QLabel("", detailCard);
        v->setObjectName("StatVal");
        m_statNames.push_back(n);
        m_statValues.push_back(v);

        const int row = i % 3;
        const int col = (i / 3) * 2;
        statsGrid->addWidget(n, row, col);
        statsGrid->addWidget(v, row, col + 1);
    }
    detailLay->addLayout(statsGrid);
    lay->addWidget(detailCard, 1);

    return w;
}

QWidget *MainWindow::buildUsersPage() {
    auto *w = new QWidget(this);
    auto *lay = new QVBoxLayout(w);
    lay->setContentsMargins(0, 0, 0, 0);

    m_usersModel = new UsersTableModel(this);
    m_usersProxy = new UsersProxyModel(m_usersModel, this);

    m_usersView = new QTableView(w);
    m_usersView->setModel(m_usersProxy);
    configureDataTableView(m_usersView);
    m_usersView->sortByColumn(2, Qt::DescendingOrder);

    auto *hh = m_usersView->horizontalHeader();
    hh->setSectionResizeMode(0, QHeaderView::Stretch);
    const int colWidths[] = {0, 100, 90, 110};
    for (int col = 1; col <= 3; ++col) {
        hh->setSectionResizeMode(col, QHeaderView::Interactive);
        m_usersView->setColumnWidth(col, colWidths[col]);
    }
    lay->addWidget(m_usersView);
    return w;
}

QWidget *MainWindow::buildDetailsPage() {
    auto *w = new QWidget(this);
    auto *lay = new QVBoxLayout(w);
    lay->setContentsMargins(0, 0, 0, 0);

    m_detailsModel = new ProcessTableModel(ProcessTableModel::Mode::Details, this);
    m_detailsProxy = new ProcessProxyModel(m_detailsModel, this);

    m_detailsView = new QTableView(w);
    m_detailsView->setModel(m_detailsProxy);
    configureDataTableView(m_detailsView);
    m_detailsView->sortByColumn(5, Qt::DescendingOrder);
    m_detailsView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_detailsView, &QTableView::customContextMenuRequested, this, &MainWindow::onProcessContextMenu);

    auto *hh = m_detailsView->horizontalHeader();
    const int colWidths[] = {180, 75, 95, 105, 80, 95};
    for (int col = 0; col <= 5; ++col) {
        hh->setSectionResizeMode(col, QHeaderView::Interactive);
        m_detailsView->setColumnWidth(col, colWidths[col]);
    }
    hh->setSectionResizeMode(6, QHeaderView::Stretch);

    auto *delShortcut = new QShortcut(QKeySequence::Delete, m_detailsView);
    delShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(delShortcut, &QShortcut::activated, this, &MainWindow::onEndTask);

    lay->addWidget(m_detailsView);
    return w;
}

QWidget *MainWindow::buildSettingsPage() {
    auto *w = new QWidget(this);
    auto *lay = new QVBoxLayout(w);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(12);

    auto *card = new QFrame(w);
    card->setObjectName("CardFrame");
    auto *cLay = new QGridLayout(card);
    cLay->setContentsMargins(20, 18, 20, 18);
    cLay->setVerticalSpacing(14);
    cLay->setHorizontalSpacing(20);

    cLay->addWidget(new QLabel("App theme", card), 0, 0);
    m_themeCombo = new QComboBox(card);
    m_themeCombo->addItems({"Windows 11 Dark", "Windows 11 Light"});
    connect(m_themeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        applyTheme(idx == 0);
    });
    cLay->addWidget(m_themeCombo, 0, 1);

    cLay->addWidget(new QLabel("Update speed", card), 1, 0);
    m_intervalCombo = new QComboBox(card);
    m_intervalCombo->addItem("High (1.0s)", 1000);
    m_intervalCombo->addItem("Normal (1.5s)", 1500);
    m_intervalCombo->addItem("Low (2.5s)", 2500);
    m_intervalCombo->setCurrentIndex(1);
    connect(m_intervalCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (m_worker) {
            const int intervalMs = m_intervalCombo->itemData(idx).toInt();
            QMetaObject::invokeMethod(m_worker, "setInterval", Qt::QueuedConnection, Q_ARG(int, intervalMs));
        }
    });
    cLay->addWidget(m_intervalCombo, 1, 1);

    m_onTopCheck = new QCheckBox("Always on top", card);
    connect(m_onTopCheck, &QCheckBox::toggled, this, [this](bool on) {
        setWindowFlag(Qt::WindowStaysOnTopHint, on);
        show();
    });
    cLay->addWidget(m_onTopCheck, 2, 0, 1, 2);

    lay->addWidget(card);
    lay->addStretch(1);
    return w;
}

void MainWindow::onNavChanged(int index) {
    if (index < 0 || index >= 6) return;
    m_stack->setCurrentIndex(index);
    static const char *titles[] = {"Processes", "Performance", "Users", "Details", "Settings", "Device Info"};
    m_pageTitle->setText(titles[index]);
    const bool showProcControls = (index == 0 || index == 3);
    const bool isDeviceInfo = (index == 5);
    m_searchBox->setVisible(showProcControls);
    m_endTaskBtn->setVisible(showProcControls);
    m_runTaskBtn->setVisible(!isDeviceInfo);
    m_pauseBtn->setVisible(index < 4);

    syncActiveTab(index == 1);
}

void MainWindow::onPerfDeviceChanged(int index) {
    if (index < 0) return;
    m_activePerfDevice = index;
    updatePerformanceView(m_lastStats);
}

void MainWindow::onSearchChanged(const QString &text) {
    m_searchText = text.trimmed();
    const int curTab = m_stack->currentIndex();
    if (curTab == 0 && m_procProxy) {
        m_procProxy->setSearchText(m_searchText);
    } else if (curTab == 3 && m_detailsProxy) {
        m_detailsProxy->setSearchText(m_searchText);
    }
}

void MainWindow::onTogglePause() {
    m_paused = !m_paused;
    m_pauseBtn->setText(m_paused ? "Resume" : "Pause");
    if (m_worker) {
        QMetaObject::invokeMethod(m_worker, "setPaused", Qt::QueuedConnection, Q_ARG(bool, m_paused));
    }
}

int MainWindow::selectedPidFromActiveTable() const {
    QTableView *view = (m_stack->currentIndex() == 3) ? m_detailsView : m_procView;
    ProcessProxyModel *proxy = (m_stack->currentIndex() == 3) ? m_detailsProxy : m_procProxy;
    if (!view || !proxy || !view->selectionModel()) return -1;
    const QModelIndexList rows = view->selectionModel()->selectedRows();
    const QModelIndex idx = !rows.isEmpty() ? rows.first() : view->currentIndex();
    return idx.isValid() ? proxy->pidAtProxyRow(idx.row()) : -1;
}

void MainWindow::onEndTask() {
    const int pid = selectedPidFromActiveTable();
    if (pid <= 1) return;
    if (!SystemMonitor::terminateProcess(pid, false)) {
        QMessageBox::warning(this, "End task", QString("Could not terminate PID %1 (permission denied or exited).").arg(pid));
    } else if (m_worker) {
        QMetaObject::invokeMethod(m_worker, "requestImmediateRefresh", Qt::QueuedConnection, Q_ARG(bool, true));
    }
}

void MainWindow::onForceKill() {
    const int pid = selectedPidFromActiveTable();
    if (pid <= 1) return;
    if (!SystemMonitor::terminateProcess(pid, true)) {
        QMessageBox::warning(this, "Force kill", QString("Could not kill PID %1.").arg(pid));
    } else if (m_worker) {
        QMetaObject::invokeMethod(m_worker, "requestImmediateRefresh", Qt::QueuedConnection, Q_ARG(bool, true));
    }
}

void MainWindow::onRunNewTask() {
    bool ok = false;
    const QString cmd = QInputDialog::getText(this, "Run new task", "Command or application name:", QLineEdit::Normal, "", &ok);
    if (!ok || cmd.trimmed().isEmpty()) return;
    QStringList parts = SystemMonitor::splitCommandLine(cmd.trimmed());
    if (parts.isEmpty()) return;
    const QString prog = parts.takeFirst();
    if (!QProcess::startDetached(prog, parts)) {
        QMessageBox::warning(this, "Run new task", QString("Failed to launch '%1'.").arg(cmd));
    }
}

void MainWindow::onProcessContextMenu(const QPoint &pos) {
    QTableView *view = qobject_cast<QTableView *>(sender());
    if (!view || !view->indexAt(pos).isValid()) return;
    const int pid = selectedPidFromActiveTable();
    if (pid <= 0) return;

    QMenu menu(this);
    menu.addAction("End task (SIGTERM)", this, &MainWindow::onEndTask);
    menu.addAction("Force kill (SIGKILL)", this, &MainWindow::onForceKill);
    menu.addSeparator();
    menu.addAction(QString("Copy PID (%1)").arg(pid), this, [pid]() {
        QApplication::clipboard()->setText(QString::number(pid));
    });
    menu.exec(view->viewport()->mapToGlobal(pos));
}

void MainWindow::refreshData() {
    if (m_paused || !m_worker) return;
    QMetaObject::invokeMethod(m_worker, "requestImmediateRefresh", Qt::QueuedConnection, Q_ARG(bool, false));
}

void MainWindow::onSnapshotAvailable() {
    if (!m_worker) return;
    MonitorSnapshot snap;
    if (!m_worker->takePendingSnapshot(snap)) return;
    applySnapshot(std::move(snap));
}

void MainWindow::onDeviceInfoReady(const DeviceHardwareInfo &hw) {
    if (!m_devicePage) return;
    DeviceHardwareInfo withDisplays = hw;
    withDisplays.displays = DeviceProbe::probeDisplays();
    m_devicePage->setHardwareInfo(withDisplays);
    if (m_hasSnapshot) {
        m_devicePage->updateDynamicInfo(DeviceProbe::sampleDynamicInfo(m_lastStats));
    }
}

void MainWindow::applySnapshot(MonitorSnapshot snapshot) {
    m_hasSnapshot = true;
    m_lastStats = snapshot.stats;
    m_lastProcs = std::move(snapshot.processes);
    m_lastUsers = std::move(snapshot.users);

    auto pushHist = [](QVector<double> &v, double val) {
        if (v.size() >= 60) v.removeFirst();
        v.push_back(val);
    };
    pushHist(m_cpuHist, m_lastStats.cpuPercent);
    pushHist(m_memHist, m_lastStats.memPercent);
    const double diskTotalKBps = m_lastStats.diskReadKBps + m_lastStats.diskWriteKBps;
    pushHist(m_diskHist, std::min(100.0, diskTotalKBps / 1024.0 * 10.0));
    const double netTotalKBps = m_lastStats.netRecvKBps + m_lastStats.netSendKBps;
    pushHist(m_netHist, netTotalKBps);

    m_procDirty = true;
    m_usersDirty = true;
    m_detailsDirty = true;
    m_perfDirty = true;

    syncActiveTab(false);
}

void MainWindow::syncActiveTab(bool forcePerfCards) {
    if (!m_hasSnapshot) return;
    const int curTab = m_stack->currentIndex();
    if (curTab == 0) {
        syncProcessesTab();
    } else if (curTab == 1) {
        if (forcePerfCards || m_perfDirty) {
            updatePerformanceCards(m_lastStats);
            updatePerformanceView(m_lastStats);
            m_perfDirty = false;
        }
    } else if (curTab == 2) {
        syncUsersTab();
    } else if (curTab == 3) {
        syncDetailsTab();
    } else if (curTab == 5 && m_devicePage) {
        m_devicePage->updateDynamicInfo(DeviceProbe::sampleDynamicInfo(m_lastStats));
    }
}

void MainWindow::syncProcessesTab() {
    if (m_procDirty && m_procModel) {
        m_procModel->updateProcesses(m_lastProcs);
        m_procDirty = false;
    }
    if (m_procProxy) {
        m_procProxy->setSearchText(m_searchText);
    }
}

void MainWindow::syncUsersTab() {
    if (m_usersDirty && m_usersModel) {
        m_usersModel->updateUsers(m_lastUsers);
        m_usersDirty = false;
    }
}

void MainWindow::syncDetailsTab() {
    if (m_detailsDirty && m_detailsModel) {
        m_detailsModel->updateProcesses(m_lastProcs);
        m_detailsDirty = false;
    }
    if (m_detailsProxy) {
        m_detailsProxy->setSearchText(m_searchText);
    }
}

void MainWindow::updatePerformanceCards(const SystemStats &stats) {
    m_cpuSpark->setValues(m_cpuHist);
    const QString freqStr = (stats.cpuFreqMHz > 0.0)
        ? QString("%1 GHz").arg(stats.cpuFreqMHz / 1000.0, 0, 'f', 2)
        : QString("N/A");
    m_cpuCardSub->setText(QString("%1%  %2").arg(stats.cpuPercent, 0, 'f', 0).arg(freqStr));

    m_memSpark->setValues(m_memHist);
    m_memCardSub->setText(QString("%1/%2 GB (%3%)")
                              .arg(stats.memUsedMB / 1024.0, 0, 'f', 1)
                              .arg(stats.memTotalMB / 1024.0, 0, 'f', 1)
                              .arg(stats.memPercent, 0, 'f', 0));

    m_diskSpark->setValues(m_diskHist);
    m_diskCardSub->setText(QString("R:%1 W:%2 KB/s")
                               .arg(stats.diskReadKBps, 0, 'f', 0)
                               .arg(stats.diskWriteKBps, 0, 'f', 0));

    m_netSpark->setMaxValue(std::max(100.0, *std::max_element(m_netHist.begin(), m_netHist.end())));
    m_netSpark->setValues(m_netHist);
    m_netCardSub->setText(QString("R:%1 S:%2 KB/s")
                              .arg(stats.netRecvKBps, 0, 'f', 0)
                              .arg(stats.netSendKBps, 0, 'f', 0));
}

void MainWindow::updatePerformanceView(const SystemStats &s) {
    const QVector<double> *hist = &m_cpuHist;

    if (m_activePerfDevice == 0) {
        m_perfHeaderTitle->setText("CPU");
        m_perfHeaderSub->setText(s.cpuModel);
        m_mainChart->setAccentColor(QColor("#0A84FF"));
        m_mainChart->setMaxValue(100.0);
        m_mainChart->setTitle("% Utilization", "100%");
        hist = &m_cpuHist;

        const QString speedStr = (s.cpuFreqMHz > 0.0)
            ? QString("%1 GHz").arg(s.cpuFreqMHz / 1000.0, 0, 'f', 2)
            : QString("N/A");
        m_statNames[0]->setText("Utilization"); m_statValues[0]->setText(QString("%1%").arg(s.cpuPercent, 0, 'f', 1));
        m_statNames[1]->setText("Speed");       m_statValues[1]->setText(speedStr);
        m_statNames[2]->setText("Logical CPUs");m_statValues[2]->setText(QString::number(s.cpuCores));
        m_statNames[3]->setText("Processes");   m_statValues[3]->setText(QString::number(s.totalProcesses));
        m_statNames[4]->setText("Threads");     m_statValues[4]->setText(QString::number(s.totalThreads));
        m_statNames[5]->setText("Up time");     m_statValues[5]->setText(SystemMonitor::formatUptime(s.uptimeSeconds));
    } else if (m_activePerfDevice == 1) {
        m_perfHeaderTitle->setText("Memory");
        m_perfHeaderSub->setText(QString("%1 GB").arg(s.memTotalMB / 1024.0, 0, 'f', 1));
        m_mainChart->setAccentColor(QColor("#AF52DE"));
        m_mainChart->setMaxValue(100.0);
        m_mainChart->setTitle("Memory usage", QString("%1 GB").arg(s.memTotalMB / 1024.0, 0, 'f', 1));
        hist = &m_memHist;

        m_statNames[0]->setText("In use");      m_statValues[0]->setText(QString("%1 GB").arg(s.memUsedMB / 1024.0, 0, 'f', 2));
        m_statNames[1]->setText("Available");   m_statValues[1]->setText(QString("%1 GB").arg(s.memAvailableMB / 1024.0, 0, 'f', 2));
        m_statNames[2]->setText("Cached");      m_statValues[2]->setText(QString("%1 GB").arg(s.memCachedMB / 1024.0, 0, 'f', 2));
        m_statNames[3]->setText("Swap used");   m_statValues[3]->setText(QString("%1 MB").arg(s.swapUsedMB, 0, 'f', 0));
        m_statNames[4]->setText("Swap total");  m_statValues[4]->setText(QString("%1 MB").arg(s.swapTotalMB, 0, 'f', 0));
        m_statNames[5]->setText("Usage");       m_statValues[5]->setText(QString("%1%").arg(s.memPercent, 0, 'f', 1));
    } else if (m_activePerfDevice == 2) {
        m_perfHeaderTitle->setText("Disk (/)");
        m_perfHeaderSub->setText(QString("%1 / %2 GB").arg(s.diskUsedGB, 0, 'f', 0).arg(s.diskTotalGB, 0, 'f', 0));
        m_mainChart->setAccentColor(QColor("#30D158"));
        m_mainChart->setMaxValue(100.0);
        m_mainChart->setTitle("Disk activity", "100%");
        hist = &m_diskHist;

        m_statNames[0]->setText("Read speed");  m_statValues[0]->setText(QString("%1 KB/s").arg(s.diskReadKBps, 0, 'f', 1));
        m_statNames[1]->setText("Write speed"); m_statValues[1]->setText(QString("%1 KB/s").arg(s.diskWriteKBps, 0, 'f', 1));
        m_statNames[2]->setText("Capacity");    m_statValues[2]->setText(QString("%1 GB").arg(s.diskTotalGB, 0, 'f', 1));
        m_statNames[3]->setText("Used");        m_statValues[3]->setText(QString("%1 GB").arg(s.diskUsedGB, 0, 'f', 1));
        m_statNames[4]->setText("Free");        m_statValues[4]->setText(QString("%1 GB").arg(std::max(0.0, s.diskTotalGB - s.diskUsedGB), 0, 'f', 1));
        m_statNames[5]->setText("Mount");       m_statValues[5]->setText("/");
    } else {
        m_perfHeaderTitle->setText("Network");
        m_perfHeaderSub->setText(s.netInterface);
        m_mainChart->setAccentColor(QColor("#FF9F0A"));
        const double maxVal = std::max(100.0, *std::max_element(m_netHist.begin(), m_netHist.end()));
        m_mainChart->setMaxValue(maxVal);
        m_mainChart->setTitle("Throughput", QString("%1 KB/s").arg(maxVal, 0, 'f', 0));
        hist = &m_netHist;

        m_statNames[0]->setText("Receive");     m_statValues[0]->setText(QString("%1 KB/s").arg(s.netRecvKBps, 0, 'f', 1));
        m_statNames[1]->setText("Send");        m_statValues[1]->setText(QString("%1 KB/s").arg(s.netSendKBps, 0, 'f', 1));
        m_statNames[2]->setText("Interface");   m_statValues[2]->setText(s.netInterface);
        m_statNames[3]->setText("Up time");     m_statValues[3]->setText(SystemMonitor::formatUptime(s.uptimeSeconds));
        m_statNames[4]->setText("");            m_statValues[4]->setText("");
        m_statNames[5]->setText("");            m_statValues[5]->setText("");
    }

    m_mainChart->setValues(*hist);
}

void MainWindow::applyTheme(bool dark) {
    m_darkMode = dark;
    m_mainChart->setDarkMode(dark);
    m_cpuSpark->setDarkMode(dark);
    m_memSpark->setDarkMode(dark);
    m_diskSpark->setDarkMode(dark);
    m_netSpark->setDarkMode(dark);
    if (m_procModel) m_procModel->setDarkMode(dark);
    if (m_detailsModel) m_detailsModel->setDarkMode(dark);
    if (m_devicePage) m_devicePage->setDarkMode(dark);

    const QString winBg     = dark ? "#1C1C1E" : "#F2F2F7";
    const QString navBg     = dark ? "#18181A" : "#EBEBF0";
    const QString cardBg    = dark ? "#252528" : "#FFFFFF";
    const QString hoverBg   = dark ? "#323236" : "#E5E5EA";
    const QString border    = dark ? "#343438" : "#D8D8DF";
    const QString textMain  = dark ? "#F5F5F7" : "#1D1D1F";
    const QString textMuted = dark ? "#98989D" : "#6E6E73";
    const QString accent    = dark ? "#0A84FF" : "#007AFF";
    const QString accentTxt = "#FFFFFF";

    const QString subtleChip = dark ? "rgba(255, 255, 255, 10)" : "rgba(0, 0, 0, 7)";
    const QString ssdBg      = dark ? "rgba(48, 209, 88, 30)" : "rgba(52, 199, 89, 28)";
    const QString ssdText    = dark ? "#30D158" : "#248A3D";
    const QString ssdBorder  = dark ? "rgba(48, 209, 88, 95)" : "rgba(36, 138, 61, 80)";
    const QString hddBg      = dark ? "rgba(255, 159, 10, 30)" : "rgba(255, 149, 0, 28)";
    const QString hddText    = dark ? "#FF9F0A" : "#C96A00";
    const QString hddBorder  = dark ? "rgba(255, 159, 10, 95)" : "rgba(201, 106, 0, 80)";
    const QString segTrack   = dark ? "#18181A" : "#E5E5EA";
    const QString segActive  = dark ? "#3A3A3C" : "#FFFFFF";

    const QString qss = QString(R"(
        QMainWindow, QWidget#RightPanel { background-color: %1; color: %6; font-family: "SF Pro Text", "Segoe UI", "Ubuntu", sans-serif; font-size: 13px; }
        QFrame#NavPanel { background-color: %2; border-right: 1px solid %5; }
        QLabel#AppBadge { font-size: 15px; font-weight: 600; color: %6; padding: 6px 4px; }
        QLabel#PageTitle { font-size: 20px; font-weight: 600; color: %6; }
        QLabel#PerfBigTitle { font-size: 20px; font-weight: 600; color: %6; }
        QLabel#PerfSubTitle { font-size: 12px; color: %7; }
        QLabel#CardTitle { font-size: 13px; font-weight: 600; color: %6; }
        QLabel#CardSub { font-size: 11px; color: %7; }
        QLabel#StatName { font-size: 12px; color: %7; }
        QLabel#StatVal { font-size: 14px; font-weight: 600; color: %6; }

        QScrollArea#DeviceScroll, QWidget#DeviceScrollBody { background: transparent; border: none; }
        QLabel#DeviceHeroTitle { font-size: 17px; font-weight: 700; color: %6; }
        QLabel#WidgetCardHeader { font-size: 10px; font-weight: 700; color: %7; }
        QLabel#SquircleBigTitle { font-size: 17px; font-weight: 700; color: %6; }
        QLabel#SquircleSubTitle { font-size: 12px; font-weight: 600; color: %6; }
        QLabel#SquircleMeta { font-size: 11px; color: %7; }
        QLabel#SquircleMetaStrong { font-size: 11px; font-weight: 600; color: %6; }
        QLabel#SpecKey { font-size: 12px; color: %7; padding: 3px 0; }
        QLabel#SpecVal { font-size: 12px; font-weight: 600; color: %6; padding: 3px 0; }
        QLabel#PillBadge { background-color: __SUBTLE_CHIP__; color: %6; border: 1px solid %5; border-radius: 9px; padding: 2px 8px; font-size: 10px; font-weight: 600; }
        QLabel#SsdBadge { background-color: __SSD_BG__; color: __SSD_TEXT__; border: 1px solid __SSD_BORDER__; border-radius: 7px; padding: 1px 6px; font-size: 10px; font-weight: 700; }
        QLabel#HddBadge { background-color: __HDD_BG__; color: __HDD_TEXT__; border: 1px solid __HDD_BORDER__; border-radius: 7px; padding: 1px 6px; font-size: 10px; font-weight: 700; }
        QFrame#SubChip { background-color: __SUBTLE_CHIP__; border: 1px solid %5; border-radius: 10px; }
        QFrame#SegmentedSwitch { background-color: __SEG_TRACK__; border: 1px solid %5; border-radius: 11px; }
        QPushButton#SegmentBtn { background: transparent; color: %7; border: none; border-radius: 8px; padding: 4px 14px; font-weight: 600; font-size: 12px; }
        QPushButton#SegmentBtn:checked { background-color: __SEG_ACTIVE__; color: %6; }
        QPushButton#SmallPillBtn { background-color: __SUBTLE_CHIP__; color: %8; border: 1px solid %5; border-radius: 9px; padding: 3px 10px; font-size: 11px; font-weight: 600; }
        QPushButton#SmallPillBtn:hover { background-color: %4; }

        QListWidget#NavList { background: transparent; border: none; outline: 0; }
        QListWidget#NavList::item { height: 38px; border-radius: 6px; padding-left: 8px; color: %6; margin: 2px 0; }
        QListWidget#NavList::item:hover { background-color: %4; }
        QListWidget#NavList::item:selected { background-color: %4; border-left: 3px solid %8; font-weight: 600; }

        QListWidget#PerfList { background: transparent; border: none; outline: 0; }
        QListWidget#PerfList::item { border-radius: 8px; margin-bottom: 4px; }
        QListWidget#PerfList::item:hover { background-color: %4; }
        QListWidget#PerfList::item:selected { background-color: %3; border: 1px solid %8; }

        QFrame#CardFrame { background-color: %3; border: 1px solid %5; border-radius: 8px; }

        QLineEdit#SearchBox { background-color: %3; color: %6; border: 1px solid %5; border-bottom: 2px solid %8; border-radius: 6px; padding: 6px 10px; }
        QPushButton#CmdButton { background-color: %3; color: %6; border: 1px solid %5; border-radius: 6px; padding: 6px 14px; }
        QPushButton#CmdButton:hover { background-color: %4; }
        QPushButton#AccentButton { background-color: %8; color: %9; border: none; border-radius: 6px; padding: 6px 14px; font-weight: 600; }

        QTableView#DataTable { background-color: %3; color: %6; border: 1px solid %5; border-radius: 8px; gridline-color: %5; selection-background-color: %4; selection-color: %6; }
        QHeaderView::section { background-color: %3; color: %7; border: none; border-bottom: 1px solid %5; padding: 8px; font-weight: 600; }
        QComboBox { background-color: %3; color: %6; border: 1px solid %5; border-radius: 6px; padding: 5px 10px; }
        QComboBox QAbstractItemView { background-color: %3; color: %6; border: 1px solid %5; selection-background-color: %4; selection-color: %6; }
        QCheckBox { color: %6; }
        QMenu { background-color: %3; color: %6; border: 1px solid %5; border-radius: 6px; padding: 4px; }
        QMenu::item { padding: 6px 18px; border-radius: 4px; }
        QMenu::item:selected { background-color: %4; }
        QDialog, QMessageBox, QInputDialog { background-color: %1; color: %6; }
        QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
        QScrollBar::handle:vertical { background: %5; border-radius: 4px; min-height: 24px; }
        QScrollBar::handle:vertical:hover { background: %7; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }
        QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
        QScrollBar::handle:horizontal { background: %5; border-radius: 4px; min-width: 24px; }
        QScrollBar::handle:horizontal:hover { background: %7; }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0px; }
    )").arg(winBg, navBg, cardBg, hoverBg, border, textMain, textMuted, accent, accentTxt)
       .replace(QStringLiteral("__SUBTLE_CHIP__"), subtleChip)
       .replace(QStringLiteral("__SSD_BG__"), ssdBg)
       .replace(QStringLiteral("__SSD_TEXT__"), ssdText)
       .replace(QStringLiteral("__SSD_BORDER__"), ssdBorder)
       .replace(QStringLiteral("__HDD_BG__"), hddBg)
       .replace(QStringLiteral("__HDD_TEXT__"), hddText)
       .replace(QStringLiteral("__HDD_BORDER__"), hddBorder)
       .replace(QStringLiteral("__SEG_TRACK__"), segTrack)
       .replace(QStringLiteral("__SEG_ACTIVE__"), segActive);

    setStyleSheet(qss);
}
