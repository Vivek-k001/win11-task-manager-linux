#include <QtTest/QtTest>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QListWidget>
#include <QPixmap>
#include <QTableView>

#include "device_info.h"
#include "device_info_page.h"
#include "device_widgets.h"
#include "main_window.h"
#include "perf_chart.h"
#include "process_models.h"
#include "system_monitor.h"

namespace {

MonitorSnapshot makeSyntheticSnapshot(int count, int tick, int removeModulo = 0) {
    MonitorSnapshot snap;
    snap.stats.cpuCores = 4;
    snap.stats.cpuModel = QStringLiteral("Synthetic CPU");
    snap.stats.cpuFreqMHz = 1700.0;
    snap.stats.cpuPercent = 18.5 + (tick % 10);
    snap.stats.memTotalMB = 8192.0;
    snap.stats.memUsedMB = 3072.0;
    snap.stats.memAvailableMB = 5120.0;
    snap.stats.memPercent = 37.5;
    snap.stats.netInterface = QStringLiteral("eth0");

    snap.processes.reserve(count);
    for (int i = 0; i < count; ++i) {
        const int pid = 1000 + i * 2 + ((tick % 2 == 1 && i % 50 == 0) ? 1 : 0);
        if (removeModulo > 0 && (i % removeModulo == 0)) continue;

        ProcessInfo p;
        p.pid = pid;
        p.name = (i % 3 == 0) ? QStringLiteral("Isolated Web Co") : QStringLiteral("systemd-service");
        p.state = (i % 10 == 0) ? QStringLiteral("Running") : QStringLiteral("Sleeping");
        p.user = (i % 4 == 0) ? QStringLiteral("root") : QStringLiteral("user");
        p.threads = 4 + ((i + tick) % 24);
        // Only ~10% of rows change CPU/mem each tick, mirroring desktop behavior.
        const double delta = (i % 10 == (tick % 10)) ? (tick * 0.7) : 0.0;
        p.cpuPercent = (i % 15 == 0) ? (2.5 + delta) : 0.0;
        p.memoryMB = 25.0 + (i % 200) + delta;
        p.memoryPercent = (p.memoryMB / snap.stats.memTotalMB) * 100.0;
        p.cmdline = QStringLiteral(
            "/usr/lib/firefox/firefox -contentproc -isForBrowser -prefsHandle 0 "
            "-prefMapHandle 1 -prefsLen 38726 -prefMapSize 264818 -jsInitHandle 2 "
            "-jsInitLen 247456 -parentBuildID 20261101120000 -appDir /usr/lib/firefox/browser "
            "{12345678-1234-1234-1234-1234567890ab} %1 true tab").arg(pid);
        snap.processes.push_back(std::move(p));
    }

    snap.stats.totalProcesses = snap.processes.size();
    snap.stats.totalThreads = snap.processes.size() * 8;
    snap.users = SystemMonitor::aggregateUsers(snap.processes);
    return snap;
}

} // namespace

class TaskManagerTests : public QObject {
    Q_OBJECT

private slots:
    void testFormatUptime();
    void testWholeDiskDevice();
    void testSplitCommandLine();
    void testTerminateSafety();
    void testAggregateUsers();
    void testIncrementalProcessModelAndSelection();
    void testLiveSystemSampling();
    void testPerfChartAndSparkline();
    void testDeviceProbeParsers();
    void testDeviceInfoWidgetsAndSwitch();
    void testMainWindowHeadless();
    void testDetailsAndProcessesResponsivenessBenchmark();
};

void TaskManagerTests::testFormatUptime() {
    QCOMPARE(SystemMonitor::formatUptime(0), QString("0:00:00:00"));
    QCOMPARE(SystemMonitor::formatUptime(59), QString("0:00:00:59"));
    QCOMPARE(SystemMonitor::formatUptime(3661), QString("0:01:01:01"));
    QCOMPARE(SystemMonitor::formatUptime(90061), QString("1:01:01:01"));
}

void TaskManagerTests::testWholeDiskDevice() {
    QVERIFY(SystemMonitor::isWholeDiskDevice("sda"));
    QVERIFY(SystemMonitor::isWholeDiskDevice("sdb"));
    QVERIFY(SystemMonitor::isWholeDiskDevice("sdaa"));
    QVERIFY(SystemMonitor::isWholeDiskDevice("vda"));
    QVERIFY(SystemMonitor::isWholeDiskDevice("xvda"));
    QVERIFY(SystemMonitor::isWholeDiskDevice("hda"));
    QVERIFY(SystemMonitor::isWholeDiskDevice("nvme0n1"));
    QVERIFY(SystemMonitor::isWholeDiskDevice("nvme1n2"));
    QVERIFY(SystemMonitor::isWholeDiskDevice("mmcblk0"));

    QVERIFY(!SystemMonitor::isWholeDiskDevice(""));
    QVERIFY(!SystemMonitor::isWholeDiskDevice("sda1"));
    QVERIFY(!SystemMonitor::isWholeDiskDevice("vda2"));
    QVERIFY(!SystemMonitor::isWholeDiskDevice("nvme0n1p1"));
    QVERIFY(!SystemMonitor::isWholeDiskDevice("mmcblk0p1"));
    QVERIFY(!SystemMonitor::isWholeDiskDevice("mmcblk0boot0"));
    QVERIFY(!SystemMonitor::isWholeDiskDevice("loop0"));
    QVERIFY(!SystemMonitor::isWholeDiskDevice("dm-0"));
    QVERIFY(!SystemMonitor::isWholeDiskDevice("sr0"));
}

void TaskManagerTests::testSplitCommandLine() {
    QCOMPARE(SystemMonitor::splitCommandLine(""), QStringList());
    QCOMPARE(SystemMonitor::splitCommandLine("   "), QStringList());
    QCOMPARE(SystemMonitor::splitCommandLine("htop"), QStringList({"htop"}));
    QCOMPARE(SystemMonitor::splitCommandLine("gnome-terminal -- bash -c \"echo hello world\""),
             QStringList({"gnome-terminal", "--", "bash", "-c", "echo hello world"}));
    QCOMPARE(SystemMonitor::splitCommandLine("python3 'my script.py' --flag\\ 1"),
             QStringList({"python3", "my script.py", "--flag 1"}));
    QCOMPARE(SystemMonitor::splitCommandLine("cmd \"\""),
             QStringList({"cmd", ""}));
}

void TaskManagerTests::testTerminateSafety() {
    QVERIFY(!SystemMonitor::terminateProcess(0, false));
    QVERIFY(!SystemMonitor::terminateProcess(0, true));
    QVERIFY(!SystemMonitor::terminateProcess(1, false));
    QVERIFY(!SystemMonitor::terminateProcess(1, true));
    QVERIFY(!SystemMonitor::terminateProcess(-42, false));
}

void TaskManagerTests::testAggregateUsers() {
    QVector<ProcessInfo> procs;
    ProcessInfo a; a.pid = 10; a.user = "root"; a.cpuPercent = 1.5; a.memoryMB = 10.0;
    ProcessInfo b; b.pid = 20; b.user = "user"; b.cpuPercent = 4.0; b.memoryMB = 50.0;
    ProcessInfo c; c.pid = 30; c.user = "root"; c.cpuPercent = 2.5; c.memoryMB = 20.0;
    procs << a << b << c;

    const QVector<UserAggregate> users = SystemMonitor::aggregateUsers(procs);
    QCOMPARE(users.size(), 2);
    QCOMPARE(users[0].user, QString("root"));
    QCOMPARE(users[0].processCount, 2);
    QCOMPARE(users[0].cpuPercent, 4.0);
    QCOMPARE(users[0].memoryMB, 30.0);
    QCOMPARE(users[1].user, QString("user"));
    QCOMPARE(users[1].processCount, 1);
}

void TaskManagerTests::testIncrementalProcessModelAndSelection() {
    ProcessTableModel model(ProcessTableModel::Mode::Details);
    ProcessProxyModel proxy(&model);
    QTableView view;
    view.setModel(&proxy);
    view.setSelectionBehavior(QAbstractItemView::SelectRows);
    view.setSelectionMode(QAbstractItemView::SingleSelection);
    view.setSortingEnabled(true);
    view.sortByColumn(5, Qt::DescendingOrder);

    // Tick 0: PIDs 10, 20, 30, 40
    QVector<ProcessInfo> t0;
    for (int pid : {10, 20, 30, 40}) {
        ProcessInfo p;
        p.pid = pid;
        p.name = QString("proc-%1").arg(pid);
        p.user = "user";
        p.state = "Sleeping";
        p.threads = 2;
        p.memoryMB = pid * 1.0;
        p.cmdline = QString("/usr/bin/proc-%1 --arg").arg(pid);
        t0.push_back(p);
    }
    model.updateProcesses(t0);
    QCOMPARE(proxy.rowCount(), 4);

    // Select PID 20 (currently proxy row 2 when sorted by Memory desc: 40, 30, 20, 10)
    QCOMPARE(proxy.pidAtProxyRow(2), 20);
    view.selectRow(2);
    QCOMPARE(proxy.pidAtProxyRow(view.selectionModel()->selectedRows().first().row()), 20);

    // Tick 1: remove PID 30 & 40, insert PID 5 & 25 & 50, boost PID 20 memory to top
    QVector<ProcessInfo> t1;
    for (int pid : {5, 10, 20, 25, 50}) {
        ProcessInfo p;
        p.pid = pid;
        p.name = QString("proc-%1").arg(pid);
        p.user = "user";
        p.state = "Running";
        p.threads = 3;
        p.memoryMB = (pid == 20) ? 999.0 : (pid * 1.0);
        p.cmdline = QString("/usr/bin/proc-%1 --arg").arg(pid);
        t1.push_back(p);
    }
    model.updateProcesses(t1);
    QCOMPARE(proxy.rowCount(), 5);
    // PID 20 moved to row 0 (highest memory) and stayed selected!
    QCOMPARE(proxy.pidAtProxyRow(0), 20);
    QVERIFY(!view.selectionModel()->selectedRows().isEmpty());
    QCOMPARE(proxy.pidAtProxyRow(view.selectionModel()->selectedRows().first().row()), 20);

    // Numeric PID search and cmdline search
    proxy.setSearchText("25");
    QCOMPARE(proxy.rowCount(), 1);
    QCOMPARE(proxy.pidAtProxyRow(0), 25);
    proxy.setSearchText("proc-50");
    QCOMPARE(proxy.rowCount(), 1);
    QCOMPARE(proxy.pidAtProxyRow(0), 50);
    proxy.setSearchText("");
    QCOMPARE(proxy.rowCount(), 5);
}

void TaskManagerTests::testLiveSystemSampling() {
    SystemMonitor monitor;
    QTest::qWait(120);
    const SystemStats stats = monitor.sampleSystem();

    QVERIFY(stats.cpuCores >= 1);
    QVERIFY(!stats.cpuModel.isEmpty());
    QVERIFY(stats.cpuFreqMHz > 0.0);
    QVERIFY(stats.cpuPercent >= 0.0 && stats.cpuPercent <= 100.0);
    QVERIFY(stats.memTotalMB > 0.0);
    QVERIFY(stats.memUsedMB > 0.0);
    QVERIFY(stats.memAvailableMB > 0.0);
    QVERIFY(stats.memPercent > 0.0 && stats.memPercent <= 100.0);
    QVERIFY(stats.diskTotalGB > 0.0);
    QVERIFY(!stats.netInterface.isEmpty());
    QVERIFY(stats.uptimeSeconds > 0);

    const QVector<ProcessInfo> procs = monitor.sampleProcesses(stats.memTotalMB);
    QVERIFY(!procs.isEmpty());

    // Verify ascending PID order invariant + valid fields
    int prevPid = 0;
    const qint64 selfPid = QCoreApplication::applicationPid();
    bool foundSelf = false;
    for (const ProcessInfo &p : procs) {
        QVERIFY(p.pid > prevPid);
        prevPid = p.pid;
        if (p.pid == selfPid) {
            foundSelf = true;
            QVERIFY(!p.name.isEmpty());
            QVERIFY(!p.user.isEmpty() && p.user != "-");
            QVERIFY(!p.cmdline.isEmpty());
            QVERIFY(p.threads >= 1);
            QVERIFY(p.memoryMB > 0.0);
            QVERIFY(p.cpuPercent >= 0.0 && p.cpuPercent <= 100.0);
        }
    }
    QVERIFY(foundSelf);

    // Second pass tests metadata cache hits & stability
    const QVector<ProcessInfo> procs2 = monitor.sampleProcesses(stats.memTotalMB);
    QVERIFY(!procs2.isEmpty());
}

void TaskManagerTests::testPerfChartAndSparkline() {
    PerfChartWidget chart;
    chart.resize(420, 220);
    chart.setTitle("% Utilization", "100%");
    chart.setMaxValue(100.0);
    chart.setValues({10.0, 25.5, 42.0, 88.0});
    chart.pushValue(55.0);
    chart.setDarkMode(false);
    const QPixmap chartLight = chart.grab();
    QVERIFY(!chartLight.isNull());
    chart.setDarkMode(true);
    const QPixmap chartDark = chart.grab();
    QVERIFY(!chartDark.isNull());
    chart.clear();

    SparklineWidget spark;
    spark.setMaxValue(100.0);
    spark.setValues({10.0, 20.0, 70.0});
    spark.pushValue(80.0);
    spark.setDarkMode(false);
    QVERIFY(!spark.grab().isNull());
}

void TaskManagerTests::testDeviceProbeParsers() {
    // 1. lsblk JSON parser (SSD + NVMe + HDD + loop skip)
    const QByteArray lsblkSample = R"({
        "blockdevices": [
            {"name":"loop0", "type":"loop", "size":4096, "rota":false, "tran":null, "model":null},
            {"name":"sda", "type":"disk", "size":256060514304, "rota":false, "tran":"sata", "model":"SPCC Solid State"},
            {"name":"nvme0n1", "type":"disk", "size":512110190592, "rota":false, "tran":"nvme", "model":"Samsung SSD 980"},
            {"name":"sdb", "type":"disk", "size":1000204886016, "rota":true, "tran":"sata", "model":"WDC WD10EZEX"}
        ]
    })";
    const QVector<StorageDriveInfo> drives = DeviceProbe::parseLsblkJson(lsblkSample);
    QCOMPARE(drives.size(), 3);
    QCOMPARE(drives[0].mediaType, QString("SATA SSD"));
    QCOMPARE(drives[1].mediaType, QString("NVMe SSD"));
    QCOMPARE(drives[2].mediaType, QString("HDD"));
    QVERIFY(drives[2].rotational);

    // 2. lspci map parser (dual GPU + wireless)
    const QString lspciSample =
        "00:02.0 VGA compatible controller: Intel Corporation Haswell-ULT Integrated Graphics Controller (rev 0b)\n"
        "06:00.0 Network controller: Broadcom Inc. and subsidiaries BCM43142 802.11b/g/n (rev 01)\n"
        "08:00.0 3D controller: NVIDIA Corporation GF117M [GeForce 820M] (rev a1)\n";
    const QHash<QString, QString> pci = DeviceProbe::parseLspciMap(lspciSample);
    QCOMPARE(pci.value("00:02.0"), QString("Intel Corporation Haswell-ULT Integrated Graphics Controller"));
    QCOMPARE(pci.value("08:00.0"), QString("NVIDIA Corporation GF117M [GeForce 820M]"));

    // 3. dmidecode RAM slot parser (1 populated, 1 empty)
    const QString dmiSample =
        "Handle 0x0010, DMI type 16, 23 bytes\n"
        "Physical Memory Array\n"
        "\tMaximum Capacity: 16 GB\n"
        "\tNumber Of Devices: 2\n\n"
        "Handle 0x0011, DMI type 17, 40 bytes\n"
        "Memory Device\n"
        "\tSize: 4096 MB\n"
        "\tForm Factor: SODIMM\n"
        "\tLocator: DIMM A\n"
        "\tType: DDR3\n"
        "\tSpeed: 1600 MT/s\n"
        "\tManufacturer: Kingston\n\n"
        "Handle 0x0012, DMI type 17, 40 bytes\n"
        "Memory Device\n"
        "\tSize: No Module Installed\n"
        "\tLocator: DIMM B\n";
    DeviceHardwareInfo parsedHw;
    QVERIFY(DeviceProbe::parseDmidecodeMemory(dmiSample, parsedHw));
    QCOMPARE(parsedHw.ramSlotStatus, RamSlotProbeStatus::Detected);
    QCOMPARE(parsedHw.ramTotalSlots, 2);
    QCOMPARE(parsedHw.ramUsedSlots, 1);
    QCOMPARE(parsedHw.ramMaxCapacity, QString("16 GB"));
    QVERIFY(parsedHw.ramTypeSummary.contains("DDR3"));
    QVERIFY(parsedHw.ramSlots[0].populated);
    QVERIFY(!parsedHw.ramSlots[1].populated);

    // 4. Live probe check
    const DeviceHardwareInfo liveHw = DeviceProbe::probeStaticInfo();
    QVERIFY(!liveHw.hostname.isEmpty());
    QVERIFY(!liveHw.cpuModel.isEmpty());
    QVERIFY(liveHw.logicalCores >= 1);
    QVERIFY(liveHw.totalRamMB > 0.0);
}

void TaskManagerTests::testDeviceInfoWidgetsAndSwitch() {
    DeviceHardwareInfo hw;
    hw.hostname = "test-host";
    hw.vendor = "Dell Inc.";
    hw.model = "Inspiron 3542";
    hw.boardVendor = "Dell Inc.";
    hw.boardName = "0RK2KV";
    hw.biosVersion = "A07";
    hw.biosDate = "05/21/2015";
    hw.osName = "Ubuntu 20.04.6 LTS";
    hw.kernelVersion = "5.4.0";
    hw.arch = "x86_64";
    hw.cpuModel = "Intel(R) Core(TM) i3-4005U CPU @ 1.70GHz";
    hw.physicalCores = 2;
    hw.logicalCores = 4;
    hw.totalRamMB = 4096.0;
    hw.ramSlotStatus = RamSlotProbeStatus::Detected;
    hw.ramTotalSlots = 2;
    hw.ramUsedSlots = 1;
    hw.ramTypeSummary = "DDR3 • 1600 MT/s";
    hw.ramSlots.push_back({"DIMM A", "4096 MB", 4096, true, "DDR3", "1600 MT/s", "SODIMM", "Kingston"});
    hw.ramSlots.push_back({"DIMM B", "Empty", 0, false, "", "", "", ""});
    hw.drives.push_back({"sda", "SPCC Solid State", "SATA SSD", "SATA", 256060514304ULL, false});
    hw.volumes.push_back({"/", "/dev/sda5", "ext4", 522000000000ULL, 254000000000ULL, 268000000000ULL});
    hw.gpus.push_back({"Intel Haswell-ULT Integrated Graphics", "Intel", "i915", "00:02.0", 0});
    hw.gpus.push_back({"NVIDIA GeForce 820M", "NVIDIA", "nouveau", "08:00.0", 2048});
    hw.networkAdapters.push_back({"wlp6s0", "Wi-Fi", "Broadcom BCM43142", "up", -1, "AA:BB:CC:DD:EE:FF", "192.168.1.10"});
    hw.battery = {true, "DELL 6HY5932", "SANYO", 92, "Full", 46.0, 20.6, 44.7};
    hw.displays.push_back({"eDP-1", 1366, 768, 60.0});

    DeviceDynamicInfo dyn;
    dyn.cpuPercent = 24.0;
    dyn.cpuFreqMHz = 1420.0;
    dyn.cpuTempC = 49.5;
    dyn.memTotalMB = 4096.0;
    dyn.memUsedMB = 2048.0;
    dyn.memAvailableMB = 2048.0;
    dyn.memPercent = 50.0;
    dyn.uptimeSeconds = 3661;
    dyn.batteryPercent = 92;
    dyn.batteryStatus = "Full";

    DeviceInfoPage page;
    page.resize(900, 620);
    page.setHardwareInfo(hw);
    page.updateDynamicInfo(dyn);
    page.show();
    QTest::qWait(10);

    QCOMPARE(page.activeSubView(), 0);
    QCOMPARE(page.hardwareSummaryTitle(), QString("Dell Inc. Inspiron 3542"));
    QVERIFY(!page.grab().isNull());

    // Switch to Side 2 (All Specs)
    page.setActiveSubView(1);
    QCOMPARE(page.activeSubView(), 1);
    QTest::qWait(10);
    QVERIFY(!page.grab().isNull());

    // Light theme render check
    page.setDarkMode(false);
    QVERIFY(!page.grab().isNull());
    page.setActiveSubView(0);
    QVERIFY(!page.grab().isNull());

    const QString summary = DeviceProbe::buildPlainTextSummary(hw, dyn);
    QVERIFY(summary.contains("Inspiron 3542"));
    QVERIFY(summary.contains("1 of 2 used"));
    QVERIFY(summary.contains("NVIDIA GeForce 820M"));

    // Verify dynamic semantic capacity colors (Mint Green -> Yellow -> Tangerine -> Coral Red)
    QCOMPARE(DeviceColors::usageColor(15.0, true), DeviceColors::mintGreen(true));
    QCOMPARE(DeviceColors::usageColor(45.0, true), DeviceColors::sunflowerYellow(true));
    QCOMPARE(DeviceColors::usageColor(72.0, true), DeviceColors::tangerineOrange(true));
    QCOMPARE(DeviceColors::usageColor(95.0, true), DeviceColors::coralRed(true));

    // Verify charging shimmer gauge state & rendering
    RingGaugeWidget chargeGauge;
    chargeGauge.setAccentColor(DeviceColors::mintGreen(true));
    chargeGauge.setValue(68.0, "68%", "Charging");
    chargeGauge.setCharging(true);
    QVERIFY(chargeGauge.isCharging());
    chargeGauge.show();
    QTest::qWait(90);
    QVERIFY(!chargeGauge.grab().isNull());
    chargeGauge.setCharging(false);
    QVERIFY(!chargeGauge.isCharging());
}

void TaskManagerTests::testMainWindowHeadless() {
    MainWindow win;
    win.show();
    QTRY_VERIFY_WITH_TIMEOUT(win.processRowCount() > 0, 1000);
    QCOMPARE(win.activeTab(), 0);

    // Switch through all tabs and ensure tables populate
    win.setActiveTab(1); // Performance
    QCOMPARE(win.activeTab(), 1);
    auto *perfList = win.findChild<QListWidget *>("PerfList");
    QVERIFY(perfList != nullptr);
    for (int dev = 0; dev < perfList->count(); ++dev) {
        perfList->setCurrentRow(dev);
        QTest::qWait(10);
    }

    win.setActiveTab(2); // Users
    QCOMPARE(win.activeTab(), 2);
    QVERIFY(win.usersRowCount() > 0);

    win.setActiveTab(3); // Details
    QCOMPARE(win.activeTab(), 3);
    QVERIFY(win.detailsRowCount() > 0);

    win.setActiveTab(4); // Settings
    QCOMPARE(win.activeTab(), 4);

    win.setActiveTab(5); // Device Info (last)
    QCOMPARE(win.activeTab(), 5);
    QVERIFY(win.deviceInfoPage() != nullptr);
    QCOMPARE(win.deviceInfoPage()->activeSubView(), 0);
    for (QPushButton *btn : win.findChildren<QPushButton *>()) {
        if (btn->text() == "Run new task" || btn->text() == "End task" ||
            btn->text() == "Pause" || btn->text() == "Resume") {
            QVERIFY(!btn->isVisible());
        }
    }
    win.deviceInfoPage()->setActiveSubView(1);
    QCOMPARE(win.deviceInfoPage()->activeSubView(), 1);
    win.deviceInfoPage()->setActiveSubView(0);

    // Search filtering on Processes tab
    win.setActiveTab(0);
    auto *search = win.findChild<QLineEdit *>("SearchBox");
    QVERIFY(search != nullptr);
    const int initialRows = win.processRowCount();
    search->setText("__definitely_no_such_process_name__");
    QCOMPARE(win.processRowCount(), 0);
    search->clear();
    QCOMPARE(win.processRowCount(), initialRows);

    // Theme switching and render check
    win.setDarkModeEnabled(false);
    QVERIFY(!win.grab().isNull());
    win.setDarkModeEnabled(true);
    QVERIFY(!win.grab().isNull());
}

void TaskManagerTests::testDetailsAndProcessesResponsivenessBenchmark() {
    MainWindow win;
    win.show();
    QTRY_VERIFY_WITH_TIMEOUT(win.processRowCount() > 0, 1000);

    // Pause background worker so synthetic 500-process load is deterministic.
    win.onTogglePause();

    // Benchmark Details tab with 500 realistic Firefox-heavy processes over 10 ticks
    win.setActiveTab(3);
    win.applySnapshot(makeSyntheticSnapshot(500, 0));
    QCoreApplication::processEvents();
    QCOMPARE(win.detailsRowCount(), 500);

    QElapsedTimer timer;
    timer.start();
    for (int tick = 1; tick <= 10; ++tick) {
        win.applySnapshot(makeSyntheticSnapshot(500, tick, (tick % 3 == 0) ? 45 : 0));
        QCoreApplication::processEvents();
    }
    const qint64 detailsMs = timer.elapsed();
    qInfo() << "Details tab 500-process benchmark (10 ticks):" << detailsMs << "ms ("
            << (detailsMs / 10.0) << "ms/tick)";
    QVERIFY2(detailsMs < 1000, qPrintable(QString("Details tab too slow: %1 ms").arg(detailsMs)));

    // Benchmark Processes tab with 500 processes over 10 ticks
    win.setActiveTab(0);
    win.applySnapshot(makeSyntheticSnapshot(500, 0));
    QCoreApplication::processEvents();
    QCOMPARE(win.processRowCount(), 500);

    timer.restart();
    for (int tick = 1; tick <= 10; ++tick) {
        win.applySnapshot(makeSyntheticSnapshot(500, tick, (tick % 3 == 0) ? 45 : 0));
        QCoreApplication::processEvents();
    }
    const qint64 procMs = timer.elapsed();
    qInfo() << "Processes tab 500-process benchmark (10 ticks):" << procMs << "ms ("
            << (procMs / 10.0) << "ms/tick)";
    QVERIFY2(procMs < 1000, qPrintable(QString("Processes tab too slow: %1 ms").arg(procMs)));
}

QTEST_MAIN(TaskManagerTests)
#include "test_app.moc"
