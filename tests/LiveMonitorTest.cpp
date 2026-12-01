#include "AnalysisWorker.h"
#include <iostream>

int main()
{
    QByteArray packet(188, char(0xff));
    packet[0] = char(0x47);
    packet[1] = char(0x1f);
    packet[2] = char(0xff);
    packet[3] = char(0x10);
    const QByteArray big = packet.repeated(30000);
    AnalysisWorker worker;
    worker.submit(big, 1000000000);
    worker.finish();
    auto snapshot = worker.snapshotAndResetRates(1.0);
    if (snapshot.totalPackets != 30000 || snapshot.syncLosses != 0 ||
        worker.queueStats().droppedChunks != 0 || worker.queueStats().queuedBytes != 0)
    {
        std::cerr << "large block was not analyzed intact\n";
        return 1;
    }
    worker.reset();
    worker.submit(packet.left(50), 2000000000);
    worker.submit(packet.mid(50), 2000001000);
    worker.finish();
    if (worker.snapshotAndResetRates(1.0).totalPackets != 1)
        return 2;
    AnalysisWorker bounded(188);
    bounded.submit(big, 3000000000);
    bounded.submit(packet, 3000001000);
    bounded.finish();
    const auto stats = bounded.queueStats();
    if (stats.droppedChunks != 1 || stats.droppedBytes != static_cast<quint64>(big.size()) ||
        stats.highWaterBytes > 188 || bounded.snapshotAndResetRates(1.0).totalPackets != 1)
        return 3;
    bounded.reset();
    if (bounded.queueStats().droppedChunks != 0 ||
        bounded.snapshotAndResetRates(1.0).totalPackets != 0)
        return 4;
    return 0;
}
