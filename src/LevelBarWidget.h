#pragma once

#include <QWidget>

class LevelBarWidget final : public QWidget
{
public:
    explicit LevelBarWidget(
        const QString& title,
        const QString& unit,
        QWidget* parent = nullptr
    );

    void setMaximumValue(double value);
    void setThresholds(double warning, double critical);
    void setValue(double value);
    void reset();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString title_;
    QString unit_;
    double value_ = 0.0;
    double maxValue_ = 100.0;
    double warning_ = 60.0;
    double critical_ = 85.0;
};
