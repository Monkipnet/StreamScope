#pragma once
#include "TsAnalyzer.h"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

class AnalysisWorker final
{
public:
    struct QueueStats {
        quint64 queuedBytes = 0;
        quint64 droppedBytes = 0;
        quint64 droppedChunks = 0;
        quint64 highWaterBytes = 0;
    };
    explicit AnalysisWorker(quint64 capacityBytes = 16ULL * 1024 * 1024);
    ~AnalysisWorker();
    AnalysisWorker(const AnalysisWorker&) = delete;
    AnalysisWorker& operator=(const AnalysisWorker&) = delete;
    void submit(const QByteArray& data, qint64 arrivalNs);
    void finish();
    void markDiscontinuity();
    void reset();
    TsAnalyzer::Snapshot snapshotAndResetRates(double seconds);
    QueueStats queueStats() const;
private:
    struct Chunk {
        QByteArray data;
        qint64 arrivalNs;
        bool discontinuity;
    };
    void run();
    const quint64 capacityBytes_;
    mutable std::mutex queueMutex_;
    std::condition_variable ready_;
    std::condition_variable idle_;
    std::deque<Chunk> queue_;
    QueueStats stats_;
    bool discontinuity_ = false;
    bool processing_ = false;
    bool stopping_ = false;
    std::mutex analyzerMutex_;
    TsAnalyzer analyzer_;
    std::thread thread_;
};
