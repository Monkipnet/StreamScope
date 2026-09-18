#include "TrendWidget.h"

#include <QPainter>
#include <QPaintEvent>

#include <algorithm>

TrendWidget::TrendWidget(
    const QString& title,
    const QString& unit,
    QWidget* parent)
    : QWidget(parent),
      title_(title),
      unit_(unit)
{
    setMinimumHeight(128);
    setMinimumWidth(240);
}

void TrendWidget::setFixedMaximum(double value)
{
    fixedMinimum_ = 0.0;
    fixedMaximum_ = value;
    fixedRangeEnabled_ = value > 0.0;
    update();
}

void TrendWidget::setFixedRange(double minimum, double maximum)
{
    if (maximum <= minimum)
    {
        fixedRangeEnabled_ = false;
        fixedMinimum_ = 0.0;
        fixedMaximum_ = 0.0;
    }
    else
    {
        fixedRangeEnabled_ = true;
        fixedMinimum_ = minimum;
        fixedMaximum_ = maximum;
    }

    update();
}

void TrendWidget::addPoint(double value)
{
    points_.push_back(value);

    while (points_.size() > maxPoints_)
        points_.pop_front();

    update();
}

void TrendWidget::clear()
{
    points_.clear();
    update();
}

void TrendWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF outer = rect().adjusted(1, 1, -1, -1);
    p.fillRect(outer, QColor(16, 20, 26));
    p.setPen(QPen(QColor(58, 70, 86), 1));
    p.drawRoundedRect(outer, 6, 6);

    p.setPen(Qt::white);
    QFont titleFont = font();
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.drawText(QRectF(10, 8, width() - 20, 18), Qt::AlignLeft, title_);

    const QRectF plot(10, 30, width() - 20, height() - 48);
    p.fillRect(plot, QColor(10, 14, 20));

    p.setPen(QPen(QColor(34, 43, 54), 1));
    for (int i = 0; i <= 4; ++i)
    {
        const qreal y = plot.top() + (plot.height() * i / 4.0);
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }

    for (int i = 0; i <= 5; ++i)
    {
        const qreal x = plot.left() + (plot.width() * i / 5.0);
        p.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }

    double minValue = 0.0;
    double maxValue = 1.0;

    if (fixedRangeEnabled_)
    {
        minValue = fixedMinimum_;
        maxValue = fixedMaximum_;
    }
    else if (!points_.isEmpty())
    {
        minValue = std::min(0.0, *std::min_element(points_.cbegin(), points_.cend()));
        maxValue = std::max(1.0, *std::max_element(points_.cbegin(), points_.cend()));

        if (maxValue <= minValue)
            maxValue = minValue + 1.0;
    }

    if (minValue < 0.0 && maxValue > 0.0)
    {
        const double zeroRatio = (0.0 - minValue) / (maxValue - minValue);
        const qreal zeroY = plot.bottom() - zeroRatio * plot.height();
        p.setPen(QPen(QColor(100, 110, 120), 1, Qt::DashLine));
        p.drawLine(QPointF(plot.left(), zeroY), QPointF(plot.right(), zeroY));
    }

    p.setPen(QColor(168, 182, 198));
    p.setFont(font());
    p.drawText(
        QRectF(10, height() - 18, width() - 20, 14),
        Qt::AlignLeft,
        QString("%1 .. %2 %3")
            .arg(minValue, 0, 'f', 1)
            .arg(maxValue, 0, 'f', 1)
            .arg(unit_)
    );

    if (points_.size() < 2)
        return;

    QVector<QPointF> polyline;
    polyline.reserve(points_.size());

    for (int i = 0; i < points_.size(); ++i)
    {
        const double xRatio =
            static_cast<double>(i) /
            static_cast<double>(points_.size() - 1);

        const double v = qBound(minValue, points_.at(i), maxValue);
        const double yRatio = (v - minValue) / (maxValue - minValue);

        const qreal x = plot.left() + xRatio * plot.width();
        const qreal y = plot.bottom() - yRatio * plot.height();

        polyline.push_back(QPointF(x, y));
    }

    p.save();
    p.setClipRect(plot);
    p.setPen(QPen(QColor(49, 196, 255), 2));
    p.drawPolyline(polyline.constData(), polyline.size());
    p.restore();
}
