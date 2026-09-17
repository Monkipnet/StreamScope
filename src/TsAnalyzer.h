#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QVector>

class TsAnalyzer
{
public:
    struct PidSnapshot
    {
        quint16 pid = 0;
        QString type;
        quint64 packets = 0;
        double bitrateMbps = 0.0;
        quint64 ccErrors = 0;
        quint64 teiErrors = 0;
        quint64 pcrCount = 0;
    };

    struct Snapshot
    {
        quint64 totalPackets = 0;
        quint64 totalBytes = 0;
        double bitrateMbps = 0.0;
        double payloadBitrateMbps = 0.0;
        double nullBitrateMbps = 0.0;

        quint64 ccErrors = 0;
        quint64 teiErrors = 0;
        quint64 syncLosses = 0;

        double lastGapMs = 0.0;
        double maxGapMs = 0.0;
        quint64 gapsOver50Ms = 0;
        quint64 gapsOver100Ms = 0;
        quint64 gapsOver250Ms = 0;

        bool patSeen = false;
        quint64 pmtCount = 0;
        quint64 programCount = 0;
        quint64 videoPidCount = 0;
        quint64 audioPidCount = 0;
        quint64 pcrPidCount = 0;

        QVector<PidSnapshot> pids;
    };

    void reset();
    void pushData(const QByteArray& data, qint64 arrivalNs);
    Snapshot snapshotAndResetRates(double seconds);

private:
    struct PidState
    {
        quint64 packets = 0;
        quint64 bytes = 0;
        quint64 intervalBytes = 0;

        quint64 ccErrors = 0;
        quint64 teiErrors = 0;
        quint64 pcrCount = 0;

        int lastPayloadCc = -1;
        QString type;
    };

    int findSyncOffset() const;
    void processPacket(const unsigned char* packet, qint64 arrivalNs);

    void feedPsi(
        quint16 pid,
        const unsigned char* payload,
        int payloadSize,
        bool payloadUnitStart
    );

    void parsePsiSection(quint16 pid, const QByteArray& section);
    void parsePat(const QByteArray& section);
    void parsePmt(quint16 pmtPid, const QByteArray& section);

    static QString defaultPidName(quint16 pid);
    static QString streamTypeName(quint8 streamType);
    static bool isVideoType(const QString& type);
    static bool isAudioType(const QString& type);

    QByteArray pending_;
    QHash<quint16, PidState> pids_;
    QHash<quint16, QByteArray> psiBuffers_;
    QHash<quint16, quint16> pmtPrograms_;

    quint64 totalPackets_ = 0;
    quint64 totalBytes_ = 0;
    quint64 intervalBytes_ = 0;

    quint64 syncLosses_ = 0;
    bool patSeen_ = false;

    qint64 lastArrivalNs_ = 0;
    double lastGapMs_ = 0.0;
    double maxGapMs_ = 0.0;
    quint64 gapsOver50Ms_ = 0;
    quint64 gapsOver100Ms_ = 0;
    quint64 gapsOver250Ms_ = 0;
};
