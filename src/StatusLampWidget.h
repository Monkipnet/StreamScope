#pragma once

#include <QWidget>

class StatusLampWidget final : public QWidget
{
public:
    enum class State
    {
        Off,
        Good,
        Warning,
        Alarm
    };

    explicit StatusLampWidget(
        const QString& title,
        QWidget* parent = nullptr
    );

    void setState(State state);
    void setText(const QString& text);
    void reset();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString title_;
    QString text_;
    State state_ = State::Off;
};
