#include "HlsMonitor.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStringList>

HlsMonitor::HlsMonitor(QObject* parent)
    : QObject(parent)
{
    pollTimer_.setInterval(1000);

    connect(
        &pollTimer_,
        &QTimer::timeout,
        this,
        &HlsMonitor::fetchPlaylist
    );
}

void HlsMonitor::start(const QString& url)
{
    stop();

    sourceUrl_ = QUrl(url);
    mediaUrl_ = QUrl();

    stats_ = Stats{};
    stats_.active = sourceUrl_.isValid();
    stats_.sourceUrl = sourceUrl_;

    lastSegmentSeenClockMs_ = -1;
    publishIntervalSumMs_ = 0.0;
    publishIntervalSamples_ = 0;

    monitorClock_.start();

    if (stats_.active)
    {
        pollTimer_.start();
        fetchPlaylist();
    }
}

void HlsMonitor::stop()
{
    pollTimer_.stop();

    if (reply_)
    {
        reply_->abort();
        reply_->deleteLater();
        reply_ = nullptr;
    }

    stats_ = Stats{};
    sourceUrl_ = QUrl();
    mediaUrl_ = QUrl();

    lastSegmentSeenClockMs_ = -1;
    publishIntervalSumMs_ = 0.0;
    publishIntervalSamples_ = 0;
}

HlsMonitor::Stats HlsMonitor::stats() const
{
    Stats out = stats_;

    if (lastSegmentSeenClockMs_ >= 0 && monitorClock_.isValid())
    {
        out.segmentAgeMs =
            static_cast<double>(
                monitorClock_.elapsed() - lastSegmentSeenClockMs_
            );
    }

    return out;
}

void HlsMonitor::fetchPlaylist()
{
    if (reply_)
        return;

    const QUrl requestUrl =
        mediaUrl_.isValid() ? mediaUrl_ : sourceUrl_;

    if (!requestUrl.isValid())
        return;

    QNetworkRequest request(requestUrl);

    request.setHeader(
        QNetworkRequest::UserAgentHeader,
        "StreamScope/0.6.0 HLS timing monitor"
    );

    request.setAttribute(
        QNetworkRequest::RedirectPolicyAttribute,
        QNetworkRequest::NoLessSafeRedirectPolicy
    );

    requestTimer_.restart();
    reply_ = network_.get(request);

    connect(
        reply_,
        &QNetworkReply::finished,
        this,
        &HlsMonitor::onReplyFinished
    );

    ++stats_.playlistRequests;
}

void HlsMonitor::onReplyFinished()
{
    if (!reply_)
        return;

    QNetworkReply* finished = reply_;
    reply_ = nullptr;

    stats_.playlistFetchMs =
        static_cast<double>(requestTimer_.elapsed());

    stats_.httpStatus =
        finished->attribute(
            QNetworkRequest::HttpStatusCodeAttribute
        ).toInt();

    const QUrl requestUrl = finished->url();

    if (finished->error() != QNetworkReply::NoError)
    {
        ++stats_.playlistErrors;

        emit statusMessage(
            QString("HLS monitor: playlist request error: %1")
                .arg(finished->errorString())
        );

        finished->deleteLater();
        return;
    }

    const QByteArray body = finished->readAll();
    finished->deleteLater();

    parsePlaylist(body, requestUrl);
}

void HlsMonitor::parsePlaylist(
    const QByteArray& body,
    const QUrl& requestUrl)
{
    const QStringList rawLines =
        QString::fromUtf8(body).split(
            QRegularExpression("[\\r\\n]+"),
            Qt::SkipEmptyParts
        );

    QStringList lines;
    lines.reserve(rawLines.size());

    for (const QString& raw : rawLines)
        lines.push_back(raw.trimmed());

    bool master = false;

    for (const QString& line : lines)
    {
        if (line.startsWith(
                "#EXT-X-STREAM-INF",
                Qt::CaseInsensitive))
        {
            master = true;
            break;
        }
    }

    if (master)
    {
        stats_.masterPlaylist = true;

        for (int i = 0; i + 1 < lines.size(); ++i)
        {
            if (!lines.at(i).startsWith(
                    "#EXT-X-STREAM-INF",
                    Qt::CaseInsensitive))
            {
                continue;
            }

            for (int j = i + 1; j < lines.size(); ++j)
            {
                if (lines.at(j).startsWith("#"))
                    continue;

                const QUrl candidate =
                    requestUrl.resolved(QUrl(lines.at(j)));

                if (candidate.isValid() && candidate != mediaUrl_)
                {
                    mediaUrl_ = candidate;
                    stats_.mediaUrl = mediaUrl_;

                    emit statusMessage(
                        QString("HLS monitor: selected media playlist %1")
                            .arg(mediaUrl_.toString())
                    );
                }

                QTimer::singleShot(
                    0,
                    this,
                    &HlsMonitor::fetchPlaylist
                );

                return;
            }
        }

        return;
    }

    parseMediaPlaylist(lines, requestUrl);
}

void HlsMonitor::parseMediaPlaylist(
    const QStringList& lines,
    const QUrl& requestUrl)
{
    stats_.mediaPlaylist = true;
    stats_.mediaUrl = requestUrl;

    qint64 mediaSequence = -1;
    double targetDuration = 0.0;

    struct Segment
    {
        double durationSec = 0.0;
        QString uri;
        int index = 0;
    };

    QList<Segment> segments;

    double pendingDuration = -1.0;
    int segmentIndex = 0;

    for (const QString& line : lines)
    {
        if (line.startsWith(
                "#EXT-X-MEDIA-SEQUENCE:",
                Qt::CaseInsensitive))
        {
            bool ok = false;
            const qint64 value =
                line.section(':', 1).trimmed().toLongLong(&ok);

            if (ok)
                mediaSequence = value;

            continue;
        }

        if (line.startsWith(
                "#EXT-X-TARGETDURATION:",
                Qt::CaseInsensitive))
        {
            bool ok = false;
            const double value =
                line.section(':', 1).trimmed().toDouble(&ok);

            if (ok)
                targetDuration = value;

            continue;
        }

        if (line.startsWith(
                "#EXTINF:",
                Qt::CaseInsensitive))
        {
            bool ok = false;
            QString value = line.section(':', 1);
            value = value.section(',', 0, 0);

            pendingDuration = value.trimmed().toDouble(&ok);

            if (!ok)
                pendingDuration = -1.0;

            continue;
        }

        if (line.startsWith("#"))
            continue;

        if (pendingDuration >= 0.0)
        {
            Segment segment;
            segment.durationSec = pendingDuration;
            segment.uri = requestUrl.resolved(QUrl(line)).toString();
            segment.index = segmentIndex++;

            segments.push_back(segment);
            pendingDuration = -1.0;
        }
    }

    stats_.mediaSequence = mediaSequence;
    stats_.targetDurationSec = targetDuration;

    if (segments.isEmpty())
        return;

    const Segment& last = segments.constLast();

    qint64 lastSequence = -1;

    if (mediaSequence >= 0)
        lastSequence = mediaSequence + last.index;

    const bool changed =
        last.uri != stats_.lastSegmentUri ||
        (
            lastSequence >= 0 &&
            lastSequence != stats_.lastSegmentSequence
        );

    stats_.lastSegmentDurationSec = last.durationSec;

    if (!changed)
        return;

    const qint64 nowMs = monitorClock_.elapsed();

    if (lastSegmentSeenClockMs_ >= 0)
    {
        const double observed =
            static_cast<double>(nowMs - lastSegmentSeenClockMs_);

        stats_.observedPublishIntervalMs = observed;

        publishIntervalSumMs_ += observed;
        ++publishIntervalSamples_;

        stats_.averagePublishIntervalMs =
            publishIntervalSumMs_ /
            static_cast<double>(publishIntervalSamples_);

        stats_.publishDriftMs =
            observed - (last.durationSec * 1000.0);
    }

    lastSegmentSeenClockMs_ = nowMs;

    stats_.lastSegmentUri = last.uri;
    stats_.lastSegmentSequence = lastSequence;

    ++stats_.segmentChanges;
}
