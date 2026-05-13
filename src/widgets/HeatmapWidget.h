#pragma once

#include <QWidget>
#include <QColor>

class HeatmapWidget : public QWidget
{
public:
    struct Panel
    {
        QString title;
        QVector<double> values;
        int rows = 0;
        int cols = 0;
        double minValue = 0.0;
        double maxValue = 1.0;
        bool diverging = false;
    };

    explicit HeatmapWidget(QWidget *parent = nullptr);

    void setPanels(const QVector<Panel> &panels, const QVector<double> &xEdges, const QVector<double> &yEdges, const QStringList &rowLabels);
    void setShowGrid(bool show);
    void setGradientStops(const QVector<QPair<double, QColor>> &stops);
    void setXTickIntervalCm(double intervalCm);

protected:
    void paintEvent(QPaintEvent *event) override;
    QSize minimumSizeHint() const override;

private:
    QColor colorFor(double value, const Panel &panel) const;
    QColor interpolate(const QColor &a, const QColor &b, double t) const;

    QVector<Panel> m_panels;
    QVector<double> m_xEdges;
    QVector<double> m_yEdges;
    QVector<QPair<double, QColor>> m_gradientStops;
    QStringList m_rowLabels;
    double m_xTickIntervalCm = 0.0;
    bool m_showGrid = true;
};
