#include "device_info_page.h"

#include <QApplication>
#include <QClipboard>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace {

void clearLayout(QLayout *lay) {
    if (!lay) return;
    while (QLayoutItem *item = lay->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->deleteLater();
        }
        if (QLayout *sub = item->layout()) {
            clearLayout(sub);
        }
        delete item;
    }
}

QLabel *makeCardHeaderLabel(const QString &text, QWidget *parent) {
    auto *lbl = new QLabel(text, parent);
    lbl->setObjectName(QStringLiteral("WidgetCardHeader"));
    return lbl;
}

} // namespace

DeviceInfoPage::DeviceInfoPage(QWidget *parent) : QWidget(parent) {
    auto *rootLay = new QVBoxLayout(this);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(10);

    // Top Header Bar with iOS-style Segmented Switch (Widgets <-> All Specs)
    auto *headerRow = new QHBoxLayout();
    headerRow->setSpacing(10);

    auto *titleCol = new QVBoxLayout();
    titleCol->setSpacing(1);
    m_deviceTitleLbl = new QLabel(QStringLiteral("Detecting hardware..."), this);
    m_deviceTitleLbl->setObjectName(QStringLiteral("DeviceHeroTitle"));
    m_deviceSubLbl = new QLabel(QStringLiteral("Probing system, memory, drives, and graphics"), this);
    m_deviceSubLbl->setObjectName(QStringLiteral("PerfSubTitle"));
    titleCol->addWidget(m_deviceTitleLbl);
    titleCol->addWidget(m_deviceSubLbl);
    headerRow->addLayout(titleCol, 1);

    m_refreshBtn = new QPushButton(QStringLiteral("Refresh"), this);
    m_refreshBtn->setObjectName(QStringLiteral("CmdButton"));
    m_refreshBtn->setCursor(Qt::PointingHandCursor);
    connect(m_refreshBtn, &QPushButton::clicked, this, &DeviceInfoPage::refreshRequested);
    headerRow->addWidget(m_refreshBtn);

    auto *segFrame = new QFrame(this);
    segFrame->setObjectName(QStringLiteral("SegmentedSwitch"));
    auto *segLay = new QHBoxLayout(segFrame);
    segLay->setContentsMargins(3, 3, 3, 3);
    segLay->setSpacing(3);

    m_side1Btn = new QPushButton(QStringLiteral("Widgets"), segFrame);
    m_side1Btn->setObjectName(QStringLiteral("SegmentBtn"));
    m_side1Btn->setCheckable(true);
    m_side1Btn->setChecked(true);
    m_side1Btn->setCursor(Qt::PointingHandCursor);

    m_side2Btn = new QPushButton(QStringLiteral("All Specs"), segFrame);
    m_side2Btn->setObjectName(QStringLiteral("SegmentBtn"));
    m_side2Btn->setCheckable(true);
    m_side2Btn->setChecked(false);
    m_side2Btn->setCursor(Qt::PointingHandCursor);

    connect(m_side1Btn, &QPushButton::clicked, this, [this]() { setActiveSubView(0); });
    connect(m_side2Btn, &QPushButton::clicked, this, [this]() { setActiveSubView(1); });

    segLay->addWidget(m_side1Btn);
    segLay->addWidget(m_side2Btn);
    headerRow->addWidget(segFrame);
    rootLay->addLayout(headerRow);

    m_sideStack = new QStackedWidget(this);
    m_sideStack->addWidget(buildWidgetsSide());
    m_sideStack->addWidget(buildSpecsSide());
    rootLay->addWidget(m_sideStack, 1);

    updateAccentColors();
}

QWidget *DeviceInfoPage::buildWidgetsSide() {
    // Non-scrolling single-screen iOS Bento Squircle Grid
    auto *container = new QWidget(this);
    auto *grid = new QGridLayout(container);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(10);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    grid->setRowStretch(0, 10);
    grid->setRowStretch(1, 13);
    grid->setRowStretch(2, 11);

    // 1. System & Identity Squircle (Row 0, Col 0-1)
    m_sysCard = new SquircleWidget(container);
    m_squircles.push_back(m_sysCard);
    {
        auto *lay = new QVBoxLayout(m_sysCard);
        lay->setContentsMargins(14, 11, 14, 11);
        lay->setSpacing(5);

        auto *topRow = new QHBoxLayout();
        topRow->addWidget(makeCardHeaderLabel(QStringLiteral("SYSTEM & PLATFORM"), m_sysCard));
        topRow->addStretch(1);
        m_sysOsBadge = new QLabel(QStringLiteral("Linux"), m_sysCard);
        m_sysOsBadge->setObjectName(QStringLiteral("PillBadge"));
        topRow->addWidget(m_sysOsBadge);
        lay->addLayout(topRow);

        m_sysHeroTitle = new QLabel(QStringLiteral("Detecting device..."), m_sysCard);
        m_sysHeroTitle->setObjectName(QStringLiteral("SquircleBigTitle"));
        lay->addWidget(m_sysHeroTitle);

        m_sysDetailsLbl = new QLabel(QString(), m_sysCard);
        m_sysDetailsLbl->setObjectName(QStringLiteral("SquircleMeta"));
        m_sysDetailsLbl->setWordWrap(true);
        lay->addWidget(m_sysDetailsLbl, 1);
    }
    grid->addWidget(m_sysCard, 0, 0, 1, 2);

    // 2. Processor Squircle + Live Ring Gauge (Row 0, Col 2)
    m_cpuCard = new SquircleWidget(container);
    m_squircles.push_back(m_cpuCard);
    {
        auto *lay = new QVBoxLayout(m_cpuCard);
        lay->setContentsMargins(14, 11, 14, 11);
        lay->setSpacing(5);

        auto *topRow = new QHBoxLayout();
        topRow->addWidget(makeCardHeaderLabel(QStringLiteral("PROCESSOR"), m_cpuCard));
        topRow->addStretch(1);
        m_cpuTempBadge = new QLabel(QStringLiteral("CPU"), m_cpuCard);
        m_cpuTempBadge->setObjectName(QStringLiteral("PillBadge"));
        topRow->addWidget(m_cpuTempBadge);
        lay->addLayout(topRow);

        auto *bodyRow = new QHBoxLayout();
        bodyRow->setSpacing(10);
        m_cpuGauge = new RingGaugeWidget(m_cpuCard);
        bodyRow->addWidget(m_cpuGauge, 0, Qt::AlignVCenter);

        auto *infoCol = new QVBoxLayout();
        infoCol->setSpacing(2);
        m_cpuModelLbl = new QLabel(QStringLiteral("-"), m_cpuCard);
        m_cpuModelLbl->setObjectName(QStringLiteral("SquircleSubTitle"));
        m_cpuModelLbl->setWordWrap(true);
        m_cpuMetaLbl = new QLabel(QStringLiteral("-"), m_cpuCard);
        m_cpuMetaLbl->setObjectName(QStringLiteral("SquircleMeta"));
        m_cpuMetaLbl->setWordWrap(true);
        infoCol->addWidget(m_cpuModelLbl);
        infoCol->addWidget(m_cpuMetaLbl);
        infoCol->addStretch(1);
        bodyRow->addLayout(infoCol, 1);

        lay->addLayout(bodyRow, 1);
    }
    grid->addWidget(m_cpuCard, 0, 2, 1, 1);

    // 3. Memory & RAM Slots Squircle (Row 1, Col 0)
    m_ramCard = new SquircleWidget(container);
    m_squircles.push_back(m_ramCard);
    {
        auto *lay = new QVBoxLayout(m_ramCard);
        lay->setContentsMargins(14, 11, 14, 11);
        lay->setSpacing(6);

        auto *topRow = new QHBoxLayout();
        topRow->addWidget(makeCardHeaderLabel(QStringLiteral("MEMORY & SLOTS"), m_ramCard));
        topRow->addStretch(1);
        m_ramSlotsBadge = new QLabel(QStringLiteral("RAM"), m_ramCard);
        m_ramSlotsBadge->setObjectName(QStringLiteral("PillBadge"));
        topRow->addWidget(m_ramSlotsBadge);
        lay->addLayout(topRow);

        auto *gaugeRow = new QHBoxLayout();
        gaugeRow->setSpacing(10);
        m_ramGauge = new RingGaugeWidget(m_ramCard);
        gaugeRow->addWidget(m_ramGauge, 0, Qt::AlignVCenter);

        m_ramTotalLbl = new QLabel(QStringLiteral("-"), m_ramCard);
        m_ramTotalLbl->setObjectName(QStringLiteral("SquircleMeta"));
        m_ramTotalLbl->setWordWrap(true);
        gaugeRow->addWidget(m_ramTotalLbl, 1, Qt::AlignVCenter);
        lay->addLayout(gaugeRow);

        m_ramSlotsVisual = new RamSlotsVisualWidget(m_ramCard);
        lay->addWidget(m_ramSlotsVisual);

        m_scanSlotsBtn = new QPushButton(QStringLiteral("Scan RAM Slots (Admin)"), m_ramCard);
        m_scanSlotsBtn->setObjectName(QStringLiteral("SmallPillBtn"));
        m_scanSlotsBtn->setCursor(Qt::PointingHandCursor);
        connect(m_scanSlotsBtn, &QPushButton::clicked, this, &DeviceInfoPage::onScanRamSlotsClicked);
        lay->addWidget(m_scanSlotsBtn);
    }
    grid->addWidget(m_ramCard, 1, 0, 1, 1);

    // 4. Storage Drives & Capacity Graph Squircle (Row 1, Col 1-2)
    m_storageCard = new SquircleWidget(container);
    m_squircles.push_back(m_storageCard);
    {
        auto *lay = new QVBoxLayout(m_storageCard);
        lay->setContentsMargins(14, 11, 14, 11);
        lay->setSpacing(6);
        lay->addWidget(makeCardHeaderLabel(QStringLiteral("STORAGE (SSD / HDD)"), m_storageCard));

        m_storageBodyLay = new QVBoxLayout();
        m_storageBodyLay->setSpacing(6);
        lay->addLayout(m_storageBodyLay, 1);
    }
    grid->addWidget(m_storageCard, 1, 1, 1, 2);

    // 5. Graphics & Display Squircle (Row 2, Col 0)
    m_gpuCard = new SquircleWidget(container);
    m_squircles.push_back(m_gpuCard);
    {
        auto *lay = new QVBoxLayout(m_gpuCard);
        lay->setContentsMargins(14, 11, 14, 11);
        lay->setSpacing(5);
        lay->addWidget(makeCardHeaderLabel(QStringLiteral("GRAPHICS & DISPLAY"), m_gpuCard));
        m_gpuBodyLay = new QVBoxLayout();
        m_gpuBodyLay->setSpacing(5);
        lay->addLayout(m_gpuBodyLay, 1);
    }
    grid->addWidget(m_gpuCard, 2, 0, 1, 1);

    // 6. Network Hardware Squircle (Row 2, Col 1)
    m_netCard = new SquircleWidget(container);
    m_squircles.push_back(m_netCard);
    {
        auto *lay = new QVBoxLayout(m_netCard);
        lay->setContentsMargins(14, 11, 14, 11);
        lay->setSpacing(5);
        lay->addWidget(makeCardHeaderLabel(QStringLiteral("NETWORK ADAPTERS"), m_netCard));
        m_netBodyLay = new QVBoxLayout();
        m_netBodyLay->setSpacing(5);
        lay->addLayout(m_netBodyLay, 1);
    }
    grid->addWidget(m_netCard, 2, 1, 1, 1);

    // 7. Battery / Power Squircle (Row 2, Col 2)
    m_powerCard = new SquircleWidget(container);
    m_squircles.push_back(m_powerCard);
    {
        auto *lay = new QVBoxLayout(m_powerCard);
        lay->setContentsMargins(14, 11, 14, 11);
        lay->setSpacing(5);

        m_powerCardTitle = makeCardHeaderLabel(QStringLiteral("POWER & BATTERY"), m_powerCard);
        lay->addWidget(m_powerCardTitle);

        auto *bodyRow = new QHBoxLayout();
        bodyRow->setSpacing(10);
        m_powerGauge = new RingGaugeWidget(m_powerCard);
        bodyRow->addWidget(m_powerGauge, 0, Qt::AlignVCenter);

        auto *textCol = new QVBoxLayout();
        textCol->setSpacing(3);
        m_powerTitleLbl = new QLabel(QStringLiteral("-"), m_powerCard);
        m_powerTitleLbl->setObjectName(QStringLiteral("SquircleSubTitle"));
        m_powerTitleLbl->setWordWrap(true);
        m_powerDetailsLbl = new QLabel(QStringLiteral("-"), m_powerCard);
        m_powerDetailsLbl->setObjectName(QStringLiteral("SquircleMeta"));
        m_powerDetailsLbl->setWordWrap(true);
        textCol->addWidget(m_powerTitleLbl);
        textCol->addWidget(m_powerDetailsLbl);
        textCol->addStretch(1);
        bodyRow->addLayout(textCol, 1);
        lay->addLayout(bodyRow, 1);
    }
    grid->addWidget(m_powerCard, 2, 2, 1, 1);

    return container;
}

QWidget *DeviceInfoPage::buildSpecsSide() {
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setObjectName(QStringLiteral("DeviceScroll"));

    auto *container = new QWidget(scroll);
    container->setObjectName(QStringLiteral("DeviceScrollBody"));
    auto *lay = new QVBoxLayout(container);
    lay->setContentsMargins(2, 2, 6, 8);
    lay->setSpacing(12);

    auto *bar = new QHBoxLayout();
    auto *hint = new QLabel(QStringLiteral("Complete Hardware & System Specifications"), container);
    hint->setObjectName(QStringLiteral("SquircleSubTitle"));
    bar->addWidget(hint);
    bar->addStretch(1);

    m_specsScanSlotsBtn = new QPushButton(QStringLiteral("Scan RAM Slots (Admin)"), container);
    m_specsScanSlotsBtn->setObjectName(QStringLiteral("CmdButton"));
    m_specsScanSlotsBtn->setCursor(Qt::PointingHandCursor);
    connect(m_specsScanSlotsBtn, &QPushButton::clicked, this, &DeviceInfoPage::onScanRamSlotsClicked);
    bar->addWidget(m_specsScanSlotsBtn);

    m_copySpecsBtn = new QPushButton(QStringLiteral("Copy all specs"), container);
    m_copySpecsBtn->setObjectName(QStringLiteral("AccentButton"));
    m_copySpecsBtn->setCursor(Qt::PointingHandCursor);
    connect(m_copySpecsBtn, &QPushButton::clicked, this, [this]() {
        QApplication::clipboard()->setText(DeviceProbe::buildPlainTextSummary(m_hw, m_dyn));
        m_copySpecsBtn->setText(QStringLiteral("Copied!"));
        QTimer::singleShot(1400, this, [this]() {
            if (m_copySpecsBtn) m_copySpecsBtn->setText(QStringLiteral("Copy all specs"));
        });
    });
    bar->addWidget(m_copySpecsBtn);
    lay->addLayout(bar);

    m_specsBodyLay = new QVBoxLayout();
    m_specsBodyLay->setSpacing(12);
    lay->addLayout(m_specsBodyLay);
    lay->addStretch(1);

    scroll->setWidget(container);
    return scroll;
}

void DeviceInfoPage::updateAccentColors() {
    if (m_sysCard) m_sysCard->setAccentColor(DeviceColors::royalBlue(m_darkMode));
    if (m_cpuCard) m_cpuCard->setAccentColor(DeviceColors::skyBlue(m_darkMode));
    if (m_ramCard) m_ramCard->setAccentColor(DeviceColors::lilacViolet(m_darkMode));
    if (m_storageCard) m_storageCard->setAccentColor(DeviceColors::mintGreen(m_darkMode));
    if (m_gpuCard) m_gpuCard->setAccentColor(DeviceColors::lilacViolet(m_darkMode));
    if (m_netCard) m_netCard->setAccentColor(DeviceColors::skyBlue(m_darkMode));
    if (m_powerCard) m_powerCard->setAccentColor(DeviceColors::mintGreen(m_darkMode));

    if (m_ramSlotsVisual) m_ramSlotsVisual->setAccentColor(DeviceColors::royalBlue(m_darkMode));
}

void DeviceInfoPage::setDarkMode(bool dark) {
    m_darkMode = dark;
    for (SquircleWidget *sq : m_squircles) {
        if (sq) sq->setDarkMode(dark);
    }
    if (m_cpuGauge) m_cpuGauge->setDarkMode(dark);
    if (m_ramGauge) m_ramGauge->setDarkMode(dark);
    if (m_powerGauge) m_powerGauge->setDarkMode(dark);
    if (m_ramSlotsVisual) m_ramSlotsVisual->setDarkMode(dark);
    updateAccentColors();
    if (m_hasHw) {
        rebuildDynamicWidgetSections();
        rebuildSpecsSheet();
    }
    if (m_hasHw || m_hasDyn) {
        refreshDynamicLabels();
    }
}

void DeviceInfoPage::setActiveSubView(int index) {
    const int clamped = (index == 1) ? 1 : 0;
    if (m_sideStack) m_sideStack->setCurrentIndex(clamped);
    if (m_side1Btn) m_side1Btn->setChecked(clamped == 0);
    if (m_side2Btn) m_side2Btn->setChecked(clamped == 1);
}

int DeviceInfoPage::activeSubView() const {
    return m_sideStack ? m_sideStack->currentIndex() : 0;
}

QString DeviceInfoPage::hardwareSummaryTitle() const {
    return m_deviceTitleLbl ? m_deviceTitleLbl->text() : QString();
}

void DeviceInfoPage::setHardwareInfo(const DeviceHardwareInfo &hw) {
    m_hw = hw;
    if (m_hw.displays.isEmpty()) {
        m_hw.displays = DeviceProbe::probeDisplays();
    }
    m_hasHw = true;

    const QString fullModel = (m_hw.vendor + QLatin1Char(' ') + m_hw.model).trimmed();
    m_deviceTitleLbl->setText(fullModel.isEmpty() ? m_hw.hostname : fullModel);
    m_deviceSubLbl->setText(QStringLiteral("%1  •  Kernel %2  •  %3")
                                .arg(m_hw.osName, m_hw.kernelVersion, m_hw.arch));

    rebuildDynamicWidgetSections();
    rebuildSpecsSheet();
    refreshDynamicLabels();
}

void DeviceInfoPage::updateDynamicInfo(const DeviceDynamicInfo &dyn) {
    m_dyn = dyn;
    m_hasDyn = true;
    refreshDynamicLabels();
}

void DeviceInfoPage::rebuildDynamicWidgetSections() {
    if (!m_hasHw) return;

    const QString fullModel = (m_hw.vendor + QLatin1Char(' ') + m_hw.model).trimmed();
    m_sysHeroTitle->setText(fullModel.isEmpty() ? m_hw.hostname : fullModel);
    m_sysOsBadge->setText(m_hw.osName.isEmpty() ? QStringLiteral("Linux") : m_hw.osName);

    m_cpuModelLbl->setText(m_hw.cpuModel.isEmpty() ? QStringLiteral("Linux Processor") : m_hw.cpuModel);

    // RAM slots
    if (m_hw.ramSlotStatus == RamSlotProbeStatus::Detected) {
        QString badge = QString("%1 / %2 Slots").arg(m_hw.ramUsedSlots).arg(m_hw.ramTotalSlots);
        if (!m_hw.ramTypeSummary.isEmpty()) {
            badge += QStringLiteral(" • ") + m_hw.ramTypeSummary.split(QStringLiteral(" • ")).first();
        }
        m_ramSlotsBadge->setText(badge);
        m_scanSlotsBtn->setVisible(false);
        m_specsScanSlotsBtn->setVisible(false);
    } else {
        m_ramSlotsBadge->setText(QStringLiteral("Slots: Scan Needed"));
        m_scanSlotsBtn->setVisible(true);
        m_specsScanSlotsBtn->setVisible(true);
    }
    m_ramSlotsVisual->setSlots(m_hw.ramSlotStatus, m_hw.ramSlots);

    // Storage card with capacity-based iOS semantic colors (Green -> Yellow -> Orange -> Coral Red)
    clearLayout(m_storageBodyLay);
    m_storageBars.clear();

    if (!m_hw.drives.isEmpty()) {
        auto *drivesRow = new QHBoxLayout();
        drivesRow->setSpacing(6);
        for (const auto &d : m_hw.drives) {
            auto *chip = new QFrame(m_storageCard);
            chip->setObjectName(QStringLiteral("SubChip"));
            auto *cLay = new QHBoxLayout(chip);
            cLay->setContentsMargins(8, 4, 8, 4);
            cLay->setSpacing(6);

            auto *typePill = new QLabel(d.mediaType, chip);
            typePill->setObjectName(d.rotational ? QStringLiteral("HddBadge") : QStringLiteral("SsdBadge"));
            cLay->addWidget(typePill);

            auto *lbl = new QLabel(
                QStringLiteral("%1 • %2 (%3)")
                    .arg(d.model, DeviceProbe::formatBytesGB(d.sizeBytes), d.transport),
                chip);
            lbl->setObjectName(QStringLiteral("SquircleMetaStrong"));
            cLay->addWidget(lbl);
            drivesRow->addWidget(chip);
        }
        drivesRow->addStretch(1);
        m_storageBodyLay->addLayout(drivesRow);
    }

    const int maxVolBars = 2;
    int shown = 0;
    for (const auto &v : m_hw.volumes) {
        if (shown >= maxVolBars) break;
        auto *bar = new CapacityBarGraphWidget(m_storageCard);
        bar->setDarkMode(m_darkMode);
        const double pct = (v.totalBytes > 0) ? (100.0 * v.usedBytes / static_cast<double>(v.totalBytes)) : 0.0;
        bar->setAccentColor(DeviceColors::usageColor(pct, m_darkMode, false));

        const QString title = QStringLiteral("%1 (%2)").arg(v.mountPoint, v.fsType);
        const QString right = QStringLiteral("%1 / %2 used")
                                  .arg(DeviceProbe::formatBytesGB(v.usedBytes),
                                       DeviceProbe::formatBytesGB(v.totalBytes));
        const QString foot = QStringLiteral("Used %1  •  Free %2  (%3%)")
                                 .arg(DeviceProbe::formatBytesGB(v.usedBytes),
                                      DeviceProbe::formatBytesGB(v.freeBytes))
                                 .arg(pct, 0, 'f', 0);
        bar->setData(title, right, v.usedBytes, v.totalBytes, foot);
        m_storageBodyLay->addWidget(bar);
        m_storageBars.push_back(bar);
        ++shown;
    }
    if (m_hw.volumes.size() > maxVolBars) {
        auto *more = new QLabel(QStringLiteral("+%1 more volume(s) in All Specs").arg(m_hw.volumes.size() - maxVolBars), m_storageCard);
        more->setObjectName(QStringLiteral("SquircleMeta"));
        m_storageBodyLay->addWidget(more);
    }
    m_storageBodyLay->addStretch(1);

    // GPU & Display card (compact single-screen fit)
    clearLayout(m_gpuBodyLay);
    if (m_hw.gpus.isEmpty()) {
        auto *lbl = new QLabel(QStringLiteral("No PCI graphics adapter detected"), m_gpuCard);
        lbl->setObjectName(QStringLiteral("SquircleMeta"));
        m_gpuBodyLay->addWidget(lbl);
    } else {
        const int maxGpus = 2;
        for (int i = 0; i < std::min(maxGpus, m_hw.gpus.size()); ++i) {
            const auto &g = m_hw.gpus[i];
            auto *row = new QFrame(m_gpuCard);
            row->setObjectName(QStringLiteral("SubChip"));
            auto *rLay = new QVBoxLayout(row);
            rLay->setContentsMargins(8, 5, 8, 5);
            rLay->setSpacing(1);

            auto *nameLbl = new QLabel(g.name, row);
            nameLbl->setObjectName(QStringLiteral("SquircleMetaStrong"));
            nameLbl->setWordWrap(true);
            rLay->addWidget(nameLbl);

            QString sub = QStringLiteral("Driver: %1").arg(g.driver);
            if (g.vramMB > 0) sub += QStringLiteral(" • VRAM %1").arg(DeviceProbe::formatMemoryMB(g.vramMB));
            auto *subLbl = new QLabel(sub, row);
            subLbl->setObjectName(QStringLiteral("SquircleMeta"));
            rLay->addWidget(subLbl);
            m_gpuBodyLay->addWidget(row);
        }
    }
    if (!m_hw.displays.isEmpty()) {
        const auto &d = m_hw.displays.first();
        auto *dispLbl = new QLabel(
            QStringLiteral("Display: %1×%2 @ %3 Hz")
                .arg(d.width)
                .arg(d.height)
                .arg(d.refreshHz, 0, 'f', 0),
            m_gpuCard);
        dispLbl->setObjectName(QStringLiteral("SquircleMeta"));
        m_gpuBodyLay->addWidget(dispLbl);
    }
    m_gpuBodyLay->addStretch(1);

    // Network card
    clearLayout(m_netBodyLay);
    if (m_hw.networkAdapters.isEmpty()) {
        auto *lbl = new QLabel(QStringLiteral("No physical network adapters detected"), m_netCard);
        lbl->setObjectName(QStringLiteral("SquircleMeta"));
        m_netBodyLay->addWidget(lbl);
    } else {
        const int maxNets = 2;
        for (int i = 0; i < std::min(maxNets, m_hw.networkAdapters.size()); ++i) {
            const auto &n = m_hw.networkAdapters[i];
            auto *row = new QFrame(m_netCard);
            row->setObjectName(QStringLiteral("SubChip"));
            auto *rLay = new QVBoxLayout(row);
            rLay->setContentsMargins(8, 5, 8, 5);
            rLay->setSpacing(1);

            auto *hdr = new QLabel(QStringLiteral("%1 (%2) • %3").arg(n.iface, n.kind, n.state.toUpper()), row);
            hdr->setObjectName(QStringLiteral("SquircleMetaStrong"));
            rLay->addWidget(hdr);

            QString detail = n.model;
            if (!n.ipv4.isEmpty()) detail += QStringLiteral(" • ") + n.ipv4;
            else if (!n.mac.isEmpty()) detail += QStringLiteral(" • ") + n.mac;
            auto *detLbl = new QLabel(detail, row);
            detLbl->setObjectName(QStringLiteral("SquircleMeta"));
            detLbl->setWordWrap(true);
            rLay->addWidget(detLbl);
            m_netBodyLay->addWidget(row);
        }
    }
    m_netBodyLay->addStretch(1);

    // Power / Battery card
    if (m_hw.battery.present) {
        m_powerCardTitle->setText(QStringLiteral("POWER & BATTERY"));
        m_powerGauge->setVisible(true);
        m_powerTitleLbl->setText(
            QStringLiteral("%1 %2").arg(m_hw.battery.manufacturer, m_hw.battery.model).trimmed());
    } else {
        m_powerCardTitle->setText(QStringLiteral("FIRMWARE & HOST"));
        m_powerGauge->setVisible(false);
        m_powerTitleLbl->setText(QStringLiteral("AC Desktop / No Battery"));
        m_powerDetailsLbl->setText(
            QStringLiteral("Board: %1 %2\nBIOS: %3 (%4)")
                .arg(m_hw.boardVendor, m_hw.boardName, m_hw.biosVersion, m_hw.biosDate));
    }
}

QWidget *DeviceInfoPage::createSpecGroupCard(const QString &title, const QColor &accent,
                                              const QVector<QPair<QString, QString>> &rows) {
    auto *card = new SquircleWidget(this);
    card->setDarkMode(m_darkMode);
    card->setAccentColor(accent);
    card->setCornerRadius(18.0);

    auto *lay = new QVBoxLayout(card);
    lay->setContentsMargins(16, 12, 16, 12);
    lay->setSpacing(6);
    lay->addWidget(makeCardHeaderLabel(title, card));

    auto *grid = new QGridLayout();
    grid->setHorizontalSpacing(18);
    grid->setVerticalSpacing(5);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 2);

    for (int i = 0; i < rows.size(); ++i) {
        auto *k = new QLabel(rows[i].first, card);
        k->setObjectName(QStringLiteral("SpecKey"));
        auto *v = new QLabel(rows[i].second, card);
        v->setObjectName(QStringLiteral("SpecVal"));
        v->setWordWrap(true);
        v->setTextInteractionFlags(Qt::TextSelectableByMouse);
        grid->addWidget(k, i, 0, Qt::AlignTop);
        grid->addWidget(v, i, 1, Qt::AlignTop);
    }
    lay->addLayout(grid);
    return card;
}

void DeviceInfoPage::rebuildSpecsSheet() {
    if (!m_hasHw || !m_specsBodyLay) return;
    clearLayout(m_specsBodyLay);
    m_specLiveCpuVal = nullptr;
    m_specLiveRamVal = nullptr;
    m_specLiveUptimeVal = nullptr;
    m_specLiveBatVal = nullptr;

    // System & Motherboard
    {
        QVector<QPair<QString, QString>> rows;
        rows.push_back({QStringLiteral("Device Model"), (m_hw.vendor + " " + m_hw.model).trimmed()});
        rows.push_back({QStringLiteral("Hostname"), m_hw.hostname});
        rows.push_back({QStringLiteral("Motherboard"), (m_hw.boardVendor + " " + m_hw.boardName).trimmed()});
        rows.push_back({QStringLiteral("BIOS Version"), m_hw.biosVersion + (m_hw.biosDate.isEmpty() ? QString() : (" (" + m_hw.biosDate + ")"))});
        rows.push_back({QStringLiteral("Operating System"), m_hw.osName});
        rows.push_back({QStringLiteral("Kernel & Architecture"), m_hw.kernelVersion + " (" + m_hw.arch + ")"});
        rows.push_back({QStringLiteral("Uptime"), SystemMonitor::formatUptime(m_dyn.uptimeSeconds)});

        auto *card = createSpecGroupCard(QStringLiteral("SYSTEM & MOTHERBOARD"), DeviceColors::royalBlue(m_darkMode), rows);
        auto vals = card->findChildren<QLabel *>(QStringLiteral("SpecVal"));
        if (!vals.isEmpty()) m_specLiveUptimeVal = vals.last();
        m_specsBodyLay->addWidget(card);
    }

    // Processor
    {
        QVector<QPair<QString, QString>> rows;
        rows.push_back({QStringLiteral("Processor Model"), m_hw.cpuModel});
        rows.push_back({QStringLiteral("Physical Cores / Threads"),
                        QStringLiteral("%1 Cores / %2 Logical CPUs").arg(m_hw.physicalCores).arg(m_hw.logicalCores)});
        if (m_hw.cpuMaxFreqMHz > 0) {
            rows.push_back({QStringLiteral("Max Boost / Base Clock"), QString("%1 GHz").arg(m_hw.cpuMaxFreqMHz / 1000.0, 0, 'f', 2)});
        }
        if (!m_hw.cpuCache.isEmpty()) {
            rows.push_back({QStringLiteral("CPU Cache"), m_hw.cpuCache});
        }
        rows.push_back({QStringLiteral("Live Load / Clock / Temp"), QStringLiteral("-")});

        auto *card = createSpecGroupCard(QStringLiteral("PROCESSOR (CPU)"), DeviceColors::skyBlue(m_darkMode), rows);
        auto vals = card->findChildren<QLabel *>(QStringLiteral("SpecVal"));
        if (!vals.isEmpty()) m_specLiveCpuVal = vals.last();
        m_specsBodyLay->addWidget(card);
    }

    // Memory & Slots
    {
        QVector<QPair<QString, QString>> rows;
        rows.push_back({QStringLiteral("Installed RAM"), DeviceProbe::formatMemoryMB(m_hw.totalRamMB > 0 ? m_hw.totalRamMB : m_dyn.memTotalMB)});
        rows.push_back({QStringLiteral("Live Usage"), QStringLiteral("-")});
        if (m_hw.ramSlotStatus == RamSlotProbeStatus::Detected) {
            rows.push_back({QStringLiteral("RAM Slots Used"),
                            QStringLiteral("%1 of %2 slots populated").arg(m_hw.ramUsedSlots).arg(m_hw.ramTotalSlots)});
            if (!m_hw.ramTypeSummary.isEmpty()) {
                rows.push_back({QStringLiteral("Memory Type & Speed"), m_hw.ramTypeSummary});
            }
            if (!m_hw.ramMaxCapacity.isEmpty()) {
                rows.push_back({QStringLiteral("Max Supported Capacity"), m_hw.ramMaxCapacity});
            }
            for (const auto &s : m_hw.ramSlots) {
                QString desc = s.sizeText;
                if (s.populated) {
                    QStringList parts;
                    if (!s.formFactor.isEmpty()) parts << s.formFactor;
                    if (!s.type.isEmpty()) parts << s.type;
                    if (!s.speedText.isEmpty()) parts << s.speedText;
                    if (!s.manufacturer.isEmpty()) parts << s.manufacturer;
                    if (!parts.isEmpty()) desc += QStringLiteral("  (") + parts.join(QStringLiteral(" • ")) + QStringLiteral(")");
                }
                rows.push_back({QStringLiteral("Slot: ") + s.locator, desc});
            }
        } else {
            rows.push_back({QStringLiteral("RAM Slots"), QStringLiteral("Locked without root — click 'Scan RAM Slots (Admin)' above")});
        }

        auto *card = createSpecGroupCard(QStringLiteral("MEMORY (RAM) & SLOTS"), DeviceColors::lilacViolet(m_darkMode), rows);
        auto vals = card->findChildren<QLabel *>(QStringLiteral("SpecVal"));
        if (vals.size() >= 2) m_specLiveRamVal = vals[1];
        m_specsBodyLay->addWidget(card);
    }

    // Storage
    {
        QVector<QPair<QString, QString>> rows;
        for (const auto &d : m_hw.drives) {
            rows.push_back({
                QStringLiteral("Drive (%1)").arg(d.name),
                QStringLiteral("%1  •  %2  •  %3  (%4)")
                    .arg(d.model, d.mediaType, DeviceProbe::formatBytesGB(d.sizeBytes), d.transport)
            });
        }
        for (const auto &v : m_hw.volumes) {
            const double pct = (v.totalBytes > 0) ? (100.0 * v.usedBytes / static_cast<double>(v.totalBytes)) : 0.0;
            rows.push_back({
                QStringLiteral("Volume %1 (%2)").arg(v.mountPoint, v.fsType),
                QStringLiteral("%1 used of %2 (%3 free, %4%)")
                    .arg(DeviceProbe::formatBytesGB(v.usedBytes),
                         DeviceProbe::formatBytesGB(v.totalBytes),
                         DeviceProbe::formatBytesGB(v.freeBytes))
                    .arg(pct, 0, 'f', 0)
            });
        }
        if (rows.isEmpty()) rows.push_back({QStringLiteral("Storage"), QStringLiteral("No drives detected")});
        m_specsBodyLay->addWidget(createSpecGroupCard(QStringLiteral("STORAGE DRIVES & VOLUMES"), DeviceColors::mintGreen(m_darkMode), rows));
    }

    // Graphics & Displays
    {
        QVector<QPair<QString, QString>> rows;
        for (int i = 0; i < m_hw.gpus.size(); ++i) {
            const auto &g = m_hw.gpus[i];
            QString desc = g.name + QStringLiteral("  [driver: ") + g.driver + QStringLiteral("]");
            if (g.vramMB > 0) desc += QStringLiteral("  •  VRAM: ") + DeviceProbe::formatMemoryMB(g.vramMB);
            rows.push_back({QStringLiteral("GPU %1").arg(i + 1), desc});
        }
        for (const auto &d : m_hw.displays) {
            rows.push_back({QStringLiteral("Display (%1)").arg(d.name),
                            QStringLiteral("%1 × %2 @ %3 Hz").arg(d.width).arg(d.height).arg(d.refreshHz, 0, 'f', 0)});
        }
        if (rows.isEmpty()) rows.push_back({QStringLiteral("Graphics"), QStringLiteral("None detected")});
        m_specsBodyLay->addWidget(createSpecGroupCard(QStringLiteral("GRAPHICS & DISPLAYS"), DeviceColors::lilacViolet(m_darkMode), rows));
    }

    // Network
    {
        QVector<QPair<QString, QString>> rows;
        for (const auto &n : m_hw.networkAdapters) {
            QStringList info;
            info << n.model;
            info << (QStringLiteral("Status: ") + n.state);
            if (n.speedMbps > 0) info << QStringLiteral("%1 Mbps").arg(n.speedMbps);
            if (!n.ipv4.isEmpty()) info << (QStringLiteral("IP: ") + n.ipv4);
            if (!n.mac.isEmpty()) info << (QStringLiteral("MAC: ") + n.mac);
            rows.push_back({QStringLiteral("%1 (%2)").arg(n.iface, n.kind), info.join(QStringLiteral("  •  "))});
        }
        if (rows.isEmpty()) rows.push_back({QStringLiteral("Network"), QStringLiteral("No physical adapters detected")});
        m_specsBodyLay->addWidget(createSpecGroupCard(QStringLiteral("NETWORK ADAPTERS"), DeviceColors::skyBlue(m_darkMode), rows));
    }

    // Power & Battery
    if (m_hw.battery.present) {
        QVector<QPair<QString, QString>> rows;
        rows.push_back({QStringLiteral("Battery Model"), (m_hw.battery.manufacturer + " " + m_hw.battery.model).trimmed()});
        rows.push_back({QStringLiteral("Charge & Status"), QStringLiteral("%1% (%2)").arg(m_hw.battery.percent).arg(m_hw.battery.status)});
        if (m_hw.battery.healthPercent > 0) {
            QString healthStr = QStringLiteral("%1%").arg(m_hw.battery.healthPercent, 0, 'f', 0);
            if (m_hw.battery.fullWh > 0 && m_hw.battery.designWh > 0) {
                healthStr += QStringLiteral("  (%1 / %2 Wh)")
                                 .arg(m_hw.battery.fullWh, 0, 'f', 1)
                                 .arg(m_hw.battery.designWh, 0, 'f', 1);
            }
            rows.push_back({QStringLiteral("Battery Health"), healthStr});
        }
        auto *card = createSpecGroupCard(QStringLiteral("POWER & BATTERY"), DeviceColors::mintGreen(m_darkMode), rows);
        auto vals = card->findChildren<QLabel *>(QStringLiteral("SpecVal"));
        if (vals.size() >= 2) m_specLiveBatVal = vals[1];
        m_specsBodyLay->addWidget(card);
    }
}

void DeviceInfoPage::refreshDynamicLabels() {
    if (!m_hasHw && !m_hasDyn) return;

    if (m_hasHw) {
        m_sysDetailsLbl->setText(
            QStringLiteral("Host: %1  •  Arch: %2  •  Kernel: %3\nBoard: %4 %5  •  BIOS: %6 (%7)\nUp time: %8")
                .arg(m_hw.hostname, m_hw.arch, m_hw.kernelVersion, m_hw.boardVendor, m_hw.boardName,
                     m_hw.biosVersion, m_hw.biosDate,
                     SystemMonitor::formatUptime(m_dyn.uptimeSeconds)));
    }

    // CPU gauge with dynamic semantic color
    const QString clockStr = (m_dyn.cpuFreqMHz > 0.0)
        ? QString("%1 GHz").arg(m_dyn.cpuFreqMHz / 1000.0, 0, 'f', 2)
        : QStringLiteral("N/A");
    m_cpuGauge->setAccentColor(DeviceColors::usageColor(m_dyn.cpuPercent, m_darkMode, true));
    m_cpuGauge->setValue(m_dyn.cpuPercent,
                         QString("%1%").arg(m_dyn.cpuPercent, 0, 'f', 0),
                         QStringLiteral("Load"));
    m_cpuTempBadge->setText(m_dyn.cpuTempC > 0.0
                                ? QString("%1°C").arg(m_dyn.cpuTempC, 0, 'f', 0)
                                : clockStr);
    m_cpuMetaLbl->setText(
        QStringLiteral("%1 Cores / %2 Threads\nClock: %3 • Cache: %4")
            .arg(m_hw.physicalCores)
            .arg(m_hw.logicalCores)
            .arg(clockStr, m_hw.cpuCache.isEmpty() ? QStringLiteral("N/A") : m_hw.cpuCache));

    // RAM gauge with dynamic semantic color (Mint Green -> Yellow -> Tangerine -> Coral Red)
    const double totalRamMB = (m_dyn.memTotalMB > 0.0) ? m_dyn.memTotalMB : m_hw.totalRamMB;
    m_ramGauge->setAccentColor(DeviceColors::usageColor(m_dyn.memPercent, m_darkMode, false));
    m_ramGauge->setValue(m_dyn.memPercent,
                         QString("%1%").arg(m_dyn.memPercent, 0, 'f', 0),
                         QStringLiteral("Used"));
    QString ramDesc = QStringLiteral("%1 / %2 used\nAvail: %3\nSwap: %4 / %5")
                          .arg(DeviceProbe::formatMemoryMB(m_dyn.memUsedMB),
                               DeviceProbe::formatMemoryMB(totalRamMB),
                               DeviceProbe::formatMemoryMB(m_dyn.memAvailableMB),
                               DeviceProbe::formatMemoryMB(m_dyn.swapUsedMB),
                               DeviceProbe::formatMemoryMB(m_dyn.swapTotalMB));
    if (!m_hw.ramTypeSummary.isEmpty()) {
        ramDesc += QStringLiteral("\n") + m_hw.ramTypeSummary;
    }
    m_ramTotalLbl->setText(ramDesc);

    // Battery gauge with dynamic iOS battery color + animated charging shimmer
    if (m_hw.battery.present) {
        const int batPct = (m_dyn.batteryPercent >= 0) ? m_dyn.batteryPercent : m_hw.battery.percent;
        const QString batStatus = !m_dyn.batteryStatus.isEmpty() ? m_dyn.batteryStatus : m_hw.battery.status;
        const bool charging = (batStatus.compare(QLatin1String("Charging"), Qt::CaseInsensitive) == 0);
        m_powerGauge->setAccentColor(charging ? DeviceColors::mintGreen(m_darkMode)
                                              : DeviceColors::batteryColor(batPct, m_darkMode));
        m_powerGauge->setCharging(charging);
        m_powerGauge->setValue(batPct, QString("%1%").arg(batPct), batStatus);
        QString pDet = QStringLiteral("Status: %1").arg(batStatus);
        if (m_hw.battery.healthPercent > 0.0) {
            pDet += QStringLiteral("\nHealth: %1%").arg(m_hw.battery.healthPercent, 0, 'f', 0);
            if (m_hw.battery.fullWh > 0.0 && m_hw.battery.designWh > 0.0) {
                pDet += QStringLiteral("\n%1 / %2 Wh")
                            .arg(m_hw.battery.fullWh, 0, 'f', 1)
                            .arg(m_hw.battery.designWh, 0, 'f', 1);
            }
        }
        m_powerDetailsLbl->setText(pDet);
    }

    // Live fields on Side 2 Specs sheet
    if (m_specLiveUptimeVal) {
        m_specLiveUptimeVal->setText(SystemMonitor::formatUptime(m_dyn.uptimeSeconds));
    }
    if (m_specLiveCpuVal) {
        QString liveCpu = QString("%1%  •  %2").arg(m_dyn.cpuPercent, 0, 'f', 1).arg(clockStr);
        if (m_dyn.cpuTempC > 0.0) liveCpu += QString("  •  %1 °C").arg(m_dyn.cpuTempC, 0, 'f', 1);
        m_specLiveCpuVal->setText(liveCpu);
    }
    if (m_specLiveRamVal) {
        m_specLiveRamVal->setText(
            QStringLiteral("%1 used (%2%)  •  %3 available  •  Swap %4 / %5")
                .arg(DeviceProbe::formatMemoryMB(m_dyn.memUsedMB))
                .arg(m_dyn.memPercent, 0, 'f', 1)
                .arg(DeviceProbe::formatMemoryMB(m_dyn.memAvailableMB),
                     DeviceProbe::formatMemoryMB(m_dyn.swapUsedMB),
                     DeviceProbe::formatMemoryMB(m_dyn.swapTotalMB)));
    }
    if (m_specLiveBatVal && m_hw.battery.present) {
        const int batPct = (m_dyn.batteryPercent >= 0) ? m_dyn.batteryPercent : m_hw.battery.percent;
        const QString batStatus = !m_dyn.batteryStatus.isEmpty() ? m_dyn.batteryStatus : m_hw.battery.status;
        m_specLiveBatVal->setText(QStringLiteral("%1% (%2)").arg(batPct).arg(batStatus));
    }
}

void DeviceInfoPage::onScanRamSlotsClicked() {
    if (m_dmidecodeProc && m_dmidecodeProc->state() != QProcess::NotRunning) return;

    m_scanSlotsBtn->setEnabled(false);
    m_specsScanSlotsBtn->setEnabled(false);
    m_scanSlotsBtn->setText(QStringLiteral("Scanning..."));
    m_specsScanSlotsBtn->setText(QStringLiteral("Scanning..."));

    if (!m_dmidecodeProc) {
        m_dmidecodeProc = new QProcess(this);
        connect(m_dmidecodeProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this](int exitCode, QProcess::ExitStatus status) {
            m_scanSlotsBtn->setEnabled(true);
            m_specsScanSlotsBtn->setEnabled(true);
            m_scanSlotsBtn->setText(QStringLiteral("Scan RAM Slots (Admin)"));
            m_specsScanSlotsBtn->setText(QStringLiteral("Scan RAM Slots (Admin)"));

            if (status == QProcess::NormalExit && exitCode == 0) {
                const QString out = QString::fromUtf8(m_dmidecodeProc->readAllStandardOutput());
                if (DeviceProbe::parseDmidecodeMemory(out, m_hw)) {
                    rebuildDynamicWidgetSections();
                    rebuildSpecsSheet();
                    refreshDynamicLabels();
                    return;
                }
            }
            const QString err = QString::fromUtf8(m_dmidecodeProc->readAllStandardError()).trimmed();
            if (!err.isEmpty() && !err.contains(QStringLiteral("dismissed"), Qt::CaseInsensitive)) {
                QMessageBox::information(this, QStringLiteral("RAM Slot Scan"),
                                         QStringLiteral("Could not probe SMBIOS RAM slots:\n%1").arg(err));
            }
        });
    }

    m_dmidecodeProc->start(QStringLiteral("pkexec"), {QStringLiteral("dmidecode"), QStringLiteral("-t"), QStringLiteral("16,17")});
}
