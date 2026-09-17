#include "LevelBarWidget.h"

#include <QPainter>
#include <QPaintEvent>

LevelBarWidget::LevelBarWidget(
    const QString& title,
    const QString& unit,
    QWidget* parent)
    : QWidget(parent),
      title_(title),
      unit_(unit)
{
    setMinimumHeight(76);
    setMinimumWidth(160);
}

void LevelBarWidget::setMaximumValue(double value)
{
    if (value <= 0.0)
        value = 1.0;

    maxValue_ = value;
    update();
}

void LevelBarWidget::setThresholds(double warning, double critical)
{
    warning_ = warning;
    critical_ = critical;
    update();
}

void LevelBarWidget::setValue(double value)
{
    value_ = value;
    update();
}

void LevelBarWidget::reset()
{
    value_ = 0.0;
    update();
}

void LevelBarWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = rect().adjusted(1, 1, -1, -1);

    p.fillRect(r, QColor(16, 20, 26));
    p.setPen(QPen(QColor(58, 70, 86), 1));
    p.drawRoundedRect(r, 6, 6);

    p.setPen(Qt::white);
    QFont titleFont = font();
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.drawText(QRectF(10, 8, width() - 20, 18), Qt::AlignLeft, title_);

    QFont valueFont = font();
    valueFont.setPointSize(valueFont.pointSize() + 2);
    valueFont.setBold(true);
    p.setFont(valueFont);

    const QString valueText =
        QString("%1 %2").arg(value_, 0, 'f', 2).arg(unit_);

    p.drawText(
        QRectF(10, 26, width() - 20, 22),
        Qt::AlignRight,
        valueText
    );

    const QRectF barRect(10, height() - 28, width() - 20, 14);

    p.fillRect(barRect, QColor(34, 43, 54));

    const double clamped = qBound(0.0, value_, maxValue_);
    const double ratio = maxValue_ > 0.0 ? (clamped / maxValue_) : 0.0;

    QColor fillColor(40, 200, 90);
    if (value_ >= critical_)
        fillColor = QColor(232, 76, 61);
    else if (value_ >= warning_)
        fillColor = QColor(244, 181, 44);

    QRectF fill = barRect;
    fill.setWidth(barRect.width() * ratio);

    p.fillRect(fill, fillColor);

    p.setPen(QPen(QColor(90, 105, 120), 1));
    p.drawRect(barRect);

    p.setPen(QColor(168, 182, 198));
    p.setFont(font());
    p.drawText(
        QRectF(10, height() - 50, width() - 20, 18),
        Qt::AlignLeft,
        QString("Scale: 0 .. %1 %2").arg(maxValue_, 0, 'f', 0).arg(unit_)
    );
}
