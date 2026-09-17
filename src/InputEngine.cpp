#include "InputEngine.h"

#include <QHostAddress>
#include <QMutexLocker>
#include <QUrl>
#include <QUrlQuery>

#include <chrono>

InputEngine::InputEngine(QObject* parent)
    : QObject(parent)
{
    busTimer_.setInterval(100);
    connect(&busTimer_, &QTimer::timeout, this, &InputEngine::pollBus);
}

InputEngine::~InputEngine()
{
    stop();
}

bool InputEngine::isRunning() const noexcept
{
    QMutexLocker locker(&mutex_);
    return info_.running;
}

QString InputEngine::currentUri() const
{
    QMutexLocker locker(&mutex_);
    return info_.uri;
}

InputEngine::RuntimeInfo InputEngine::runtimeInfo() const
{
    QMutexLocker locker(&mutex_);
    return info_;
}

QString InputEngine::protocolName(Protocol protocol)
{
    switch (protocol)
    {
    case Protocol::UDP:  return "UDP";
    case Protocol::SRT:  return "SRT";
    case Protocol::HTTP: return "HTTP/HTTPS";
    case Protocol::HLS:  return "HLS";
    default:             return "UNKNOWN";
    }
}

InputEngine::Protocol InputEngine::detectProtocol(const QString& uri)
{
    const QString lower = uri.toLower();

    if (lower.startsWith("udp://"))
        return Protocol::UDP;

    if (lower.startsWith("srt://"))
        return Protocol::SRT;

    if (lower.startsWith("http://") || lower.startsWith("https://"))
    {
        if (lower.contains(".m3u8"))
            return Protocol::HLS;

        return Protocol::HTTP;
    }

    return Protocol::Unknown;
}

QString InputEngine::gstQuote(const QString& value)
{
    QString escaped = value;
    escaped.replace("\\", "\\\\");
    escaped.replace("\"", "\\\"");
    return QString("\"%1\"").arg(escaped);
}

bool InputEngine::isMulticastAddress(const QString& host)
{
    QHostAddress address;
    if (!address.setAddress(host))
        return false;

    const quint32 ip = address.toIPv4Address();
    if (ip == 0)
        return false;

    const quint8 firstOctet = static_cast<quint8>((ip >> 24) & 0xFF);
    return firstOctet >= 224 && firstOctet <= 239;
}

QString InputEngine::buildPipeline(
    const QString& uri,
    Protocol* protocolOut) const
{
    const Protocol protocol = detectProtocol(uri);
    if (protocolOut)
        *protocolOut = protocol;

    const QString sink =
        "queue max-size-time=3000000000 max-size-bytes=33554432 max-size-buffers=0 "
        "! appsink name=analysis_sink emit-signals=true sync=false "
        "max-buffers=256 drop=false";

    switch (protocol)
    {
    case Protocol::UDP:
        return QString(
            "udpsrc uri=%1 buffer-size=8388608 do-timestamp=true ! %2"
        ).arg(gstQuote(uri), sink);

    case Protocol::SRT:
        return QString(
            "srtclientsrc uri=%1 poll-timeout=1000 do-timestamp=true ! %2"
        ).arg(gstQuote(uri), sink);

    case Protocol::HLS:
        return QString(
            "souphttpsrc location=%1 ! hlsdemux name=h h. ! %2"
        ).arg(gstQuote(uri), sink);

    case Protocol::HTTP:
        return QString(
            "souphttpsrc location=%1 ! %2"
        ).arg(gstQuote(uri), sink);

    default:
        return {};
    }
}

void InputEngine::resetRuntimeInfo(const QString& uri, Protocol protocol)
{
    QMutexLocker locker(&mutex_);

    info_ = RuntimeInfo{};
    info_.protocol = protocol;
    info_.protocolName = protocolName(protocol);
    info_.uri = uri;
    info_.running = false;

    const QUrl url(uri);
    info_.secureHttp = url.scheme().compare("https", Qt::CaseInsensitive) == 0;
    info_.isHls = protocol == Protocol::HLS;
    info_.isMulticast = isMulticastAddress(url.host());

    const QUrlQuery query(url);

    const QString mode = query.queryItemValue("mode");
    if (!mode.isEmpty())
        info_.sourceMode = mode;

    const QString latencyValue = query.queryItemValue("latency");
    if (!latencyValue.isEmpty())
    {
        bool ok = false;
        const int latency = latencyValue.toInt(&ok);
        if (ok)
            info_.latencyHintMs = latency;
    }
}

bool InputEngine::start(const QString& uri)
{
    stop();

    Protocol protocol = Protocol::Unknown;
    const QString trimmed = uri.trimmed();
    const QString pipelineDescription = buildPipeline(trimmed, &protocol);

    if (pipelineDescription.isEmpty())
    {
        emit errorMessage(
            "Unsupported URL. Use udp://, srt://, http:// or https://."
        );
        return false;
    }

    resetRuntimeInfo(trimmed, protocol);

    GError* error = nullptr;
    pipeline_ = gst_parse_launch(
        pipelineDescription.toUtf8().constData(),
        &error
    );

    if (!pipeline_)
    {
        const QString message = error
            ? QString::fromUtf8(error->message)
            : QString("Unknown GStreamer parse error.");

        if (error)
            g_error_free(error);

        emit errorMessage(QString("Pipeline creation failed: %1").arg(message));
        cleanup();
        return false;
    }

    if (error)
    {
        emit statusMessage(
            QString("GStreamer pipeline warning: %1")
                .arg(QString::fromUtf8(error->message))
        );
        g_error_free(error);
    }

    appSinkElement_ = gst_bin_get_by_name(
        GST_BIN(pipeline_),
        "analysis_sink"
    );

    if (!appSinkElement_)
    {
        emit errorMessage("Internal error: appsink was not created.");
        cleanup();
        return false;
    }

    auto* appSink = GST_APP_SINK(appSinkElement_);
    gst_app_sink_set_emit_signals(appSink, TRUE);

    g_signal_connect(
        appSinkElement_,
        "new-sample",
        G_CALLBACK(&InputEngine::onNewSample),
        this
    );

    bus_ = gst_element_get_bus(pipeline_);

    const GstStateChangeReturn stateResult =
        gst_element_set_state(pipeline_, GST_STATE_PLAYING);

    if (stateResult == GST_STATE_CHANGE_FAILURE)
    {
        emit errorMessage("GStreamer failed to enter PLAYING state.");
        cleanup();
        return false;
    }

    {
        QMutexLocker locker(&mutex_);
        info_.running = true;
    }

    busTimer_.start();

    emit statusMessage(
        QString("Input started: %1 (%2)")
            .arg(trimmed, protocolName(protocol))
    );
    emit runningChanged(true);

    return true;
}

void InputEngine::stop()
{
    bool wasRunning = false;

    {
        QMutexLocker locker(&mutex_);
        wasRunning = info_.running;
    }

    busTimer_.stop();

    if (pipeline_)
        gst_element_set_state(pipeline_, GST_STATE_NULL);

    cleanup();

    {
        QMutexLocker locker(&mutex_);
        info_.running = false;
    }

    if (wasRunning)
    {
        emit runningChanged(false);
        emit statusMessage("Input stopped.");
    }
}

void InputEngine::cleanup()
{
    if (appSinkElement_)
    {
        gst_object_unref(appSinkElement_);
        appSinkElement_ = nullptr;
    }

    if (bus_)
    {
        gst_object_unref(bus_);
        bus_ = nullptr;
    }

    if (pipeline_)
    {
        gst_object_unref(pipeline_);
        pipeline_ = nullptr;
    }
}

GstFlowReturn InputEngine::onNewSample(GstAppSink* sink, gpointer userData)
{
    auto* self = static_cast<InputEngine*>(userData);

    GstSample* sample = gst_app_sink_pull_sample(sink);
    if (!sample)
        return GST_FLOW_EOS;

    GstBuffer* buffer = gst_sample_get_buffer(sample);

    if (buffer)
    {
        GstMapInfo mapInfo{};

        if (gst_buffer_map(buffer, &mapInfo, GST_MAP_READ))
        {
            QByteArray data(
                reinterpret_cast<const char*>(mapInfo.data),
                static_cast<qsizetype>(mapInfo.size)
            );

            {
                QMutexLocker locker(&self->mutex_);
                self->info_.chunksReceived += 1;
                self->info_.lastChunkBytes = static_cast<quint64>(mapInfo.size);
                self->info_.maxChunkBytes = qMax(
                    self->info_.maxChunkBytes,
                    static_cast<quint64>(mapInfo.size)
                );
                self->info_.totalBytesReceived += static_cast<quint64>(mapInfo.size);
            }

            const auto now =
                std::chrono::steady_clock::now().time_since_epoch();

            const qint64 arrivalNs =
                std::chrono::duration_cast<std::chrono::nanoseconds>(now)
                    .count();

            emit self->dataReceived(data, arrivalNs);

            gst_buffer_unmap(buffer, &mapInfo);
        }
    }

    gst_sample_unref(sample);
    return GST_FLOW_OK;
}

void InputEngine::pollBus()
{
    if (!bus_)
        return;

    while (GstMessage* message = gst_bus_pop(bus_))
    {
        switch (GST_MESSAGE_TYPE(message))
        {
        case GST_MESSAGE_ERROR:
        {
            GError* error = nullptr;
            gchar* debug = nullptr;

            gst_message_parse_error(message, &error, &debug);

            const QString messageText = error
                ? QString::fromUtf8(error->message)
                : QString("Unknown GStreamer error.");

            QString full = QString("GStreamer ERROR: %1").arg(messageText);

            if (debug && *debug)
                full += QString(" | %1").arg(QString::fromUtf8(debug));

            if (error)
                g_error_free(error);
            if (debug)
                g_free(debug);

            emit errorMessage(full);
            gst_message_unref(message);
            stop();
            return;
        }

        case GST_MESSAGE_WARNING:
        {
            GError* error = nullptr;
            gchar* debug = nullptr;

            gst_message_parse_warning(message, &error, &debug);

            const QString messageText = error
                ? QString::fromUtf8(error->message)
                : QString("Unknown GStreamer warning.");

            emit statusMessage(
                QString("GStreamer warning: %1").arg(messageText)
            );

            if (error)
                g_error_free(error);
            if (debug)
                g_free(debug);
            break;
        }

        case GST_MESSAGE_EOS:
            emit statusMessage("End of stream.");
            gst_message_unref(message);
            stop();
            return;

        default:
            break;
        }

        gst_message_unref(message);
    }
}
