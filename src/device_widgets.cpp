#include "device_widgets.h"

#include <QConicalGradient>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace DeviceColors {

QColor royalBlue(bool dark)       { return dark ? QColor("#0A84FF") : QColor("#007AFF"); }
QColor skyBlue(bool dark)         { return dark ? QColor("#5AC8FA") : QColor("#32ADE6"); }
QColor mintGreen(bool dark)       { return dark ? QColor("#30D158") : QColor("#34C759"); }
QColor sunflowerYellow(bool dark) { return dark ? QColor("#FFD60A") : QColor("#E0AC00"); }
QColor tangerineOrange(bool dark) { return dark ? QColor("#FF9F0A") : QColor("#FF9500"); }
QColor coralRed(bool dark)        { return dark ? QColor("#FF453A") : QColor("#FF3B30"); }
QColor lilacViolet(bool dark)     { return dark ? QColor("#BF5AF2") : QColor("#AF52DE"); }

QColor usageColor(double percent, bool dark, bool blueWhenLow) {
    if (percent >= 88.0) return coralRed(dark);
    if (percent >= 68.0) return tangerineOrange(dark);
    if (percent >= 42.0) return sunflowerYellow(dark);
    return blueWhenLow ? royalBlue(dark) : mintGreen(dark);
}

QColor batteryColor(double percent, bool dark) {
    if (percent <= 20.0) return coralRed(dark);
    if (percent <= 35.0) return tangerineOrange(dark);
    if (percent <= 50.0) return sunflowerYellow(dark);
    return mintGreen(dark);
}

} // namespace DeviceColors

namespace {

// Continuous corner curve approximating an Apple/iOS squircle.
QPainterPath buildSquirclePath(const QRectF &rect, double radius) {
    const double maxR = std::min(rect.width(), rect.height()) * 0.42;
    const double r = std::min(radius, maxR);
    const double ext = r * 1.28;
    const double ctrl = r * 0.46;

    const double l = rect.left();
    const double t = rect.top();
    const double ri = rect.right();
    const double b = rect.bottom();

    QPainterPath path;
    path.moveTo(l + ext, t);
    path.lineTo(ri - ext, t);
    path.cubicTo(ri - ctrl, t, ri, t + ctrl, ri, t + ext);
    path.lineTo(ri, b - ext);
    path.cubicTo(ri, b - ctrl, ri - ctrl, b, ri - ext, b);
    path.lineTo(l + ext, b);
    path.cubicTo(l + ctrl, b, l, b - ctrl, l, b - ext);
    path.lineTo(l, t + ext);
    path.cubicTo(l, t + ctrl, l + ctrl, t, l + ext, t);
    path.closeSubpath();
    return path;
}

} // namespace

SquircleWidget::SquircleWidget(QWidget *parent) : QWidget(parent) {
    setAttribute(Qt::WA_TranslucentBackground);
}

void SquircleWidget::setDarkMode(bool dark) {
    if (m_darkMode == dark) return;
    m_darkMode = dark;
    update();
}

void SquircleWidget::setAccentColor(const QColor &accent) {
    m_accentColor = accent;
    update();
}

void SquircleWidget::setCornerRadius(double radius) {
    m_radius = radius;
    update();
}

void SquircleWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF bounds = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
    if (bounds.width() <= 4 || bounds.height() <= 4) return;

    const QPainterPath path = buildSquirclePath(bounds, m_radius);

    QLinearGradient bgGrad(bounds.topLeft(), bounds.bottomRight());
    if (m_darkMode) {
        bgGrad.setColorAt(0.0, QColor("#2C2C2E"));
        bgGrad.setColorAt(1.0, QColor("#242426"));
    } else {
        bgGrad.setColorAt(0.0, QColor("#FFFFFF"));
        bgGrad.setColorAt(1.0, QColor("#F8F9FB"));
    }

    p.setPen(Qt::NoPen);
    p.setBrush(bgGrad);
    p.drawPath(path);

    // Subtle soft ambient tint without harsh neon glow
    QColor tint = m_accentColor;
    tint.setAlpha(m_darkMode ? 12 : 9);
    QLinearGradient sheen(bounds.topLeft(), QPointF(bounds.left() + bounds.width() * 0.55, bounds.top() + bounds.height() * 0.45));
    sheen.setColorAt(0.0, tint);
    sheen.setColorAt(1.0, Qt::transparent);
    p.setBrush(sheen);
    p.drawPath(path);

    const QColor border = m_darkMode ? QColor(255, 255, 255, 22) : QColor(0, 0, 0, 20);
    p.setPen(QPen(border, 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

RingGaugeWidget::RingGaugeWidget(QWidget *parent) : QWidget(parent) {
    setFixedSize(74, 74);
    m_animTimer = new QTimer(this);
    m_animTimer->setInterval(40); // ~25 fps only while charging & visible
    connect(m_animTimer, &QTimer::timeout, this, [this]() {
        m_shimmerPhase += 0.028;
        if (m_shimmerPhase >= 1.0) m_shimmerPhase -= 1.0;
        update();
    });
}

void RingGaugeWidget::setDarkMode(bool dark) {
    m_darkMode = dark;
    update();
}

void RingGaugeWidget::setAccentColor(const QColor &accent) {
    m_accentColor = accent;
    update();
}

void RingGaugeWidget::setValue(double percent, const QString &centerText, const QString &subText) {
    m_percent = std::clamp(percent, 0.0, 100.0);
    m_centerText = centerText;
    m_subText = subText;
    update();
}

void RingGaugeWidget::setCharging(bool charging) {
    if (m_charging == charging) return;
    m_charging = charging;
    if (!m_charging) m_shimmerPhase = 0.0;
    syncAnimTimer();
    update();
}

void RingGaugeWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    syncAnimTimer();
}

void RingGaugeWidget::hideEvent(QHideEvent *event) {
    QWidget::hideEvent(event);
    syncAnimTimer();
}

void RingGaugeWidget::syncAnimTimer() {
    if (!m_animTimer) return;
    if (m_charging && isVisible()) {
        if (!m_animTimer->isActive()) m_animTimer->start();
    } else {
        if (m_animTimer->isActive()) m_animTimer->stop();
    }
}

void RingGaugeWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const double pad = 7.5;
    const QRectF arcRect = QRectF(rect()).adjusted(pad, pad, -pad, -pad);

    const QColor trackColor = m_darkMode ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 20);
    QPen trackPen(trackColor, 7.0, Qt::SolidLine, Qt::RoundCap);
    p.setPen(trackPen);
    p.drawEllipse(arcRect);

    if (m_percent > 0.2) {
        QPen progPen(m_accentColor, 7.0, Qt::SolidLine, Qt::RoundCap);
        p.setPen(progPen);
        const int spanAngle = -static_cast<int>(std::round((m_percent / 100.0) * 360.0 * 16.0));
        p.drawArc(arcRect, 90 * 16, spanAngle);

        if (m_charging) {
            const double totalSweepDeg = (m_percent / 100.0) * 360.0;
            // Traveling luminous shimmer highlight riding clockwise along the green charging arc
            const double shimmerDeg = 90.0 - m_shimmerPhase * totalSweepDeg;
            QConicalGradient shimmerGrad(arcRect.center(), shimmerDeg);
            shimmerGrad.setColorAt(0.00, QColor(235, 255, 240, 215));
            shimmerGrad.setColorAt(0.06, QColor(125, 245, 165, 135));
            shimmerGrad.setColorAt(0.14, QColor(48, 209, 88, 0));
            shimmerGrad.setColorAt(0.86, QColor(48, 209, 88, 0));
            shimmerGrad.setColorAt(0.94, QColor(125, 245, 165, 135));
            shimmerGrad.setColorAt(1.00, QColor(235, 255, 240, 215));

            QPen shimmerPen(QBrush(shimmerGrad), 7.0, Qt::SolidLine, Qt::RoundCap);
            p.setPen(shimmerPen);
            p.drawArc(arcRect, 90 * 16, spanAngle);

            // Subtle fizzy micro-sparkles drifting along the charging arc
            const double baseR = arcRect.width() * 0.5;
            const QPointF center = arcRect.center();
            p.setPen(Qt::NoPen);
            constexpr double kPi = 3.14159265358979323846;
            for (int i = 0; i < 6; ++i) {
                const double localP = std::fmod(m_shimmerPhase + i * 0.167, 1.0);
                const double deg = 90.0 - localP * totalSweepDeg;
                const double rad = deg * kPi / 180.0;
                const double wobble = std::sin(localP * 6.0 * kPi + i * 1.9) * 2.1;
                const double rPos = baseR + wobble;
                const QPointF pt(center.x() + rPos * std::cos(rad), center.y() - rPos * std::sin(rad));
                const int alpha = static_cast<int>(std::sin(localP * kPi) * 210.0);
                const double dotR = 1.1 + (i % 2) * 0.65;
                p.setBrush(QColor(235, 255, 242, std::clamp(alpha, 0, 220)));
                p.drawEllipse(pt, dotR, dotR);
            }
        }
    }

    const QColor textMain = m_darkMode ? QColor("#F5F5F7") : QColor("#1D1D1F");
    const QColor textMuted = m_darkMode ? QColor("#98989D") : QColor("#6E6E73");

    if (m_charging) {
        // Subtle small charging bolt icon at top of center ring
        const double cx = width() * 0.5;
        QPainterPath bolt;
        bolt.moveTo(cx + 1.2, 11.5);
        bolt.lineTo(cx - 2.6, 16.5);
        bolt.lineTo(cx + 0.1, 16.5);
        bolt.lineTo(cx - 1.2, 21.0);
        bolt.lineTo(cx + 2.8, 15.6);
        bolt.lineTo(cx + 0.1, 15.6);
        bolt.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(m_accentColor);
        p.drawPath(bolt);
    }

    QFont fMain = font();
    fMain.setPixelSize(m_charging ? 13 : 14);
    fMain.setBold(true);
    p.setFont(fMain);
    p.setPen(textMain);

    if (m_subText.isEmpty()) {
        p.drawText(rect(), Qt::AlignCenter, m_centerText);
    } else {
        const double yOff = m_charging ? 19.0 : 15.0;
        const double subY = m_charging ? 41.0 : 38.0;
        p.drawText(QRectF(0, yOff, width(), 22), Qt::AlignCenter, m_centerText);
        QFont fSub = font();
        fSub.setPixelSize(9);
        p.setFont(fSub);
        p.setPen(m_charging ? m_accentColor : textMuted);
        p.drawText(QRectF(0, subY, width(), 15), Qt::AlignCenter, m_subText);
    }
}

CapacityBarGraphWidget::CapacityBarGraphWidget(QWidget *parent) : QWidget(parent) {
    setFixedHeight(48);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void CapacityBarGraphWidget::setDarkMode(bool dark) {
    m_darkMode = dark;
    update();
}

void CapacityBarGraphWidget::setAccentColor(const QColor &accent) {
    m_accentColor = accent;
    update();
}

void CapacityBarGraphWidget::setData(const QString &title, const QString &rightSummary,
                                     uint64_t usedBytes, uint64_t totalBytes, const QString &footerText) {
    m_title = title;
    m_rightSummary = rightSummary;
    m_footerText = footerText;
    m_ratio = (totalBytes > 0) ? std::clamp(static_cast<double>(usedBytes) / static_cast<double>(totalBytes), 0.0, 1.0) : 0.0;
    update();
}

void CapacityBarGraphWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor textMain = m_darkMode ? QColor("#F5F5F7") : QColor("#1D1D1F");
    const QColor textMuted = m_darkMode ? QColor("#98989D") : QColor("#6E6E73");
    const QColor trackBg = m_darkMode ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 18);

    QFont fTitle = font();
    fTitle.setPixelSize(11);
    fTitle.setBold(true);
    p.setFont(fTitle);
    p.setPen(textMain);
    const double half = width() * 0.50;
    p.drawText(QRectF(0, 0, half, 16), Qt::AlignLeft | Qt::AlignVCenter, m_title);

    QFont fRight = font();
    fRight.setPixelSize(11);
    p.setFont(fRight);
    p.setPen(textMain);
    p.drawText(QRectF(half, 0, width() - half, 16), Qt::AlignRight | Qt::AlignVCenter, m_rightSummary);

    // Rounded iOS storage capacity bar
    const QRectF barRect(0, 19, width(), 11);
    p.setPen(Qt::NoPen);
    p.setBrush(trackBg);
    p.drawRoundedRect(barRect, 5.5, 5.5);

    if (m_ratio > 0.0) {
        const double usedW = std::max(10.0, barRect.width() * m_ratio);
        const QRectF usedRect(barRect.left(), barRect.top(), std::min(usedW, barRect.width()), barRect.height());
        p.setBrush(m_accentColor);
        p.drawRoundedRect(usedRect, 5.5, 5.5);
    }

    // Legend / Footer
    QFont fFoot = font();
    fFoot.setPixelSize(10);
    p.setFont(fFoot);
    p.setBrush(m_accentColor);
    p.drawEllipse(QRectF(1, 36, 6, 6));

    p.setPen(textMuted);
    p.drawText(QRectF(11, 32, width() - 11, 15), Qt::AlignLeft | Qt::AlignVCenter, m_footerText);
}

RamSlotsVisualWidget::RamSlotsVisualWidget(QWidget *parent) : QWidget(parent) {
    setFixedHeight(42);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void RamSlotsVisualWidget::setDarkMode(bool dark) {
    m_darkMode = dark;
    update();
}

void RamSlotsVisualWidget::setAccentColor(const QColor &accent) {
    m_accentColor = accent;
    update();
}

void RamSlotsVisualWidget::setSlots(RamSlotProbeStatus status, const QVector<RamSlotInfo> &ramSlots) {
    m_status = status;
    m_slots = ramSlots;
    update();
}

void RamSlotsVisualWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor textMain = m_darkMode ? QColor("#F5F5F7") : QColor("#1D1D1F");
    const QColor textMuted = m_darkMode ? QColor("#98989D") : QColor("#6E6E73");

    if (m_status != RamSlotProbeStatus::Detected || m_slots.isEmpty()) {
        const QRectF box = QRectF(rect()).adjusted(1, 1, -1, -1);
        QPen dashPen(m_darkMode ? QColor(255, 255, 255, 44) : QColor(0, 0, 0, 40), 1.1, Qt::DashLine);
        p.setPen(dashPen);
        p.setBrush(m_darkMode ? QColor(255, 255, 255, 8) : QColor(0, 0, 0, 6));
        p.drawRoundedRect(box, 9, 9);

        QFont f = font();
        f.setPixelSize(10);
        p.setFont(f);
        p.setPen(textMuted);
        p.drawText(box.adjusted(6, 0, -6, 0), Qt::AlignCenter,
                   QStringLiteral("DIMM slots locked without admin"));
        return;
    }

    const int n = std::min(m_slots.size(), 8);
    const double gap = 6.0;
    const double slotW = std::max(36.0, (width() - gap * (n - 1)) / static_cast<double>(n));

    for (int i = 0; i < n; ++i) {
        const RamSlotInfo &s = m_slots[i];
        const QRectF r(i * (slotW + gap), 1, slotW, height() - 2);

        if (s.populated) {
            QColor fill = m_accentColor;
            fill.setAlpha(m_darkMode ? 32 : 26);
            QColor border = m_accentColor;
            border.setAlpha(175);
            p.setPen(QPen(border, 1.2));
            p.setBrush(fill);
            p.drawRoundedRect(r, 8, 8);

            QColor pinColor("#E5B567");
            pinColor.setAlpha(185);
            p.setPen(Qt::NoPen);
            p.setBrush(pinColor);
            p.drawRoundedRect(QRectF(r.left() + 8, r.bottom() - 4, std::max(8.0, r.width() - 16), 2.0), 1.0, 1.0);

            QFont fSize = font();
            fSize.setPixelSize(11);
            fSize.setBold(true);
            p.setFont(fSize);
            p.setPen(textMain);
            p.drawText(QRectF(r.left() + 4, r.top() + 3, r.width() - 8, 16), Qt::AlignCenter, s.sizeText);

            QFont fMeta = font();
            fMeta.setPixelSize(9);
            p.setFont(fMeta);
            p.setPen(textMuted);
            const QString meta = !s.type.isEmpty() ? s.type : s.locator;
            p.drawText(QRectF(r.left() + 4, r.top() + 18, r.width() - 8, 14), Qt::AlignCenter, meta);
        } else {
            p.setPen(QPen(m_darkMode ? QColor(255, 255, 255, 38) : QColor(0, 0, 0, 34), 1.0, Qt::DashLine));
            p.setBrush(m_darkMode ? QColor(255, 255, 255, 7) : QColor(0, 0, 0, 5));
            p.drawRoundedRect(r, 8, 8);

            QFont fEmpty = font();
            fEmpty.setPixelSize(10);
            p.setFont(fEmpty);
            p.setPen(textMuted);
            p.drawText(r, Qt::AlignCenter, QStringLiteral("Empty"));
        }
    }
}
