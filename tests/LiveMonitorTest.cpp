#include "AnalysisWorker.h"
#include <iostream>
#include <cmath>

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
    TsAnalyzer timing;
    auto pcrPacket = [](quint64 ticks) {
        QByteArray p(188,char(0xff)); p[0]=0x47; p[1]=0; p[2]=0x20; p[3]=0x20; p[4]=char(183); p[5]=0x10;
        const auto base=ticks/300, ext=ticks%300;
        p[6]=char(base>>25);p[7]=char(base>>17);p[8]=char(base>>9);p[9]=char(base>>1);
        p[10]=char(((base&1)<<7)|0x7e|(ext>>8));p[11]=char(ext);return p;
    };
    const quint64 wrap=(1ULL<<33)*300;
    timing.pushData(pcrPacket(wrap-270000),1000000000);
    timing.pushData(pcrPacket(0),1010000000);
    timing.pushData(pcrPacket(270000),1021000000);
    auto ts=timing.snapshotAndResetRates(1);
    if(ts.pids.size()!=1 || !ts.pids[0].pcrDriftValid || std::abs(ts.pids[0].pcrDriftMs+1)>0.01 || ts.pcrDiscontinuities!=0) return 5;
    timing.pushData(pcrPacket(100),1030000000);
    ts=timing.snapshotAndResetRates(1);
    if(ts.pids[0].pcrBackward!=1 || ts.pids[0].pcrDriftValid) return 6;
    return 0;
}
