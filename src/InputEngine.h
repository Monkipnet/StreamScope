#pragma once

#include <QObject>
#include <QMutex>
#include <QTimer>
#include <QString>

#include "HlsTsSource.h"

#include <gst/gst.h>
#include <gst/app/gstappsink.h>

class InputEngine final : public QObject
{
    Q_OBJECT

public:
    enum class Protocol
    {
        Unknown,
        UDP,
        SRT,
        HTTP,
        HLS
    };

    struct RuntimeInfo
    {
        Protocol protocol = Protocol::Unknown;
        QString protocolName;
        QString uri;
        bool running = false;
        bool connected = false;
        qint64 lastReceiveNs = 0;
        quint64 reconnects = 0;
        qint64 downtimeMs = 0;

        quint64 totalBytesReceived = 0;
        quint64 chunksReceived = 0;
        quint64 lastChunkBytes = 0;
        quint64 maxChunkBytes = 0;
        quint64 minChunkBytes = 0;

        bool secureHttp = false;
        bool isMulticast = false;
        bool isHls = false;

        QString sourceMode;
        int latencyHintMs = -1;

        bool srtStatsAvailable = false;
        quint64 srtBytesReceivedTotal = 0;

        qint64 srtPacketsReceived = -1;
        qint64 srtPacketsLost = -1;
        qint64 srtPacketsRetransmitted = -1;
        qint64 srtPacketsDropped = -1;

        quint64 srtBytesLost = 0;
        quint64 srtBytesRetransmitted = 0;
        quint64 srtBytesDropped = 0;

        double srtReceiveRateMbps = -1.0;
        double srtRttMs = -1.0;
        double srtBandwidthMbps = -1.0;
        int srtNegotiatedLatencyMs = -1;

        QString srtStatsText;
    };

    explicit InputEngine(QObject* parent = nullptr);
    ~InputEngine() override;

    bool start(const QString& uri);
    void stop();

    bool isRunning() const noexcept;
    QString currentUri() const;
    RuntimeInfo runtimeInfo() const;

    static QString protocolName(Protocol protocol);

signals:
    void dataReceived(const QByteArray& data, qint64 arrivalNs);
    void statusMessage(const QString& text);
    void errorMessage(const QString& text);
    void runningChanged(bool running);
    void sourceDiscontinuity();

private slots:
    void pollBus();

private:
    static GstFlowReturn onNewSample(GstAppSink* sink, gpointer userData);

    static Protocol detectProtocol(const QString& uri);
    static QString gstQuote(const QString& value);
    static bool isMulticastAddress(const QString& host);

    QString buildPipeline(
        const QString& uri,
        Protocol* protocolOut
    ) const;

    bool startTransport(const QString& uri);
    void stopTransport();
    void scheduleReconnect();
    void watchdog();
    void cleanup();
    void resetRuntimeInfo(const QString& uri, Protocol protocol);
    void updateNativeStats();

    mutable QMutex mutex_;
    RuntimeInfo info_;

    GstElement* pipeline_ = nullptr;
    GstElement* sourceElement_ = nullptr;
    GstElement* appSinkElement_ = nullptr;
    GstBus* bus_ = nullptr;

    QTimer busTimer_, retryTimer_, watchdogTimer_;
    bool wanted_ = false;
    int retryMs_ = 2000;
    qint64 attemptNs_ = 0, outageNs_ = 0;
    QString wantedUri_;
    HlsTsSource hlsSource_;
};
