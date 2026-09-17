#include "StatusLampWidget.h"

#include <QPainter>
#include <QPaintEvent>

StatusLampWidget::StatusLampWidget(
    const QString& title,
    QWidget* parent)
    : QWidget(parent),
      title_(title)
{
    setMinimumHeight(50);
    setMinimumWidth(115);
}

void StatusLampWidget::setState(State state)
{
    state_ = state;
    update();
}

void StatusLampWidget::setText(const QString& text)
{
    text_ = text;
    update();
}

void StatusLampWidget::reset()
{
    state_ = State::Off;
    text_.clear();
    update();
}

void StatusLampWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = rect().adjusted(1, 1, -1, -1);

    p.fillRect(r, QColor(16, 20, 26));
    p.setPen(QPen(QColor(58, 70, 86), 1));
    p.drawRoundedRect(r, 6, 6);

    QColor lamp(90, 98, 110);
    QString stateText = text_;

    switch (state_)
    {
    case State::Off:
        lamp = QColor(90, 98, 110);
        if (stateText.isEmpty()) stateText = "OFF";
        break;
    case State::Good:
        lamp = QColor(40, 200, 90);
        if (stateText.isEmpty()) stateText = "OK";
        break;
    case State::Warning:
        lamp = QColor(244, 181, 44);
        if (stateText.isEmpty()) stateText = "WARN";
        break;
    case State::Alarm:
        lamp = QColor(232, 76, 61);
        if (stateText.isEmpty()) stateText = "ALARM";
        break;
    }

    p.setPen(Qt::white);
    QFont titleFont = font();
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.drawText(QRectF(12, 8, width() - 24, 18), Qt::AlignLeft, title_);

    const QRectF circleRect(12, 28, 18, 18);
    p.setBrush(lamp);
    p.setPen(Qt::NoPen);
    p.drawEllipse(circleRect);

    p.setPen(QColor(220, 230, 240));
    p.setFont(font());
    p.drawText(QRectF(38, 27, width() - 50, 20), Qt::AlignLeft, stateText);
}
