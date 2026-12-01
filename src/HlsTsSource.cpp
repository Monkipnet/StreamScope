#include "HlsTsSource.h"

#include <QNetworkReply>
#include <QRegularExpression>
#include <QStringList>

#include <chrono>

namespace
{
qint64 steadyNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
}
}

HlsTsSource::HlsTsSource(QObject* parent)
    : QObject(parent)
{
    playlistTimer_.setInterval(1800);
    connect(&playlistTimer_, &QTimer::timeout,
            this, &HlsTsSource::fetchPlaylist);
}

HlsTsSource::~HlsTsSource()
{
    stop();
}

bool HlsTsSource::start(const QUrl& url)
{
    stop();
    if (!url.isValid() ||
        (url.scheme() != "http" && url.scheme() != "https"))
    {
        emit errorMessage("HLS: expected an http(s) .m3u8 URL.");
        return false;
    }

    active_ = true;
    sourceUrl_ = url;
    playlistTimer_.start();
    fetchPlaylist();
    emit statusMessage("HLS: direct MPEG-TS segment mode (no hlsdemux/typefind).");
    return true;
}

void HlsTsSource::stop()
{
    active_ = false;
    playlistTimer_.stop();

    QNetworkReply* playlist = playlistReply_;
    QNetworkReply* segment = segmentReply_;
    playlistReply_ = nullptr;
    segmentReply_ = nullptr;
    if (playlist)
    {
        playlist->disconnect(this);
        playlist->abort();
        playlist->deleteLater();
    }
    if (segment)
    {
        segment->disconnect(this);
        segment->abort();
        segment->deleteLater();
    }

    sourceUrl_ = QUrl();
    mediaUrl_ = QUrl();
    pending_.clear();
    alreadyQueued_.clear();
    segmentProbe_.clear();
    lastSequence_ = -1;
    initialized_ = false;
    live_ = true;
    segmentVerified_ = false;
    segmentRejected_ = false;
    consecutivePlaylistFailures_ = 0;
}

QNetworkRequest HlsTsSource::makeRequest(const QUrl& url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, "StreamScope/0.8.0");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setRawHeader("Cache-Control", "no-cache");
    request.setTransferTimeout(20000);
    return request;
}

void HlsTsSource::fetchPlaylist()
{
    if (!active_ || playlistReply_)
        return;

    const QUrl url = mediaUrl_.isValid() ? mediaUrl_ : sourceUrl_;
    QNetworkReply* reply = network_.get(makeRequest(url));
    playlistReply_ = reply;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply]() { handlePlaylist(reply); });
}

void HlsTsSource::handlePlaylist(QNetworkReply* reply)
{
    if (reply != playlistReply_ || !active_)
    {
        reply->deleteLater();
        return;
    }
    playlistReply_ = nullptr;

    const int status = reply->attribute(
        QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() != QNetworkReply::NoError || status >= 400)
    {
        ++consecutivePlaylistFailures_;
        if (consecutivePlaylistFailures_ == 1 ||
            consecutivePlaylistFailures_ % 10 == 0)
        {
            emit errorMessage(
                QString("HLS playlist HTTP %1: %2 (%3)")
                    .arg(status).arg(reply->errorString(), reply->url().toString()));
        }
        reply->deleteLater();
        return; // Keep running and retry on next timer tick.
    }

    consecutivePlaylistFailures_ = 0;
    const QByteArray content = reply->readAll();
    const QUrl baseUrl = reply->url(); // follow actual redirect target
    reply->deleteLater();
    parsePlaylist(content, baseUrl);
}

void HlsTsSource::parsePlaylist(const QByteArray& content, const QUrl& baseUrl)
{
    const QStringList lines = QString::fromUtf8(content).split(
        QRegularExpression("[\\r\\n]+"), Qt::SkipEmptyParts);

    if (lines.isEmpty() || lines.first().trimmed() != "#EXTM3U")
    {
        emit errorMessage("HLS: server returned a non-M3U8 playlist.");
        return;
    }

    // Resolve a master playlist to its first listed rendition. A user-supplied
    // media playlist (as in the reported sample) bypasses this branch.
    for (int i = 0; i < lines.size(); ++i)
    {
        if (!lines.at(i).trimmed().startsWith("#EXT-X-STREAM-INF:"))
            continue;
        for (int j = i + 1; j < lines.size(); ++j)
        {
            const QString candidate = lines.at(j).trimmed();
            if (candidate.isEmpty() || candidate.startsWith('#'))
                continue;
            const QUrl resolved = baseUrl.resolved(QUrl(candidate));
            if (resolved != mediaUrl_)
            {
                mediaUrl_ = resolved;
                pending_.clear();
                alreadyQueued_.clear();
                lastSequence_ = -1;
                initialized_ = false;
                emit statusMessage(
                    QString("HLS: selected media playlist %1")
                        .arg(mediaUrl_.toString()));
            }
            QTimer::singleShot(0, this, [this]() { fetchPlaylist(); });
            return;
        }
        emit errorMessage("HLS: master playlist has no playable variant.");
        return;
    }

    qint64 mediaSequence = 0;
    bool hasMediaSequence = false;
    for (const QString& raw : lines)
    {
        const QString line = raw.trimmed();
        if (line.startsWith("#EXT-X-MEDIA-SEQUENCE:"))
        {
            bool ok = false;
            const qint64 parsed = line.mid(22).toLongLong(&ok);
            if (ok)
            {
                mediaSequence = parsed;
                hasMediaSequence = true;
            }
        }
        if (line.startsWith("#EXT-X-KEY:") &&
            !line.contains("METHOD=NONE", Qt::CaseInsensitive))
        {
            emit errorMessage(
                "HLS: encrypted segments are not supported by direct TS mode.");
            return;
        }
        if (line.startsWith("#EXT-X-MAP:"))
        {
            emit errorMessage(
                "HLS: fMP4 segments are not supported by direct TS mode.");
            return;
        }
    }

    live_ = !content.contains("#EXT-X-ENDLIST");
    QList<Segment> available;
    for (const QString& raw : lines)
    {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        const qint64 sequence = hasMediaSequence
            ? mediaSequence + available.size() : -1;
        available.push_back({sequence, baseUrl.resolved(QUrl(line))});
    }
    if (available.isEmpty())
        return;

    // Start near the live edge rather than asking for segments that have
    // already expired on the server. VOD starts from the first segment.
    const qsizetype begin = (!initialized_ && live_)
        ? qMax<qsizetype>(0, available.size() - 2)
        : 0;
    initialized_ = true;
    for (qsizetype i = begin; i < available.size(); ++i)
    {
        const Segment& segment = available.at(i);
        const QString key = segment.url.toString(QUrl::FullyEncoded);
        if ((segment.sequence >= 0 && segment.sequence <= lastSequence_) ||
            alreadyQueued_.contains(key))
            continue;
        if (pending_.size() >= 6)
        {
            emit statusMessage("HLS: segment queue is behind the live edge; skipping old data.");
            pending_.dequeue();
        }
        pending_.enqueue(segment);
        alreadyQueued_.insert(key);
        if (alreadyQueued_.size() > 2048)
            alreadyQueued_.clear(); // sequence number still prevents re-queueing
        if (segment.sequence >= 0)
            lastSequence_ = segment.sequence;
    }
    startNextSegment();
}

void HlsTsSource::startNextSegment()
{
    if (!active_ || segmentReply_ || pending_.isEmpty())
        return;

    const Segment segment = pending_.dequeue();
    segmentProbe_.clear();
    segmentVerified_ = false;
    segmentRejected_ = false;

    QNetworkReply* reply = network_.get(makeRequest(segment.url));
    segmentReply_ = reply;
    reply->setReadBufferSize(256 * 1024);
    connect(reply, &QIODevice::readyRead, this,
            [this, reply]() { readSegment(reply); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply]() { finishSegment(reply); });
}

int HlsTsSource::findTsSync(const QByteArray& data)
{
    // At least three synchronised 188-byte packets prevents false positives.
    for (qsizetype offset = 0;
         offset < 188 && offset + 376 < data.size(); ++offset)
    {
        if (static_cast<unsigned char>(data.at(offset)) == 0x47 &&
            static_cast<unsigned char>(data.at(offset + 188)) == 0x47 &&
            static_cast<unsigned char>(data.at(offset + 376)) == 0x47)
        {
            return static_cast<int>(offset);
        }
    }
    return -1;
}

void HlsTsSource::deliverBytes(const QByteArray& data)
{
    if (data.isEmpty() || segmentRejected_ || !active_)
        return;
    if (!segmentVerified_)
    {
        segmentProbe_.append(data);
        if (segmentProbe_.size() < 3 * 188)
            return;
        const int offset = findTsSync(segmentProbe_);
        if (offset < 0)
        {
            if (segmentProbe_.size() >= 8192)
            {
                segmentRejected_ = true;
                emit errorMessage(
                    QString("HLS: segment has no 188-byte MPEG-TS sync. First bytes: %1")
                        .arg(QString::fromLatin1(segmentProbe_.left(24).toHex(' '))));
                segmentProbe_.clear();
            }
            return;
        }
        segmentVerified_ = true;
        if (offset > 0)
            emit statusMessage(QString("HLS: skipped %1 bytes of segment preamble.").arg(offset));
        const QByteArray firstData = segmentProbe_.mid(offset);
        segmentProbe_.clear();
        emit dataReceived(firstData, steadyNs());
        return;
    }
    emit dataReceived(data, steadyNs());
}

void HlsTsSource::readSegment(QNetworkReply* reply)
{
    if (!active_ || reply != segmentReply_)
        return;
    while (reply->bytesAvailable() > 0)
    {
        const auto block = reply->read(64 * 1024);
        if (block.isEmpty())
            break;
        deliverBytes(block);
    }
}

void HlsTsSource::finishSegment(QNetworkReply* reply)
{
    if (!active_ || reply != segmentReply_)
    {
        reply->deleteLater();
        return;
    }
    segmentReply_ = nullptr;
    const int status = reply->attribute(
        QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() == QNetworkReply::NoError && status < 400)
    {
        while (reply->bytesAvailable() > 0)
    {
        const auto block = reply->read(64 * 1024);
        if (block.isEmpty())
            break;
        deliverBytes(block);
    }
        if (!segmentVerified_ && !segmentRejected_)
        {
            emit errorMessage(
                QString("HLS: segment does not contain recognisable MPEG-TS: %1")
                    .arg(reply->url().toString()));
        }
    }
    else
    {
        // A live server may remove a segment between playlist and GET.
        emit statusMessage(
            QString("HLS: segment unavailable (HTTP %1), skipping: %2")
                .arg(status).arg(reply->url().toString()));
    }
    reply->deleteLater();
    if (!pending_.isEmpty())
        QTimer::singleShot(0, this, [this]() { startNextSegment(); });
    else if (active_ && !playlistReply_)
        QTimer::singleShot(350, this, [this]() { fetchPlaylist(); });
}
