#pragma once

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QStringList>
#include <QUrl>

class QNetworkReply;

class HlsMonitor final : public QObject
{
    Q_OBJECT

public:
    struct Stats
    {
        bool active = false;
        bool masterPlaylist = false;
        bool mediaPlaylist = false;

        QUrl sourceUrl;
        QUrl mediaUrl;
        QString lastSegmentUri;

        int httpStatus = 0;
        quint64 playlistRequests = 0;
        quint64 playlistErrors = 0;

        double playlistFetchMs = 0.0;
        double targetDurationSec = 0.0;
        double lastSegmentDurationSec = 0.0;

        qint64 mediaSequence = -1;
        qint64 lastSegmentSequence = -1;
        quint64 segmentChanges = 0;

        double observedPublishIntervalMs = 0.0;
        double averagePublishIntervalMs = 0.0;
        double publishDriftMs = 0.0;
        double segmentAgeMs = 0.0;
    };

    explicit HlsMonitor(QObject* parent = nullptr);

    void start(const QString& url);
    void stop();
    Stats stats() const;

signals:
    void statusMessage(const QString& text);

private slots:
    void fetchPlaylist();
    void onReplyFinished();

private:
    void parsePlaylist(const QByteArray& body, const QUrl& requestUrl);
    void parseMediaPlaylist(const QStringList& lines, const QUrl& requestUrl);

    QNetworkAccessManager network_;
    QTimer pollTimer_;
    QNetworkReply* reply_ = nullptr;

    QUrl sourceUrl_;
    QUrl mediaUrl_;

    QElapsedTimer requestTimer_;
    QElapsedTimer monitorClock_;

    Stats stats_;

    qint64 lastSegmentSeenClockMs_ = -1;
    double publishIntervalSumMs_ = 0.0;
    quint64 publishIntervalSamples_ = 0;
};
