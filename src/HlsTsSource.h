#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QUrl>

class QNetworkReply;

// Downloads MPEG-TS HLS segments without hlsdemux/typefind. This preserves
// the original 188-byte transport stream for the existing TS analyzer.
// All callbacks run on this object's Qt thread.
class HlsTsSource final : public QObject
{
    Q_OBJECT

public:
    explicit HlsTsSource(QObject* parent = nullptr);
    ~HlsTsSource() override;

    bool start(const QUrl& url);
    void stop();

signals:
    void dataReceived(const QByteArray& data, qint64 arrivalNs);
    void statusMessage(const QString& text);
    void errorMessage(const QString& text);

private:
    struct Segment
    {
        qint64 sequence = -1;
        QUrl url;
    };

    void fetchPlaylist();
    void handlePlaylist(QNetworkReply* reply);
    void parsePlaylist(const QByteArray& content, const QUrl& baseUrl);
    void startNextSegment();
    void readSegment(QNetworkReply* reply);
    void finishSegment(QNetworkReply* reply);
    void deliverBytes(const QByteArray& data);
    static QNetworkRequest makeRequest(const QUrl& url);
    static int findTsSync(const QByteArray& data);

    QNetworkAccessManager network_;
    QTimer playlistTimer_;
    QNetworkReply* playlistReply_ = nullptr;
    QNetworkReply* segmentReply_ = nullptr;

    bool active_ = false;
    bool live_ = true;
    bool initialized_ = false;
    bool segmentVerified_ = false;
    bool segmentRejected_ = false;
    QUrl sourceUrl_;
    QUrl mediaUrl_;
    QQueue<Segment> pending_;
    QSet<QString> alreadyQueued_;
    QByteArray segmentProbe_;
    qint64 lastSequence_ = -1;
    int consecutivePlaylistFailures_ = 0;
};
