#include "HeatmapWidget.h"

#include <QPainter>

#include <algorithm>
#include <cmath>
#include <limits>

HeatmapWidget::HeatmapWidget(QWidget *parent)
    : QWidget(parent)
{
    setAutoFillBackground(true);
}

void HeatmapWidget::setPanels(const QVector<Panel> &panels, const QVector<double> &xEdges, const QVector<double> &yEdges, const QStringList &rowLabels)
{
    m_panels = panels;
    m_xEdges = xEdges;
    m_yEdges = yEdges;
    m_rowLabels = rowLabels;
    update();
}

void HeatmapWidget::setShowGrid(bool show)
{
    m_showGrid = show;
    update();
}

void HeatmapWidget::setGradientStops(const QVector<QPair<double, QColor>> &stops)
{
    m_gradientStops = stops;
    std::sort(m_gradientStops.begin(), m_gradientStops.end(), [](const auto &a, const auto &b) {
        return a.first < b.first;
    });
    update();
}

void HeatmapWidget::setXTickIntervalCm(double intervalCm)
{
    m_xTickIntervalCm = intervalCm > 0.0 ? intervalCm : 0.0;
    update();
}

QSize HeatmapWidget::minimumSizeHint() const
{
    return {360, 120};
}

QColor HeatmapWidget::colorFor(double value, const Panel &panel) const
{
    if (!std::isfinite(value)) {
        return QColor("#e6e6e6");
    }

    if (m_gradientStops.size() >= 2) {
        if (value <= m_gradientStops.first().first) {
            return m_gradientStops.first().second;
        }
        if (value >= m_gradientStops.last().first) {
            return m_gradientStops.last().second;
        }
        for (int i = 0; i + 1 < m_gradientStops.size(); ++i) {
            const auto left = m_gradientStops[i];
            const auto right = m_gradientStops[i + 1];
            if (value >= left.first && value <= right.first) {
                const double span = std::abs(right.first - left.first) < 1.0e-30 ? 1.0 : right.first - left.first;
                return interpolate(left.second, right.second, std::clamp((value - left.first) / span, 0.0, 1.0));
            }
        }
    }

    const double minValue = panel.minValue;
    const double maxValue = panel.maxValue;
    const double span = std::abs(maxValue - minValue) < 1.0e-30 ? 1.0 : (maxValue - minValue);
    double t = std::clamp((value - minValue) / span, 0.0, 1.0);

    if (panel.diverging) {
        if (t < 0.5) {
            const double local = t / 0.5;
            return QColor::fromRgbF(0.16 + 0.70 * local, 0.32 + 0.55 * local, 0.72 + 0.20 * local);
        }
        const double local = (t - 0.5) / 0.5;
        return QColor::fromRgbF(0.86 + 0.06 * local, 0.87 - 0.58 * local, 0.92 - 0.70 * local);
    }

    return QColor::fromHsvF(0.72 - 0.61 * t, 0.82, 0.28 + 0.70 * t);
}

QColor HeatmapWidget::interpolate(const QColor &a, const QColor &b, double t) const
{
    return QColor::fromRgbF(
        a.redF() + (b.redF() - a.redF()) * t,
        a.greenF() + (b.greenF() - a.greenF()) * t,
        a.blueF() + (b.blueF() - a.blueF()) * t,
        a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

void HeatmapWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), Qt::white);
    painter.setRenderHint(QPainter::Antialiasing, true);

    if (m_panels.isEmpty()) {
        painter.setPen(QColor("#555555"));
        painter.drawText(rect(), Qt::AlignCenter, "Load DEP data to draw a geometry snapshot.");
        return;
    }

    const int left = 80;
    const int right = 72;
    const int top = 30;
    const int bottom = 45;
    const int gap = 34;
    const int panelCount = m_panels.size();
    const int availableHeight = height() - top - bottom - gap * (panelCount - 1);
    const int panelSlotHeight = std::max(80, availableHeight / std::max(1, panelCount));
    const int maxPlotWidth = std::max(50, width() - left - right);

    for (int p = 0; p < panelCount; ++p) {
        const Panel &panel = m_panels[p];
        const QRect slotRect(left, top + p * (panelSlotHeight + gap), maxPlotWidth, panelSlotHeight);
        const double xMin = m_xEdges.size() >= 2 ? m_xEdges.first() : 0.0;
        const double xMax = m_xEdges.size() >= 2 ? m_xEdges.last() : static_cast<double>(panel.cols);
        const double xSpan = std::abs(xMax - xMin) < 1.0e-12 ? 1.0 : xMax - xMin;
        const double yMin = m_yEdges.size() == panel.rows + 1 ? m_yEdges.first() : 0.0;
        const double yMax = m_yEdges.size() == panel.rows + 1 ? m_yEdges.last() : static_cast<double>(panel.rows);
        const double ySpan = std::abs(yMax - yMin) < 1.0e-12 ? 1.0 : yMax - yMin;
        const double aspect = std::clamp(ySpan / xSpan, 0.08, 1.2);

        int plotWidth = slotRect.width();
        int plotHeight = static_cast<int>(std::round(plotWidth * aspect));
        if (plotHeight > slotRect.height()) {
            plotHeight = slotRect.height();
            plotWidth = static_cast<int>(std::round(plotHeight / aspect));
        }
        const QRect plotRect(
            slotRect.left() + (slotRect.width() - plotWidth) / 2,
            slotRect.top() + (slotRect.height() - plotHeight) / 2,
            std::max(1, plotWidth),
            std::max(1, plotHeight));

        painter.setPen(QColor("#202020"));
        painter.drawText(QRect(plotRect.left(), plotRect.top() - 24, plotRect.width(), 20), Qt::AlignLeft | Qt::AlignVCenter, panel.title);

        if (panel.rows <= 0 || panel.cols <= 0 || panel.values.isEmpty()) {
            painter.setPen(QColor("#777777"));
            painter.drawText(plotRect, Qt::AlignCenter, "No geometry data");
            continue;
        }

        auto xToPixel = [&](double x) {
            return plotRect.left() + (x - xMin) / xSpan * plotRect.width();
        };
        auto yToPixel = [&](double y) {
            return plotRect.top() + (y - yMin) / ySpan * plotRect.height();
        };

        painter.setRenderHint(QPainter::Antialiasing, false);
        for (int r = 0; r < panel.rows; ++r) {
            for (int c = 0; c < panel.cols; ++c) {
                const double value = panel.values.value(r * panel.cols + c, std::numeric_limits<double>::quiet_NaN());
                const double x0 = m_xEdges.size() == panel.cols + 1 ? xToPixel(m_xEdges[c]) : plotRect.left() + static_cast<double>(c) * plotRect.width() / panel.cols;
                const double x1 = m_xEdges.size() == panel.cols + 1 ? xToPixel(m_xEdges[c + 1]) : plotRect.left() + static_cast<double>(c + 1) * plotRect.width() / panel.cols;
                const double y0 = m_yEdges.size() == panel.rows + 1 ? yToPixel(m_yEdges[r]) : plotRect.top() + static_cast<double>(r) * plotRect.height() / panel.rows;
                const double y1 = m_yEdges.size() == panel.rows + 1 ? yToPixel(m_yEdges[r + 1]) : plotRect.top() + static_cast<double>(r + 1) * plotRect.height() / panel.rows;
                const QRectF cell(
                    x0,
                    y0,
                    std::max(1.0, x1 - x0),
                    std::max(1.0, y1 - y0));
                const QRectF fillCell = m_showGrid ? cell : cell.adjusted(-0.4, -0.4, 0.4, 0.4);
                painter.fillRect(fillCell, colorFor(value, panel));
                if (m_showGrid) {
                    painter.setPen(QPen(QColor(0, 0, 0, 90), 0.6));
                    painter.drawRect(cell);
                }
            }
        }
        painter.setRenderHint(QPainter::Antialiasing, true);

        painter.setPen(QColor("#333333"));
        for (int r = 0; r < panel.rows; ++r) {
            const QString label = m_rowLabels.value(r);
            const double y = m_yEdges.size() == panel.rows + 1
                ? 0.5 * (yToPixel(m_yEdges[r]) + yToPixel(m_yEdges[r + 1]))
                : plotRect.top() + (r + 0.5) * plotRect.height() / panel.rows;
            painter.drawText(QRect(4, static_cast<int>(y - 10), left - 10, 20), Qt::AlignRight | Qt::AlignVCenter, label);
        }

        painter.drawRect(plotRect);

        if (p == panelCount - 1) {
            QVector<double> tickValues;
            if (m_xTickIntervalCm > 0.0 && m_xEdges.size() >= 2) {
                const double firstTick = std::ceil(xMin / m_xTickIntervalCm) * m_xTickIntervalCm;
                for (double tick = firstTick; tick <= xMax + 1.0e-9; tick += m_xTickIntervalCm) {
                    tickValues.push_back(tick);
                    if (tickValues.size() > 200) {
                        break;
                    }
                }
                if (tickValues.isEmpty() || std::abs(tickValues.first() - xMin) > 1.0e-6) {
                    tickValues.prepend(xMin);
                }
                if (std::abs(tickValues.last() - xMax) > 1.0e-6) {
                    tickValues.push_back(xMax);
                }
            } else {
                const int tickCount = std::min(panel.cols + 1, 8);
                for (int i = 0; i < tickCount; ++i) {
                    const int edgeIndex = tickCount == 1 ? 0 : static_cast<int>(std::round(i * panel.cols / static_cast<double>(tickCount - 1)));
                    tickValues.push_back(m_xEdges.value(edgeIndex, edgeIndex));
                }
            }

            for (double edgeValue : tickValues) {
                const double x = m_xEdges.size() >= 2 ? xToPixel(edgeValue) : plotRect.left();
                painter.drawLine(QPointF(x, plotRect.bottom()), QPointF(x, plotRect.bottom() + 5));
                painter.drawText(QRectF(x - 28, plotRect.bottom() + 7, 56, 20), Qt::AlignCenter, QString::number(edgeValue, 'f', 0));
            }
            painter.drawText(QRect(plotRect.left(), plotRect.bottom() + 27, plotRect.width(), 18), Qt::AlignCenter, "Axial position, cm");
        }

        const QRect legend(plotRect.right() + 22, plotRect.top() + 8, 18, plotRect.height() - 16);
        for (int y = 0; y < legend.height(); ++y) {
            const double t = 1.0 - static_cast<double>(y) / std::max(1, legend.height() - 1);
            const double value = panel.minValue + t * (panel.maxValue - panel.minValue);
            painter.setPen(colorFor(value, panel));
            painter.drawLine(legend.left(), legend.top() + y, legend.right(), legend.top() + y);
        }
        painter.setPen(QColor("#333333"));
        painter.drawRect(legend);
        painter.drawText(QRect(legend.right() + 4, legend.top() - 8, 48, 18), Qt::AlignLeft, QString::number(panel.maxValue, 'g', 3));
        painter.drawText(QRect(legend.right() + 4, legend.bottom() - 8, 48, 18), Qt::AlignLeft, QString::number(panel.minValue, 'g', 3));
    }
}
