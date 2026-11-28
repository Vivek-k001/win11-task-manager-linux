#include "perf_chart.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace {

void drawTimeSeries(QPainter &p, const QRectF &plot, const QVector<double> &values,
                    double maxValue, const QColor &accent, double lineWidth, bool gradientFill) {
    if (values.size() < 2) return;

    QPainterPath linePath;
    QPainterPath areaPath;
    const int n = values.size();
    for (int i = 0; i < n; ++i) {
        const double x = plot.left() + (plot.width() * i / static_cast<double>(n - 1));
        const double norm = std::clamp(values[i] / maxValue, 0.0, 1.0);
        const double y = plot.bottom() - norm * plot.height();
        if (i == 0) {
            linePath.moveTo(x, y);
            areaPath.moveTo(x, plot.bottom());
            areaPath.lineTo(x, y);
        } else {
            linePath.lineTo(x, y);
            areaPath.lineTo(x, y);
        }
    }
    areaPath.lineTo(plot.right(), plot.bottom());
    areaPath.closeSubpath();

    p.setPen(Qt::NoPen);
    if (gradientFill) {
        QLinearGradient grad(plot.topLeft(), plot.bottomLeft());
        QColor topC = accent;
        topC.setAlpha(95);
        QColor botC = accent;
        botC.setAlpha(12);
        grad.setColorAt(0.0, topC);
        grad.setColorAt(1.0, botC);
        p.setBrush(grad);
    } else {
        QColor fill = accent;
        fill.setAlpha(60);
        p.setBrush(fill);
    }
    p.drawPath(areaPath);

    p.setPen(QPen(accent, lineWidth));
    p.setBrush(Qt::NoBrush);
    p.drawPath(linePath);
}

} // namespace

PerfChartWidget::PerfChartWidget(QWidget *parent) : QWidget(parent) {
    setMinimumHeight(210);
    m_values.fill(0.0, m_maxSamples);
}

void PerfChartWidget::setAccentColor(const QColor &color) {
    m_accentColor = color;
    update();
}

void PerfChartWidget::setDarkMode(bool dark) {
    m_darkMode = dark;
    update();
}

void PerfChartWidget::setTitle(const QString &title, const QString &subtitle) {
    m_title = title;
    m_subtitle = subtitle;
    update();
}

void PerfChartWidget::setMaxValue(double maxVal) {
    m_maxValue = std::max(1.0, maxVal);
    update();
}

void PerfChartWidget::setValues(const QVector<double> &values) {
    m_values.clear();
    m_values.reserve(m_maxSamples);
    const int start = std::max(0, values.size() - m_maxSamples);
    const int pad = m_maxSamples - (values.size() - start);
    for (int i = 0; i < pad; ++i) m_values.append(0.0);
    for (int i = start; i < values.size(); ++i) {
        m_values.append(std::clamp(values[i], 0.0, m_maxValue));
    }
    update();
}

void PerfChartWidget::pushValue(double value) {
    if (m_values.size() >= m_maxSamples) m_values.removeFirst();
    m_values.append(std::clamp(value, 0.0, m_maxValue));
    update();
}

void PerfChartWidget::clear() {
    m_values.fill(0.0, m_maxSamples);
    update();
}

void PerfChartWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = rect().adjusted(2, 2, -2, -2);
    const QColor bg = m_darkMode ? QColor("#202020") : QColor("#FFFFFF");
    const QColor border = m_darkMode ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 22);
    const QColor grid = m_darkMode ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 16);
    const QColor textMuted = m_darkMode ? QColor("#9D9D9D") : QColor("#606060");

    p.setPen(QPen(border, 1));
    p.setBrush(bg);
    p.drawRoundedRect(r, 8, 8);

    const QRectF plot = r.adjusted(10, 26, -10, -22);

    // Header labels
    p.setPen(textMuted);
    QFont f = font();
    f.setPointSize(9);
    p.setFont(f);
    const double halfW = std::max(40.0, plot.width() * 0.5);
    if (!m_title.isEmpty()) {
        p.drawText(QRectF(plot.left(), r.top() + 5, halfW, 18), Qt::AlignLeft | Qt::AlignVCenter, m_title);
    }
    if (!m_subtitle.isEmpty()) {
        p.drawText(QRectF(plot.right() - halfW, r.top() + 5, halfW, 18), Qt::AlignRight | Qt::AlignVCenter, m_subtitle);
    }

    // Grid lines
    p.setPen(QPen(grid, 1));
    for (int i = 0; i <= 10; ++i) {
        const double x = plot.left() + (plot.width() * i / 10.0);
        p.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }
    for (int j = 0; j <= 4; ++j) {
        const double y = plot.top() + (plot.height() * j / 4.0);
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }

    drawTimeSeries(p, plot, m_values, m_maxValue, m_accentColor, 2.0, true);

    // Footer
    p.setPen(textMuted);
    p.drawText(QRectF(plot.left(), plot.bottom() + 2, 120, 16), Qt::AlignLeft | Qt::AlignVCenter, "60 seconds");
    p.drawText(QRectF(plot.right() - 80, plot.bottom() + 2, 80, 16), Qt::AlignRight | Qt::AlignVCenter, "0");
}

SparklineWidget::SparklineWidget(QWidget *parent) : QWidget(parent) {
    setFixedSize(64, 38);
    m_values.fill(0.0, m_maxSamples);
}

void SparklineWidget::setAccentColor(const QColor &color) {
    m_accentColor = color;
    update();
}

void SparklineWidget::setDarkMode(bool dark) {
    m_darkMode = dark;
    update();
}

void SparklineWidget::setMaxValue(double maxVal) {
    m_maxValue = std::max(1.0, maxVal);
    update();
}

void SparklineWidget::setValues(const QVector<double> &values) {
    m_values.clear();
    m_values.reserve(m_maxSamples);
    const int start = std::max(0, values.size() - m_maxSamples);
    const int pad = m_maxSamples - (values.size() - start);
    for (int i = 0; i < pad; ++i) m_values.append(0.0);
    for (int i = start; i < values.size(); ++i) {
        m_values.append(std::clamp(values[i], 0.0, m_maxValue));
    }
    update();
}

void SparklineWidget::pushValue(double value) {
    if (m_values.size() >= m_maxSamples) m_values.removeFirst();
    m_values.append(std::clamp(value, 0.0, m_maxValue));
    update();
}

void SparklineWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = rect().adjusted(1, 1, -1, -1);
    const QColor bg = m_darkMode ? QColor("#1C1C1C") : QColor("#F8F8F8");
    const QColor border = m_darkMode ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 24);
    p.setPen(QPen(border, 1));
    p.setBrush(bg);
    p.drawRoundedRect(r, 4, 4);

    const QRectF plot = r.adjusted(3, 4, -3, -3);
    drawTimeSeries(p, plot, m_values, m_maxValue, m_accentColor, 1.5, false);
}
