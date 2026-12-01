#include "AnalysisWorker.h"
#include <algorithm>
#include <utility>

AnalysisWorker::AnalysisWorker(quint64 capacityBytes)
    : capacityBytes_(capacityBytes), thread_(&AnalysisWorker::run, this)
{
}

AnalysisWorker::~AnalysisWorker()
{
    {
        std::lock_guard lock(queueMutex_);
        stopping_ = true;
    }
    ready_.notify_one();
    thread_.join();
}

void AnalysisWorker::submit(const QByteArray& data, qint64 arrivalNs)
{
    if (data.isEmpty())
        return;
    const auto size = static_cast<quint64>(data.size());
    {
        std::lock_guard lock(queueMutex_);
        if (stopping_)
            return;
        if (size > capacityBytes_ - stats_.queuedBytes || queue_.size() >= 8192)
        {
            ++stats_.droppedChunks;
            stats_.droppedBytes += size;
            discontinuity_ = true;
            return;
        }
        queue_.push_back({data, arrivalNs, discontinuity_});
        discontinuity_ = false;
        stats_.queuedBytes += size;
        stats_.highWaterBytes = std::max(stats_.highWaterBytes, stats_.queuedBytes);
    }
    ready_.notify_one();
}

void AnalysisWorker::run()
{
    for (;;)
    {
        Chunk chunk;
        {
            std::unique_lock lock(queueMutex_);
            ready_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (queue_.empty() && stopping_)
                return;
            chunk = std::move(queue_.front());
            queue_.pop_front();
            // Keep in-flight bytes charged to the budget until analysis completes.
            processing_ = true;
        }
        {
            std::lock_guard lock(analyzerMutex_);
            if (chunk.discontinuity)
                analyzer_.markInputDiscontinuity();
            analyzer_.pushData(chunk.data, chunk.arrivalNs);
        }
        const auto size = static_cast<quint64>(chunk.data.size());
        chunk.data.clear();
        {
            std::lock_guard lock(queueMutex_);
            stats_.queuedBytes -= size;
            processing_ = false;
        }
        idle_.notify_all();
    }
}

void AnalysisWorker::markDiscontinuity()
{
    std::lock_guard lock(queueMutex_);
    discontinuity_ = true;
}

void AnalysisWorker::finish()
{
    // Caller must stop the producer before draining.
    std::unique_lock lock(queueMutex_);
    idle_.wait(lock, [this] { return queue_.empty() && !processing_; });
}

void AnalysisWorker::reset()
{
    // Called only between input sessions, after the producer has stopped.
    finish();
    std::lock_guard queueLock(queueMutex_);
    std::lock_guard analyzerLock(analyzerMutex_);
    stats_ = {};
    discontinuity_ = false;
    analyzer_.reset();
}

TsAnalyzer::Snapshot AnalysisWorker::snapshotAndResetRates(double seconds)
{
    std::lock_guard lock(analyzerMutex_);
    return analyzer_.snapshotAndResetRates(seconds);
}

AnalysisWorker::QueueStats AnalysisWorker::queueStats() const
{
    std::lock_guard lock(queueMutex_);
    return stats_;
}
