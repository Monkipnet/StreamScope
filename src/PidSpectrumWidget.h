#pragma once

#include "TsAnalyzer.h"

#include <QWidget>

class PidSpectrumWidget final : public QWidget
{
public:
    explicit PidSpectrumWidget(QWidget* parent = nullptr);

    void setPids(const QVector<TsAnalyzer::PidSnapshot>& pids);
    void clear();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QVector<TsAnalyzer::PidSnapshot> pids_;
    int maxBars_ = 18;
};
