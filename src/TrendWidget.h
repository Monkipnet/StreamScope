#pragma once

#include <QVector>
#include <QWidget>

class TrendWidget final : public QWidget
{
public:
    explicit TrendWidget(
        const QString& title,
        const QString& unit,
        QWidget* parent = nullptr
    );

    void setFixedMaximum(double value);
    void addPoint(double value);
    void clear();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString title_;
    QString unit_;
    QVector<double> points_;
    int maxPoints_ = 120;
    double fixedMaximum_ = 0.0;
};
