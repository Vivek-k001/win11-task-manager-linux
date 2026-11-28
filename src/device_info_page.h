#pragma once

#include "device_info.h"
#include "device_widgets.h"

#include <QLabel>
#include <QPair>
#include <QProcess>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QWidget>

class DeviceInfoPage : public QWidget {
    Q_OBJECT
public:
    explicit DeviceInfoPage(QWidget *parent = nullptr);

    void setDarkMode(bool dark);
    void setHardwareInfo(const DeviceHardwareInfo &hw);
    void updateDynamicInfo(const DeviceDynamicInfo &dyn);

    void setActiveSubView(int index); // 0 = Widgets (Side 1), 1 = All Specs (Side 2)
    int activeSubView() const;
    QString hardwareSummaryTitle() const;

signals:
    void refreshRequested();

public slots:
    void onScanRamSlotsClicked();

private:
    QWidget *buildWidgetsSide();
    QWidget *buildSpecsSide();
    void rebuildDynamicWidgetSections();
    void rebuildSpecsSheet();
    void refreshDynamicLabels();
    void updateAccentColors();
    QWidget *createSpecGroupCard(const QString &title, const QColor &accent,
                                 const QVector<QPair<QString, QString>> &rows);

    bool m_darkMode = true;
    bool m_hasHw = false;
    bool m_hasDyn = false;
    DeviceHardwareInfo m_hw;
    DeviceDynamicInfo m_dyn;
    QProcess *m_dmidecodeProc = nullptr;

    // Header & Segmented Switch (Side 1 <-> Side 2)
    QLabel *m_deviceTitleLbl = nullptr;
    QLabel *m_deviceSubLbl = nullptr;
    QPushButton *m_side1Btn = nullptr;
    QPushButton *m_side2Btn = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QStackedWidget *m_sideStack = nullptr;

    // Side 1: Non-scrolling iOS Squircle Widgets
    QVector<SquircleWidget *> m_squircles;
    SquircleWidget *m_sysCard = nullptr;
    SquircleWidget *m_cpuCard = nullptr;
    SquircleWidget *m_ramCard = nullptr;
    SquircleWidget *m_storageCard = nullptr;
    SquircleWidget *m_gpuCard = nullptr;
    SquircleWidget *m_netCard = nullptr;
    SquircleWidget *m_powerCard = nullptr;

    QLabel *m_sysHeroTitle = nullptr;
    QLabel *m_sysOsBadge = nullptr;
    QLabel *m_sysDetailsLbl = nullptr;

    RingGaugeWidget *m_cpuGauge = nullptr;
    QLabel *m_cpuModelLbl = nullptr;
    QLabel *m_cpuMetaLbl = nullptr;
    QLabel *m_cpuTempBadge = nullptr;

    RingGaugeWidget *m_ramGauge = nullptr;
    QLabel *m_ramTotalLbl = nullptr;
    QLabel *m_ramSlotsBadge = nullptr;
    RamSlotsVisualWidget *m_ramSlotsVisual = nullptr;
    QPushButton *m_scanSlotsBtn = nullptr;

    QVBoxLayout *m_storageBodyLay = nullptr;
    QVector<CapacityBarGraphWidget *> m_storageBars;

    QVBoxLayout *m_gpuBodyLay = nullptr;
    QVBoxLayout *m_netBodyLay = nullptr;

    QLabel *m_powerCardTitle = nullptr;
    RingGaugeWidget *m_powerGauge = nullptr;
    QLabel *m_powerTitleLbl = nullptr;
    QLabel *m_powerDetailsLbl = nullptr;

    // Side 2: Scrollable Full Specifications Sheet
    QPushButton *m_copySpecsBtn = nullptr;
    QPushButton *m_specsScanSlotsBtn = nullptr;
    QVBoxLayout *m_specsBodyLay = nullptr;
    QLabel *m_specLiveCpuVal = nullptr;
    QLabel *m_specLiveRamVal = nullptr;
    QLabel *m_specLiveUptimeVal = nullptr;
    QLabel *m_specLiveBatVal = nullptr;
};
