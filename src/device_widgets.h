#pragma once

#include "device_info.h"

#include <QColor>
#include <QString>
#include <QTimer>
#include <QVector>
#include <QWidget>

namespace DeviceColors {

QColor royalBlue(bool dark);
QColor skyBlue(bool dark);
QColor mintGreen(bool dark);
QColor sunflowerYellow(bool dark);
QColor tangerineOrange(bool dark);
QColor coralRed(bool dark);
QColor lilacViolet(bool dark);

// Semantic usage color (storage / memory / CPU): green -> yellow -> orange -> coral red
QColor usageColor(double percent, bool dark, bool blueWhenLow = false);
// Inverted semantic battery color: coral red -> orange -> yellow -> mint green
QColor batteryColor(double percent, bool dark);

} // namespace DeviceColors

class SquircleWidget : public QWidget {
    Q_OBJECT
public:
    explicit SquircleWidget(QWidget *parent = nullptr);

    void setDarkMode(bool dark);
    void setAccentColor(const QColor &accent);
    void setCornerRadius(double radius);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    bool m_darkMode = true;
    QColor m_accentColor = QColor("#0A84FF");
    double m_radius = 22.0;
};

class RingGaugeWidget : public QWidget {
    Q_OBJECT
public:
    explicit RingGaugeWidget(QWidget *parent = nullptr);

    void setDarkMode(bool dark);
    void setAccentColor(const QColor &accent);
    void setValue(double percent, const QString &centerText, const QString &subText);
    void setCharging(bool charging);
    bool isCharging() const { return m_charging; }

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void syncAnimTimer();

    bool m_darkMode = true;
    QColor m_accentColor = QColor("#0A84FF");
    double m_percent = 0.0;
    QString m_centerText = QStringLiteral("0%");
    QString m_subText;
    bool m_charging = false;
    double m_shimmerPhase = 0.0;
    QTimer *m_animTimer = nullptr;
};

class CapacityBarGraphWidget : public QWidget {
    Q_OBJECT
public:
    explicit CapacityBarGraphWidget(QWidget *parent = nullptr);

    void setDarkMode(bool dark);
    void setAccentColor(const QColor &accent);
    void setData(const QString &title, const QString &rightSummary,
                 uint64_t usedBytes, uint64_t totalBytes, const QString &footerText);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    bool m_darkMode = true;
    QColor m_accentColor = QColor("#30D158");
    QString m_title;
    QString m_rightSummary;
    QString m_footerText;
    double m_ratio = 0.0;
};

class RamSlotsVisualWidget : public QWidget {
    Q_OBJECT
public:
    explicit RamSlotsVisualWidget(QWidget *parent = nullptr);

    void setDarkMode(bool dark);
    void setAccentColor(const QColor &accent);
    void setSlots(RamSlotProbeStatus status, const QVector<RamSlotInfo> &ramSlots);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    bool m_darkMode = true;
    QColor m_accentColor = QColor("#0A84FF");
    RamSlotProbeStatus m_status = RamSlotProbeStatus::NeedsAdmin;
    QVector<RamSlotInfo> m_slots;
};
