#include "TrendWidget.h"

#include <QPainter>
#include <QPaintEvent>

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
    fixedMaximum_ = value;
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

    const QRectF plot = QRectF(10, 30, width() - 20, height() - 46);

    p.setClipRect(plot);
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

    double maxValue = fixedMaximum_;

    if (maxValue <= 0.0)
    {
        maxValue = 1.0;
        for (double v : points_)
            maxValue = qMax(maxValue, v);
    }

    p.setClipping(false);
    p.setPen(QColor(168, 182, 198));
    p.setFont(font());
    p.drawText(
        QRectF(10, height() - 18, width() - 20, 14),
        Qt::AlignLeft,
        QString("0 .. %1 %2").arg(maxValue, 0, 'f', 2).arg(unit_)
    );

    if (points_.size() < 2)
        return;

    QVector<QPointF> polyline;
    polyline.reserve(points_.size());

    for (int i = 0; i < points_.size(); ++i)
    {
        const double xRatio = points_.size() > 1
            ? static_cast<double>(i) / static_cast<double>(points_.size() - 1)
            : 0.0;

        const double v = qBound(0.0, points_.at(i), maxValue);
        const double yRatio = maxValue > 0.0 ? (v / maxValue) : 0.0;

        const qreal x = plot.left() + xRatio * plot.width();
        const qreal y = plot.bottom() - yRatio * plot.height();

        polyline.push_back(QPointF(x, y));
    }

    p.setClipRect(plot);
    p.setPen(QPen(QColor(49, 196, 255), 2));
    p.drawPolyline(polyline.constData(), polyline.size());
}
