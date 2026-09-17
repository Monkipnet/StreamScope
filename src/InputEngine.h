#pragma once

#include <QObject>
#include <QMutex>
#include <QTimer>
#include <QString>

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

        quint64 totalBytesReceived = 0;
        quint64 chunksReceived = 0;
        quint64 lastChunkBytes = 0;
        quint64 maxChunkBytes = 0;

        bool secureHttp = false;
        bool isMulticast = false;
        bool isHls = false;

        QString sourceMode;
        int latencyHintMs = -1;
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

    void cleanup();
    void resetRuntimeInfo(const QString& uri, Protocol protocol);

    mutable QMutex mutex_;
    RuntimeInfo info_;

    GstElement* pipeline_ = nullptr;
    GstElement* appSinkElement_ = nullptr;
    GstBus* bus_ = nullptr;

    QTimer busTimer_;
};
