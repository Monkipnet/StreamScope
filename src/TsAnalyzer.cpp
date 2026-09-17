#include "TsAnalyzer.h"

#include <QSet>

#include <algorithm>

namespace
{
constexpr int kTsPacketSize = 188;
}

void TsAnalyzer::reset()
{
    pending_.clear();
    pids_.clear();
    psiBuffers_.clear();
    pmtPrograms_.clear();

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
}

int TsAnalyzer::findSyncOffset() const
{
    const int size = pending_.size();

    for (int i = 0; i < size; ++i)
    {
        if (static_cast<unsigned char>(pending_.at(i)) != 0x47)
            continue;

        if (i + kTsPacketSize >= size)
            return i;

        if (static_cast<unsigned char>(pending_.at(i + kTsPacketSize)) != 0x47)
            continue;

        if (i + (2 * kTsPacketSize) < size &&
            static_cast<unsigned char>(pending_.at(i + (2 * kTsPacketSize))) != 0x47)
        {
            continue;
        }

        return i;
    }

    return -1;
}

void TsAnalyzer::pushData(const QByteArray& data, qint64 arrivalNs)
{
    if (data.isEmpty())
        return;

    if (lastArrivalNs_ != 0 && arrivalNs > lastArrivalNs_)
    {
        lastGapMs_ =
            static_cast<double>(arrivalNs - lastArrivalNs_) / 1'000'000.0;

        maxGapMs_ = std::max(maxGapMs_, lastGapMs_);

        if (lastGapMs_ > 50.0)
            ++gapsOver50Ms_;
        if (lastGapMs_ > 100.0)
            ++gapsOver100Ms_;
        if (lastGapMs_ > 250.0)
            ++gapsOver250Ms_;
    }

    lastArrivalNs_ = arrivalNs;

    pending_.append(data);

    if (pending_.size() > 4 * 1024 * 1024)
    {
        const qsizetype keep = std::min<qsizetype>(
            pending_.size(),
            static_cast<qsizetype>(2 * kTsPacketSize)
        );

        pending_ = pending_.right(keep);
        ++syncLosses_;
    }

    while (pending_.size() >= kTsPacketSize)
    {
        if (static_cast<unsigned char>(pending_.at(0)) != 0x47)
        {
            const int offset = findSyncOffset();

            if (offset < 0)
            {
                const qsizetype keep = std::min<qsizetype>(
                    pending_.size(),
                    static_cast<qsizetype>(2 * kTsPacketSize)
                );

                pending_ = pending_.right(keep);
                ++syncLosses_;
                break;
            }

            if (offset > 0)
            {
                pending_.remove(0, offset);
                ++syncLosses_;
            }

            if (pending_.size() < kTsPacketSize)
                break;
        }

        const auto* packet =
            reinterpret_cast<const unsigned char*>(pending_.constData());

        processPacket(packet, arrivalNs);
        pending_.remove(0, kTsPacketSize);
    }
}

void TsAnalyzer::processPacket(
    const unsigned char* packet,
    qint64 /*arrivalNs*/)
{
    if (packet[0] != 0x47)
    {
        ++syncLosses_;
        return;
    }

    const bool transportError = (packet[1] & 0x80) != 0;
    const bool payloadUnitStart = (packet[1] & 0x40) != 0;

    const quint16 pid =
        static_cast<quint16>(
            ((packet[1] & 0x1F) << 8) | packet[2]
        );

    const quint8 adaptationControl =
        static_cast<quint8>((packet[3] >> 4) & 0x03);

    const quint8 cc = static_cast<quint8>(packet[3] & 0x0F);

    const bool hasAdaptation =
        adaptationControl == 2 || adaptationControl == 3;

    const bool hasPayload =
        adaptationControl == 1 || adaptationControl == 3;

    bool discontinuity = false;
    bool hasPcr = false;

    int payloadOffset = 4;

    if (hasAdaptation)
    {
        const int adaptationLength = packet[4];

        if (adaptationLength > 0 && 5 + adaptationLength <= kTsPacketSize)
        {
            const quint8 flags = packet[5];
            discontinuity = (flags & 0x80) != 0;
            hasPcr = (flags & 0x10) != 0;
        }

        payloadOffset = 5 + adaptationLength;

        if (payloadOffset > kTsPacketSize)
            payloadOffset = kTsPacketSize;
    }

    auto& state = pids_[pid];

    if (state.type.isEmpty())
        state.type = defaultPidName(pid);

    ++state.packets;
    state.bytes += kTsPacketSize;
    state.intervalBytes += kTsPacketSize;

    ++totalPackets_;
    totalBytes_ += kTsPacketSize;
    intervalBytes_ += kTsPacketSize;

    if (transportError)
        ++state.teiErrors;

    if (hasPcr)
        ++state.pcrCount;

    if (hasPayload && pid != 0x1FFF)
    {
        if (discontinuity)
        {
            state.lastPayloadCc = cc;
        }
        else if (state.lastPayloadCc >= 0)
        {
            const int expected = (state.lastPayloadCc + 1) & 0x0F;

            if (cc != expected)
                ++state.ccErrors;

            state.lastPayloadCc = cc;
        }
        else
        {
            state.lastPayloadCc = cc;
        }
    }

    if (!hasPayload || payloadOffset >= kTsPacketSize)
        return;

    const auto* payload = packet + payloadOffset;
    const int payloadSize = kTsPacketSize - payloadOffset;

    if (pid == 0 || pmtPrograms_.contains(pid))
        feedPsi(pid, payload, payloadSize, payloadUnitStart);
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
            reinterpret_cast<const char*>(payload + offset),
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
        if (static_cast<unsigned char>(buffer.at(0)) == 0xFF)
        {
            buffer.clear();
            return;
        }

        const int sectionLength =
            ((static_cast<unsigned char>(buffer.at(1)) & 0x0F) << 8) |
             static_cast<unsigned char>(buffer.at(2));

        const int totalLength = 3 + sectionLength;

        if (totalLength < 3 || totalLength > 4096)
        {
            buffer.clear();
            return;
        }

        if (buffer.size() < totalLength)
            return;

        const QByteArray section = buffer.left(totalLength);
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
        static_cast<quint8>(section.at(0));

    if (pid == 0 && tableId == 0x00)
    {
        parsePat(section);
        return;
    }

    if (pmtPrograms_.contains(pid) && tableId == 0x02)
        parsePmt(pid, section);
}

void TsAnalyzer::parsePat(const QByteArray& section)
{
    if (section.size() < 12)
        return;

    patSeen_ = true;

    const int end = section.size() - 4;
    int offset = 8;

    while (offset + 4 <= end)
    {
        const auto* p =
            reinterpret_cast<const unsigned char*>(section.constData() + offset);

        const quint16 programNumber =
            static_cast<quint16>((p[0] << 8) | p[1]);

        const quint16 programPid =
            static_cast<quint16>(((p[2] & 0x1F) << 8) | p[3]);

        if (programNumber != 0)
        {
            pmtPrograms_[programPid] = programNumber;

            auto& state = pids_[programPid];
            state.type = QString("PMT (program %1)").arg(programNumber);
        }

        offset += 4;
    }
}

QString TsAnalyzer::streamTypeName(quint8 streamType)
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
            .arg(streamType, 2, 16, QLatin1Char('0'))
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
        reinterpret_cast<const unsigned char*>(section.constData());

    const quint16 programNumber =
        static_cast<quint16>((p[3] << 8) | p[4]);

    const quint16 pcrPid =
        static_cast<quint16>(((p[8] & 0x1F) << 8) | p[9]);

    const int programInfoLength =
        ((p[10] & 0x0F) << 8) | p[11];

    int offset = 12 + programInfoLength;
    const int end = section.size() - 4;

    pids_[pmtPid].type =
        QString("PMT (program %1)").arg(programNumber);

    if (pcrPid != 0x1FFF && pids_[pcrPid].type.isEmpty())
        pids_[pcrPid].type = "PCR PID";

    while (offset + 5 <= end)
    {
        const quint8 streamType = p[offset];

        const quint16 elementaryPid =
            static_cast<quint16>(
                ((p[offset + 1] & 0x1F) << 8) |
                 p[offset + 2]
            );

        const int esInfoLength =
            ((p[offset + 3] & 0x0F) << 8) |
             p[offset + 4];

        auto& state = pids_[elementaryPid];

        QString label = streamTypeName(streamType);

        if (elementaryPid == pcrPid)
            label += " + PCR";

        state.type = label;

        offset += 5 + esInfoLength;
    }
}

QString TsAnalyzer::defaultPidName(quint16 pid)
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

bool TsAnalyzer::isVideoType(const QString& type)
{
    return type.contains("Video", Qt::CaseInsensitive)
        || type.contains("H.264", Qt::CaseInsensitive)
        || type.contains("H.265", Qt::CaseInsensitive)
        || type.contains("AVC", Qt::CaseInsensitive)
        || type.contains("HEVC", Qt::CaseInsensitive);
}

bool TsAnalyzer::isAudioType(const QString& type)
{
    return type.contains("Audio", Qt::CaseInsensitive)
        || type.contains("AAC", Qt::CaseInsensitive)
        || type.contains("AC-3", Qt::CaseInsensitive)
        || type.contains("E-AC-3", Qt::CaseInsensitive);
}

TsAnalyzer::Snapshot TsAnalyzer::snapshotAndResetRates(double seconds)
{
    Snapshot snapshot;

    snapshot.totalPackets = totalPackets_;
    snapshot.totalBytes = totalBytes_;
    snapshot.syncLosses = syncLosses_;
    snapshot.lastGapMs = lastGapMs_;
    snapshot.maxGapMs = maxGapMs_;
    snapshot.gapsOver50Ms = gapsOver50Ms_;
    snapshot.gapsOver100Ms = gapsOver100Ms_;
    snapshot.gapsOver250Ms = gapsOver250Ms_;
    snapshot.patSeen = patSeen_;
    snapshot.pmtCount = static_cast<quint64>(pmtPrograms_.size());

    QSet<quint16> programs;

    for (auto it = pmtPrograms_.cbegin(); it != pmtPrograms_.cend(); ++it)
        programs.insert(it.value());

    snapshot.programCount = static_cast<quint64>(programs.size());

    if (seconds > 0.0)
    {
        snapshot.bitrateMbps =
            (static_cast<double>(intervalBytes_) * 8.0) /
            seconds /
            1'000'000.0;
    }

    const quint64 nullIntervalBytes =
        pids_.contains(0x1FFF) ? pids_[0x1FFF].intervalBytes : 0;

    if (seconds > 0.0)
    {
        snapshot.nullBitrateMbps =
            (static_cast<double>(nullIntervalBytes) * 8.0) /
            seconds /
            1'000'000.0;

        snapshot.payloadBitrateMbps =
            snapshot.bitrateMbps - snapshot.nullBitrateMbps;

        if (snapshot.payloadBitrateMbps < 0.0)
            snapshot.payloadBitrateMbps = 0.0;
    }

    snapshot.pids.reserve(pids_.size());

    for (auto it = pids_.begin(); it != pids_.end(); ++it)
    {
        PidSnapshot pidSnapshot;

        pidSnapshot.pid = it.key();
        pidSnapshot.type = it.value().type;
        pidSnapshot.packets = it.value().packets;
        pidSnapshot.ccErrors = it.value().ccErrors;
        pidSnapshot.teiErrors = it.value().teiErrors;
        pidSnapshot.pcrCount = it.value().pcrCount;

        if (seconds > 0.0)
        {
            pidSnapshot.bitrateMbps =
                (static_cast<double>(it.value().intervalBytes) * 8.0) /
                seconds /
                1'000'000.0;
        }

        snapshot.ccErrors += pidSnapshot.ccErrors;
        snapshot.teiErrors += pidSnapshot.teiErrors;

        if (isVideoType(pidSnapshot.type))
            snapshot.videoPidCount += 1;
        if (isAudioType(pidSnapshot.type))
            snapshot.audioPidCount += 1;
        if (pidSnapshot.pcrCount > 0)
            snapshot.pcrPidCount += 1;

        it.value().intervalBytes = 0;

        snapshot.pids.push_back(pidSnapshot);
    }

    std::sort(
        snapshot.pids.begin(),
        snapshot.pids.end(),
        [](const PidSnapshot& a, const PidSnapshot& b)
        {
            return a.pid < b.pid;
        }
    );

    intervalBytes_ = 0;
    return snapshot;
}
