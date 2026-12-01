#pragma once

#include <QByteArray>
#include <QHash>
#include <QSet>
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
        double gapMaxMs = 0;
        bool pcrDriftValid = false;
        double pcrDriftMs = 0, pcrDriftPpm = 0, pcrArrivalJitterMs = 0;
        quint64 pcrBackward = 0, pcrForward = 0;
        double bitrateMbps = 0.0;

        quint64 ccErrors = 0;
        quint64 teiErrors = 0;

        quint64 pcrCount = 0;
        double pcrIntervalLastMs = 0.0;
        double pcrIntervalAverageMs = 0.0;
        double pcrIntervalMaxMs = 0.0;
        double pcrIntervalVariationMaxMs = 0.0;
        quint64 pcrDiscontinuities = 0;
        quint64 pcrRepetitionErrors = 0;

        quint64 ptsCount = 0;
        quint64 dtsCount = 0;
        quint64 ptsJumps = 0;

        bool ptsValid = false;
        bool dtsValid = false;
        double ptsMs = 0.0;
        double dtsMs = 0.0;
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

        bool nitPidSeen = false;
        bool sdtBatPidSeen = false;
        bool eitPidSeen = false;
        bool tdtTotPidSeen = false;

        quint64 pcrCount = 0;
        double pcrIntervalLastMs = 0.0;
        double pcrIntervalAverageMs = 0.0;
        double pcrIntervalMaxMs = 0.0;
        double pcrIntervalVariationMaxMs = 0.0;
        quint64 pcrDiscontinuities = 0;
        quint64 pcrRepetitionErrors = 0;

        quint64 ptsCount = 0;
        quint64 dtsCount = 0;
        quint64 ptsJumps = 0;

        double intervalGapMaxMs = 0;
        quint64 crcErrors = 0;
        bool patCurrent = false;
        quint64 missingPmts = 0;
        bool avSyncValid = false;
        double avSyncMs = 0.0;

        QVector<PidSnapshot> pids;
    };

    void reset();
    void markInputDiscontinuity();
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

        qint64 lastPtsArrivalNs = 0, lastArrivalNs = 0, lastPcrArrivalNs = 0, driftStartNs = 0, driftTicks = 0, lastPsiNs = 0;
        double gapMaxMs = 0, pcrArrivalJitterMs = 0;
        quint64 pcrBackward = 0, pcrForward = 0;
        int lastPayloadCc = -1;
        QString type;

        quint64 pcrCount = 0;
        bool lastPcrValid = false;
        quint64 lastPcrTicks27m = 0;
        double pcrIntervalLastMs = 0.0;
        double pcrIntervalSumMs = 0.0;
        quint64 pcrIntervalSamples = 0;
        double pcrIntervalMaxMs = 0.0;
        double previousPcrIntervalMs = 0.0;
        bool previousPcrIntervalValid = false;
        double pcrIntervalVariationMaxMs = 0.0;
        quint64 pcrDiscontinuities = 0;
        quint64 pcrRepetitionErrors = 0;

        quint64 ptsCount = 0;
        quint64 dtsCount = 0;
        quint64 ptsJumps = 0;

        bool ptsValid = false;
        bool dtsValid = false;
        quint64 lastPts90k = 0;
        quint64 lastDts90k = 0;
    };

    int findSyncOffset(int start) const;

    void processPacket(
        const unsigned char* packet,
        qint64 arrivalNs
    );

    void processPcr(
        PidState& state,
        const unsigned char* pcrBytes,
        bool discontinuity, qint64 arrivalNs
    );

    void processPesTimestamp(
        quint16 pid,
        PidState& state,
        const unsigned char* payload,
        int payloadSize,
        bool payloadUnitStart
    );

    void feedPsi(
        quint16 pid,
        const unsigned char* payload,
        int payloadSize,
        bool payloadUnitStart
    );

    void parsePsiSection(
        quint16 pid,
        const QByteArray& section
    );

    void parsePat(const QByteArray& section);
    void parsePmt(quint16 pmtPid, const QByteArray& section);

    static QString defaultPidName(quint16 pid);
    static QString streamTypeName(quint8 streamType);
    static bool isVideoType(const QString& type);
    static bool isAudioType(const QString& type);

    static quint64 decodePcr27m(
        const unsigned char* pcrBytes
    );

    static quint64 decodePts90k(
        const unsigned char* timestampBytes
    );

    static double ptsDiffMs(
        quint64 a90k,
        quint64 b90k
    );

    QByteArray pending_;

    QHash<quint16, PidState> pids_;
    QHash<quint16, QByteArray> psiBuffers_;
    QHash<quint16, quint16> pmtPrograms_;
    QHash<quint16, QSet<quint16>> programStreams_;

    quint64 totalPackets_ = 0;
    quint64 totalBytes_ = 0;
    quint64 intervalBytes_ = 0;

    quint64 syncLosses_ = 0, crcErrors_ = 0;
    qint64 currentArrivalNs_ = 0;
    double intervalGapMaxMs_ = 0;
    bool patSeen_ = false;

    qint64 lastArrivalNs_ = 0;
    double lastGapMs_ = 0.0;
    double maxGapMs_ = 0.0;
    quint64 gapsOver50Ms_ = 0;
    quint64 gapsOver100Ms_ = 0;
    quint64 gapsOver250Ms_ = 0;

    bool latestVideoPtsValid_ = false;
    bool latestAudioPtsValid_ = false;
    quint64 latestVideoPts90k_ = 0;
    quint64 latestAudioPts90k_ = 0;
};
