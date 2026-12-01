#pragma once
#include "TsAnalyzer.h"
#include <QDateTime>
#include <QStringList>
#include <deque>
#include <array>
class MonitorHistory
{
public:
    struct Row {
        qint64 start = 0, end = 0;
        double seconds = 0, mbpsSum = 0, minMbps = 0, maxMbps = 0, gapMs = 0, driftMs = 0;
        bool driftValid = false;
        quint64 cc = 0, tei = 0, sync = 0, crc = 0, pcr = 0, drops = 0, reconnects = 0;
        double unavailable = 0;
    };
    void reset();
    void add(const TsAnalyzer::Snapshot& s, double seconds, bool connected, bool hls, quint64 drops, quint64 reconnects, qint64 utcSeconds = -1);
    QString summary() const;
    bool exportTo(const QString& filename, QString* error = nullptr) const;
    bool exportPeriodic(const QString& directory, QString* error = nullptr);
private:
    static void merge(Row& a, const Row& b);
    static QStringList fields(const Row& r, int resolution);
    std::array<std::deque<Row>, 4> history_;
    Row total_;
    quint64 cc_ = 0, tei_ = 0, sync_ = 0, crc_ = 0, pcr_ = 0, drops_ = 0, reconnects_ = 0;
    qint64 hourly_ = 0, daily_ = 0;
};
