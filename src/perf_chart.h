#pragma once

#include <QColor>
#include <QVector>
#include <QWidget>

class PerfChartWidget : public QWidget {
    Q_OBJECT
public:
    explicit PerfChartWidget(QWidget *parent = nullptr);

    void setAccentColor(const QColor &color);
    void setDarkMode(bool dark);
    void setTitle(const QString &title, const QString &subtitle = QString());
    void setMaxValue(double maxVal);
    void setValues(const QVector<double> &values);
    void pushValue(double value);
    void clear();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<double> m_values;
    int m_maxSamples = 60;
    double m_maxValue = 100.0;
    QColor m_accentColor = QColor("#60CDFF");
    bool m_darkMode = true;
    QString m_title;
    QString m_subtitle;
};

class SparklineWidget : public QWidget {
    Q_OBJECT
public:
    explicit SparklineWidget(QWidget *parent = nullptr);

    void setAccentColor(const QColor &color);
    void setDarkMode(bool dark);
    void setMaxValue(double maxVal);
    void setValues(const QVector<double> &values);
    void pushValue(double value);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<double> m_values;
    int m_maxSamples = 40;
    double m_maxValue = 100.0;
    QColor m_accentColor = QColor("#60CDFF");
    bool m_darkMode = true;
};
