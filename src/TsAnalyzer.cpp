#include "TsAnalyzer.h"

#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>
#include <chrono>

namespace
{
constexpr int kTsPacketSize = 188;

constexpr quint64 kPtsWrap90k =
    (static_cast<quint64>(1) << 33);

constexpr quint64 kPcrWrap27m =
    (static_cast<quint64>(1) << 33) * 300ULL;
}

void TsAnalyzer::reset()
{
    pending_.clear();
    pids_.clear();
    psiBuffers_.clear();
    pmtPrograms_.clear();
    programStreams_.clear();
    crcErrors_ = 0;
    currentArrivalNs_ = 0;
    intervalGapMaxMs_ = 0;

    totalPackets_ = 0;
    totalBytes_ = 0;
    intervalBytes_ = 0;

    syncLosses_ = 0;
    patSeen_ = false;

    lastArrivalNs_ = 0;
    lastGapMs_ = 0.0;
    maxGapMs_ = 0.0;
    gapsOver50Ms_ = 0;
    gapsOver100Ms_ = 0;
    gapsOver250Ms_ = 0;

    latestVideoPtsValid_ = false;
    latestAudioPtsValid_ = false;
    latestVideoPts90k_ = 0;
    latestAudioPts90k_ = 0;
}

void TsAnalyzer::markInputDiscontinuity()
{
    pending_.clear();
    psiBuffers_.clear();
    lastArrivalNs_ = 0;
    latestVideoPtsValid_ = false;
    latestAudioPtsValid_ = false;
    for (auto& state : pids_)
    {
        state.lastPayloadCc = -1;
        state.lastPcrValid = false;
        state.previousPcrIntervalValid = false;
        state.driftStartNs = state.lastPcrArrivalNs = state.lastArrivalNs = state.lastPsiNs = 0;
        state.ptsValid = false;
        state.dtsValid = false;
    }
}

int TsAnalyzer::findSyncOffset(int start) const
{
    const int size = pending_.size();

    for (int i = start; i < size; ++i)
    {
        if (static_cast<unsigned char>(pending_.at(i)) != 0x47)
            continue;

        if (i + kTsPacketSize >= size)
            return i;

        if (static_cast<unsigned char>(
                pending_.at(i + kTsPacketSize)) != 0x47)
        {
            continue;
        }

        if (i + (2 * kTsPacketSize) < size &&
            static_cast<unsigned char>(
                pending_.at(i + (2 * kTsPacketSize))) != 0x47)
        {
            continue;
        }

        return i;
    }

    return -1;
}

void TsAnalyzer::pushData(
    const QByteArray& data,
    qint64 arrivalNs)
{
    if (data.isEmpty())
        return;

    if (lastArrivalNs_ != 0 && arrivalNs > lastArrivalNs_)
    {
        lastGapMs_ =
            static_cast<double>(arrivalNs - lastArrivalNs_) /
            1'000'000.0;

        maxGapMs_ = std::max(maxGapMs_, lastGapMs_);
        intervalGapMaxMs_ = std::max(intervalGapMaxMs_, lastGapMs_);

        if (lastGapMs_ > 50.0)
            ++gapsOver50Ms_;
        if (lastGapMs_ > 100.0)
            ++gapsOver100Ms_;
        if (lastGapMs_ > 250.0)
            ++gapsOver250Ms_;
    }

    lastArrivalNs_ = currentArrivalNs_ = arrivalNs;

    constexpr qsizetype maxBlock = 64 * 1024;
    if (data.size() > maxBlock)
    {
        for (qsizetype offset = 0; offset < data.size(); offset += maxBlock)
            pushData(data.mid(offset, maxBlock), arrivalNs);
        return;
    }

    pending_.append(data);

    if (pending_.size() > 4 * 1024 * 1024)
    {
        const qsizetype keep =
            std::min<qsizetype>(
                pending_.size(),
                static_cast<qsizetype>(2 * kTsPacketSize)
            );

        pending_ = pending_.right(keep);
        ++syncLosses_;
    }

    int offset = 0;
    const int size = static_cast<int>(pending_.size());
    while (size - offset >= kTsPacketSize)
    {
        if (static_cast<unsigned char>(pending_.at(offset)) != 0x47)
        {
            const int sync = findSyncOffset(offset);
            ++syncLosses_;
            if (sync < 0)
            {
                offset = qMax(offset, size - 2 * kTsPacketSize);
                break;
            }
            offset = sync;
            if (size - offset < kTsPacketSize)
                break;
        }
        processPacket(reinterpret_cast<const unsigned char*>(
            pending_.constData() + offset), arrivalNs);
        offset += kTsPacketSize;
    }
    if (offset > 0)
        pending_.remove(0, offset);
}

quint64 TsAnalyzer::decodePcr27m(
    const unsigned char* b)
{
    const quint64 base =
        (static_cast<quint64>(b[0]) << 25) |
        (static_cast<quint64>(b[1]) << 17) |
        (static_cast<quint64>(b[2]) << 9) |
        (static_cast<quint64>(b[3]) << 1) |
        (static_cast<quint64>(b[4]) >> 7);

    const quint64 extension =
        (static_cast<quint64>(b[4] & 0x01) << 8) |
        static_cast<quint64>(b[5]);

    return base * 300ULL + extension;
}

quint64 TsAnalyzer::decodePts90k(
    const unsigned char* b)
{
    return
        ((static_cast<quint64>((b[0] >> 1) & 0x07)) << 30) |
        (static_cast<quint64>(b[1]) << 22) |
        (static_cast<quint64>((b[2] >> 1) & 0x7F) << 15) |
        (static_cast<quint64>(b[3]) << 7) |
        static_cast<quint64>((b[4] >> 1) & 0x7F);
}

double TsAnalyzer::ptsDiffMs(
    quint64 a90k,
    quint64 b90k)
{
    qint64 diff =
        static_cast<qint64>(a90k) -
        static_cast<qint64>(b90k);

    const qint64 halfWrap =
        static_cast<qint64>(kPtsWrap90k / 2);

    if (diff > halfWrap)
        diff -= static_cast<qint64>(kPtsWrap90k);
    else if (diff < -halfWrap)
        diff += static_cast<qint64>(kPtsWrap90k);

    return static_cast<double>(diff) / 90.0;
}

void TsAnalyzer::processPcr(PidState& state, const unsigned char* bytes, bool discontinuity, qint64 arrivalNs)
{
    const auto current = decodePcr27m(bytes);
    ++state.pcrCount;
    if (discontinuity) { ++state.pcrDiscontinuities; state.lastPcrValid = false; }
    if (state.lastPcrValid)
    {
        qint64 delta = static_cast<qint64>(current) - static_cast<qint64>(state.lastPcrTicks27m);
        const auto wrap = static_cast<qint64>(kPcrWrap27m);
        if (delta > wrap / 2) delta -= wrap;
        if (delta < -wrap / 2) delta += wrap;
        const double interval = delta / 27000.0;
        if (delta <= 0 || interval > 1000.0)
        {
            ++state.pcrDiscontinuities;
            if (delta < 0) ++state.pcrBackward;
            if (interval > 1000.0) ++state.pcrForward;
            state.lastPcrValid = false;
        }
        else
        {
            state.pcrIntervalLastMs = interval;
            state.pcrIntervalSumMs += interval;
            ++state.pcrIntervalSamples;
            state.pcrIntervalMaxMs = qMax(state.pcrIntervalMaxMs, interval);
            if (state.previousPcrIntervalValid)
                state.pcrIntervalVariationMaxMs = qMax(state.pcrIntervalVariationMaxMs, std::abs(interval - state.previousPcrIntervalMs));
            state.previousPcrIntervalMs = interval;
            state.previousPcrIntervalValid = true;
            if (interval > 100.0) ++state.pcrRepetitionErrors;
            state.driftTicks += delta;
            state.pcrArrivalJitterMs = qMax(state.pcrArrivalJitterMs, std::abs((arrivalNs - state.lastPcrArrivalNs)/1e6 - interval));
        }
    }
    if (!state.lastPcrValid)
    {
        state.driftStartNs = arrivalNs;
        state.driftTicks = 0;
        state.pcrArrivalJitterMs = 0;
        state.previousPcrIntervalValid = false;
    }
    state.lastPcrTicks27m = current;
    state.lastPcrArrivalNs = arrivalNs;
    state.lastPcrValid = true;
}

void TsAnalyzer::processPesTimestamp(
    quint16 /*pid*/,
    PidState& state,
    const unsigned char* payload,
    int payloadSize,
    bool payloadUnitStart)
{
    if (!payloadUnitStart || payloadSize < 14)
        return;

    if (payload[0] != 0x00 ||
        payload[1] != 0x00 ||
        payload[2] != 0x01)
    {
        return;
    }

    const quint8 ptsDtsFlags =
        static_cast<quint8>((payload[7] >> 6) & 0x03);

    const int headerDataLength = payload[8];

    if (9 + headerDataLength > payloadSize)
        return;

    if (ptsDtsFlags == 0x02 || ptsDtsFlags == 0x03)
    {
        if (payloadSize >= 14)
        {
            const quint64 pts =
                decodePts90k(payload + 9);

            if (state.ptsValid)
            {
                const double deltaMs =
                    ptsDiffMs(pts, state.lastPts90k);

                if (deltaMs < -100.0 || deltaMs > 2000.0)
                    ++state.ptsJumps;
            }

            state.lastPts90k = pts;
            state.lastPtsArrivalNs = currentArrivalNs_;
            state.ptsValid = true;
            ++state.ptsCount;

            if (isVideoType(state.type))
            {
                latestVideoPts90k_ = pts;
                latestVideoPtsValid_ = true;
            }
            else if (isAudioType(state.type))
            {
                latestAudioPts90k_ = pts;
                latestAudioPtsValid_ = true;
            }
        }
    }

    if (ptsDtsFlags == 0x03 && payloadSize >= 19)
    {
        const quint64 dts =
            decodePts90k(payload + 14);

        state.lastDts90k = dts;
        state.dtsValid = true;
        ++state.dtsCount;
    }
}

void TsAnalyzer::processPacket(
    const unsigned char* packet,
    qint64 arrivalNs)
{
    if (packet[0] != 0x47)
    {
        ++syncLosses_;
        return;
    }

    const bool transportError =
        (packet[1] & 0x80) != 0;

    const bool payloadUnitStart =
        (packet[1] & 0x40) != 0;

    const quint16 pid =
        static_cast<quint16>(
            ((packet[1] & 0x1F) << 8) |
            packet[2]
        );

    const quint8 adaptationControl =
        static_cast<quint8>(
            (packet[3] >> 4) & 0x03
        );

    const quint8 cc =
        static_cast<quint8>(
            packet[3] & 0x0F
        );

    const bool hasAdaptation =
        adaptationControl == 2 ||
        adaptationControl == 3;

    const bool hasPayload =
        adaptationControl == 1 ||
        adaptationControl == 3;

    bool discontinuity = false;
    bool hasPcr = false;

    int payloadOffset = 4;

    auto& state = pids_[pid];
    if (state.lastArrivalNs > 0 && arrivalNs > state.lastArrivalNs)
        state.gapMaxMs = qMax(state.gapMaxMs, (arrivalNs - state.lastArrivalNs)/1e6);
    state.lastArrivalNs = arrivalNs;
    if (state.type.isEmpty())
        state.type = defaultPidName(pid);

    if (hasAdaptation)
    {
        const int adaptationLength = packet[4];

        if (adaptationLength > 0 &&
            5 + adaptationLength <= kTsPacketSize)
        {
            const quint8 flags = packet[5];

            discontinuity =
                (flags & 0x80) != 0;

            hasPcr =
                (flags & 0x10) != 0;

            if (!transportError && hasPcr && adaptationLength >= 7)
            {
                processPcr(
                    state,
                    packet + 6,
                    discontinuity, arrivalNs
                );
            }
        }

        payloadOffset =
            5 + adaptationLength;

        if (payloadOffset > kTsPacketSize)
            payloadOffset = kTsPacketSize;
    }

    ++state.packets;
    state.bytes += kTsPacketSize;
    state.intervalBytes += kTsPacketSize;

    ++totalPackets_;
    totalBytes_ += kTsPacketSize;
    intervalBytes_ += kTsPacketSize;

    if (transportError) { ++state.teiErrors; state.lastPayloadCc = -1; state.lastPcrValid = false; psiBuffers_.remove(pid); return; }
    if (discontinuity) { state.lastPayloadCc = -1; state.ptsValid = state.dtsValid = false; psiBuffers_.remove(pid); if (!hasPcr) state.lastPcrValid = false; }

    if (hasPayload && pid != 0x1FFF)
    {
        if (discontinuity)
        {
            state.lastPayloadCc = cc;
        }
        else if (state.lastPayloadCc >= 0)
        {
            const int expected =
                (state.lastPayloadCc + 1) & 0x0F;

            if (cc != expected)
                ++state.ccErrors;

            state.lastPayloadCc = cc;
        }
        else
        {
            state.lastPayloadCc = cc;
        }
    }

    if (!hasPayload ||
        payloadOffset >= kTsPacketSize)
    {
        return;
    }

    const auto* payload =
        packet + payloadOffset;

    const int payloadSize =
        kTsPacketSize - payloadOffset;

    if (pid == 0 ||
        pmtPrograms_.contains(pid))
    {
        feedPsi(
            pid,
            payload,
            payloadSize,
            payloadUnitStart
        );
    }

    processPesTimestamp(
        pid,
        state,
        payload,
        payloadSize,
        payloadUnitStart
    );
}

void TsAnalyzer::feedPsi(
    quint16 pid,
    const unsigned char* payload,
    int payloadSize,
    bool payloadUnitStart)
{
    if (payloadSize <= 0)
        return;

    auto& buffer = psiBuffers_[pid];

    int offset = 0;

    if (payloadUnitStart)
    {
        const int pointerField = payload[0];
        offset = 1 + pointerField;

        if (offset > payloadSize)
        {
            buffer.clear();
            return;
        }

        buffer.clear();
    }

    if (offset < payloadSize)
    {
        buffer.append(
            reinterpret_cast<const char*>(
                payload + offset
            ),
            payloadSize - offset
        );
    }

    if (buffer.size() > 16 * 1024)
    {
        buffer.clear();
        return;
    }

    while (buffer.size() >= 3)
    {
        if (static_cast<unsigned char>(
                buffer.at(0)) == 0xFF)
        {
            buffer.clear();
            return;
        }

        const int sectionLength =
            ((static_cast<unsigned char>(
                buffer.at(1)) & 0x0F) << 8) |
             static_cast<unsigned char>(
                buffer.at(2));

        const int totalLength =
            3 + sectionLength;

        if (totalLength < 3 ||
            totalLength > 4096)
        {
            buffer.clear();
            return;
        }

        if (buffer.size() < totalLength)
            return;

        const QByteArray section =
            buffer.left(totalLength);

        buffer.remove(0, totalLength);

        parsePsiSection(pid, section);
    }
}

void TsAnalyzer::parsePsiSection(
    quint16 pid,
    const QByteArray& section)
{
    if (section.size() < 8)
        return;

    const quint8 tableId =
        static_cast<quint8>(
            section.at(0)
        );

    quint32 crc = 0xffffffffu;
    for (unsigned char byte : section)
    {
        crc ^= static_cast<quint32>(byte) << 24;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 0x80000000u) ? (crc << 1) ^ 0x04c11db7u : crc << 1;
    }
    if (crc != 0) { ++crcErrors_; return; }
    if (!(static_cast<unsigned char>(section.at(5)) & 1)) return;
    pids_[pid].lastPsiNs = currentArrivalNs_;
    if (pid == 0 && tableId == 0x00)
    {
        parsePat(section);
        return;
    }

    if (pmtPrograms_.contains(pid) &&
        tableId == 0x02)
    {
        parsePmt(pid, section);
    }
}

void TsAnalyzer::parsePat(
    const QByteArray& section)
{
    if (section.size() < 12)
        return;

    patSeen_ = true;

    const int end =
        section.size() - 4;

    int offset = 8;

    while (offset + 4 <= end)
    {
        const auto* p =
            reinterpret_cast<
                const unsigned char*>(
                    section.constData() + offset
                );

        const quint16 programNumber =
            static_cast<quint16>(
                (p[0] << 8) | p[1]
            );

        const quint16 programPid =
            static_cast<quint16>(
                ((p[2] & 0x1F) << 8) |
                p[3]
            );

        if (programNumber != 0)
        {
            pmtPrograms_[programPid] =
                programNumber;

            auto& state =
                pids_[programPid];

            state.type =
                QString("PMT (program %1)")
                    .arg(programNumber);
        }

        offset += 4;
    }
}

QString TsAnalyzer::streamTypeName(
    quint8 streamType)
{
    switch (streamType)
    {
    case 0x01: return "MPEG-1 Video";
    case 0x02: return "MPEG-2 Video";
    case 0x03: return "MPEG-1 Audio";
    case 0x04: return "MPEG-2 Audio";
    case 0x0F: return "AAC";
    case 0x11: return "AAC LATM";
    case 0x1B: return "H.264 / AVC";
    case 0x24: return "H.265 / HEVC";
    case 0x06: return "Private PES";
    case 0x81: return "AC-3 (common private mapping)";
    case 0x87: return "E-AC-3 (common private mapping)";
    default:
        return QString("stream_type 0x%1")
            .arg(
                streamType,
                2,
                16,
                QLatin1Char('0')
            )
            .toUpper();
    }
}

void TsAnalyzer::parsePmt(
    quint16 pmtPid,
    const QByteArray& section)
{
    if (section.size() < 16)
        return;

    const auto* p =
        reinterpret_cast<
            const unsigned char*>(
                section.constData()
            );

    const quint16 programNumber =
        static_cast<quint16>(
            (p[3] << 8) | p[4]
        );

    const quint16 pcrPid =
        static_cast<quint16>(
            ((p[8] & 0x1F) << 8) |
            p[9]
        );

    const int programInfoLength =
        ((p[10] & 0x0F) << 8) |
        p[11];

    int offset =
        12 + programInfoLength;

    const int end =
        section.size() - 4;

    pids_[pmtPid].type =
        QString("PMT (program %1)")
            .arg(programNumber);

    if (pcrPid != 0x1FFF)
    {
        auto& pcrState =
            pids_[pcrPid];

        if (pcrState.type.isEmpty() ||
            pcrState.type == "Unknown")
        {
            pcrState.type = "PCR PID";
        }
    }

    QSet<quint16> streams;
    while (offset + 5 <= end)
    {
        const quint8 streamType =
            p[offset];

        const quint16 elementaryPid =
            static_cast<quint16>(
                ((p[offset + 1] & 0x1F) << 8) |
                p[offset + 2]
            );

        const int esInfoLength =
            ((p[offset + 3] & 0x0F) << 8) |
            p[offset + 4];

        if (offset + 5 + esInfoLength > end) break;
        streams.insert(elementaryPid);
        auto& state =
            pids_[elementaryPid];

        QString label =
            streamTypeName(streamType);

        if (elementaryPid == pcrPid)
            label += " + PCR";

        state.type = label;

        offset +=
            5 + esInfoLength;
    }
    programStreams_[pmtPid] = streams;
}

QString TsAnalyzer::defaultPidName(
    quint16 pid)
{
    switch (pid)
    {
    case 0x0000: return "PAT";
    case 0x0001: return "CAT";
    case 0x0010: return "NIT";
    case 0x0011: return "SDT/BAT";
    case 0x0012: return "EIT";
    case 0x0014: return "TDT/TOT";
    case 0x1FFF: return "NULL";
    default: return "Unknown";
    }
}

bool TsAnalyzer::isVideoType(
    const QString& type)
{
    return
        type.contains(
            "Video",
            Qt::CaseInsensitive
        ) ||
        type.contains(
            "H.264",
            Qt::CaseInsensitive
        ) ||
        type.contains(
            "H.265",
            Qt::CaseInsensitive
        ) ||
        type.contains(
            "AVC",
            Qt::CaseInsensitive
        ) ||
        type.contains(
            "HEVC",
            Qt::CaseInsensitive
        );
}

bool TsAnalyzer::isAudioType(
    const QString& type)
{
    return
        type.contains(
            "Audio",
            Qt::CaseInsensitive
        ) ||
        type.contains(
            "AAC",
            Qt::CaseInsensitive
        ) ||
        type.contains(
            "AC-3",
            Qt::CaseInsensitive
        ) ||
        type.contains(
            "E-AC-3",
            Qt::CaseInsensitive
        );
}

TsAnalyzer::Snapshot
TsAnalyzer::snapshotAndResetRates(
    double seconds)
{
    Snapshot snapshot;
    const qint64 nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    snapshot.crcErrors = crcErrors_;
    snapshot.intervalGapMaxMs = intervalGapMaxMs_;
    intervalGapMaxMs_ = 0;
    const auto recentPsi = [&](quint16 pid) { auto s = pids_.constFind(pid); return s != pids_.cend() && s->lastPsiNs > 0 && nowNs - s->lastPsiNs <= 500000000LL; };
    snapshot.patCurrent = recentPsi(0);
    for (auto it = pmtPrograms_.cbegin(); it != pmtPrograms_.cend(); ++it)
        if (!recentPsi(it.key())) ++snapshot.missingPmts;

    snapshot.totalPackets =
        totalPackets_;

    snapshot.totalBytes =
        totalBytes_;

    snapshot.syncLosses =
        syncLosses_;

    snapshot.lastGapMs =
        lastGapMs_;

    snapshot.maxGapMs =
        maxGapMs_;

    snapshot.gapsOver50Ms =
        gapsOver50Ms_;

    snapshot.gapsOver100Ms =
        gapsOver100Ms_;

    snapshot.gapsOver250Ms =
        gapsOver250Ms_;

    snapshot.patSeen =
        patSeen_;

    snapshot.pmtCount =
        static_cast<quint64>(
            pmtPrograms_.size()
        );

    QSet<quint16> programs;

    for (auto it =
            pmtPrograms_.cbegin();
         it != pmtPrograms_.cend();
         ++it)
    {
        programs.insert(it.value());
    }

    snapshot.programCount =
        static_cast<quint64>(
            programs.size()
        );

    snapshot.nitPidSeen =
        pids_.contains(0x0010);

    snapshot.sdtBatPidSeen =
        pids_.contains(0x0011);

    snapshot.eitPidSeen =
        pids_.contains(0x0012);

    snapshot.tdtTotPidSeen =
        pids_.contains(0x0014);

    if (seconds > 0.0)
    {
        snapshot.bitrateMbps =
            (static_cast<double>(
                intervalBytes_) * 8.0) /
            seconds /
            1'000'000.0;
    }

    const quint64 nullIntervalBytes =
        pids_.contains(0x1FFF)
            ? pids_[0x1FFF].intervalBytes
            : 0;

    if (seconds > 0.0)
    {
        snapshot.nullBitrateMbps =
            (static_cast<double>(
                nullIntervalBytes) * 8.0) /
            seconds /
            1'000'000.0;

        snapshot.payloadBitrateMbps =
            snapshot.bitrateMbps -
            snapshot.nullBitrateMbps;

        if (snapshot.payloadBitrateMbps < 0.0)
            snapshot.payloadBitrateMbps = 0.0;
    }

    double pcrIntervalSumAll = 0.0;
    quint64 pcrIntervalSamplesAll = 0;

    snapshot.pids.reserve(
        pids_.size()
    );

    for (auto it =
            pids_.begin();
         it != pids_.end();
         ++it)
    {
        PidSnapshot ps;

        ps.pid = it.key();
        const auto& st = it.value();
        ps.gapMaxMs = st.gapMaxMs;
        ps.pcrBackward = st.pcrBackward;
        ps.pcrForward = st.pcrForward;
        ps.pcrArrivalJitterMs = st.pcrArrivalJitterMs;
        const auto wall = st.lastPcrArrivalNs - st.driftStartNs;
        if (st.lastPcrValid && wall > 0)
        {
            ps.pcrDriftValid = true;
            ps.pcrDriftMs = st.driftTicks / 27000.0 - wall/1e6;
            ps.pcrDriftPpm = ps.pcrDriftMs / (wall/1e6) * 1e6;
        }
        ps.type = it.value().type;
        ps.packets = it.value().packets;
        ps.ccErrors = it.value().ccErrors;
        ps.teiErrors = it.value().teiErrors;

        if (seconds > 0.0)
        {
            ps.bitrateMbps =
                (static_cast<double>(
                    it.value().intervalBytes) *
                 8.0) /
                seconds /
                1'000'000.0;
        }

        ps.pcrCount =
            it.value().pcrCount;

        ps.pcrIntervalLastMs =
            it.value().pcrIntervalLastMs;

        ps.pcrIntervalMaxMs =
            it.value().pcrIntervalMaxMs;

        ps.pcrIntervalVariationMaxMs =
            it.value().pcrIntervalVariationMaxMs;

        ps.pcrDiscontinuities =
            it.value().pcrDiscontinuities;

        ps.pcrRepetitionErrors =
            it.value().pcrRepetitionErrors;

        if (it.value().pcrIntervalSamples > 0)
        {
            ps.pcrIntervalAverageMs =
                it.value().pcrIntervalSumMs /
                static_cast<double>(
                    it.value().pcrIntervalSamples
                );
        }

        ps.ptsCount =
            it.value().ptsCount;

        ps.dtsCount =
            it.value().dtsCount;

        ps.ptsJumps =
            it.value().ptsJumps;

        ps.ptsValid =
            it.value().ptsValid;

        ps.dtsValid =
            it.value().dtsValid;

        if (ps.ptsValid)
        {
            ps.ptsMs =
                static_cast<double>(
                    it.value().lastPts90k
                ) / 90.0;
        }

        if (ps.dtsValid)
        {
            ps.dtsMs =
                static_cast<double>(
                    it.value().lastDts90k
                ) / 90.0;
        }

        snapshot.ccErrors +=
            ps.ccErrors;

        snapshot.teiErrors +=
            ps.teiErrors;

        snapshot.pcrCount +=
            ps.pcrCount;

        snapshot.pcrDiscontinuities +=
            ps.pcrDiscontinuities;

        snapshot.pcrRepetitionErrors +=
            ps.pcrRepetitionErrors;

        snapshot.ptsCount +=
            ps.ptsCount;

        snapshot.dtsCount +=
            ps.dtsCount;

        snapshot.ptsJumps +=
            ps.ptsJumps;

        if (isVideoType(ps.type))
            ++snapshot.videoPidCount;

        if (isAudioType(ps.type))
            ++snapshot.audioPidCount;

        if (ps.pcrCount > 0)
        {
            ++snapshot.pcrPidCount;

            snapshot.pcrIntervalLastMs =
                ps.pcrIntervalLastMs;

            snapshot.pcrIntervalMaxMs =
                qMax(
                    snapshot.pcrIntervalMaxMs,
                    ps.pcrIntervalMaxMs
                );

            snapshot.pcrIntervalVariationMaxMs =
                qMax(
                    snapshot.pcrIntervalVariationMaxMs,
                    ps.pcrIntervalVariationMaxMs
                );

            pcrIntervalSumAll +=
                it.value().pcrIntervalSumMs;

            pcrIntervalSamplesAll +=
                it.value().pcrIntervalSamples;
        }

        it.value().intervalBytes = 0;

        snapshot.pids.push_back(ps);
    }

    if (pcrIntervalSamplesAll > 0)
    {
        snapshot.pcrIntervalAverageMs =
            pcrIntervalSumAll /
            static_cast<double>(
                pcrIntervalSamplesAll
            );
    }

    for (auto pr = programStreams_.cbegin(); pr != programStreams_.cend(); ++pr)
    {
        const PidState* video = nullptr;
        const PidState* audio = nullptr;
        for (quint16 pid : pr.value())
        {
            auto it = pids_.constFind(pid);
            if (it == pids_.cend() || !it->ptsValid || nowNs - it->lastPtsArrivalNs > 2000000000LL) continue;
            if (isVideoType(it->type)) video = &it.value();
            if (isAudioType(it->type)) audio = &it.value();
        }
        if (video && audio) { snapshot.avSyncValid = true; snapshot.avSyncMs = ptsDiffMs(audio->lastPts90k, video->lastPts90k); break; }
    }

    std::sort(
        snapshot.pids.begin(),
        snapshot.pids.end(),
        [](const PidSnapshot& a,
           const PidSnapshot& b)
        {
            return a.pid < b.pid;
        }
    );

    intervalBytes_ = 0;

    return snapshot;
}
