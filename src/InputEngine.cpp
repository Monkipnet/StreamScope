#include "InputEngine.h"

#include <QHostAddress>
#include <QMutexLocker>
#include <QUrl>
#include <QUrlQuery>

#include <chrono>

namespace
{
qint64 steadyNowNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool getStructureDouble(
    const GstStructure* structure,
    const char* name,
    double* output)
{
    if (!structure || !output)
        return false;

    gdouble value = 0.0;

    if (gst_structure_get_double(structure, name, &value))
    {
        *output = value;
        return true;
    }

    gint intValue = 0;
    if (gst_structure_get_int(structure, name, &intValue))
    {
        *output = static_cast<double>(intValue);
        return true;
    }

    guint uintValue = 0;
    if (gst_structure_get_uint(structure, name, &uintValue))
    {
        *output = static_cast<double>(uintValue);
        return true;
    }

    return false;
}

bool getStructureUInt64(
    const GstStructure* structure,
    const char* name,
    quint64* output)
{
    if (!structure || !output)
        return false;

    guint64 value = 0;

    if (gst_structure_get_uint64(structure, name, &value))
    {
        *output = static_cast<quint64>(value);
        return true;
    }

    guint uintValue = 0;
    if (gst_structure_get_uint(structure, name, &uintValue))
    {
        *output = static_cast<quint64>(uintValue);
        return true;
    }

    return false;
}

bool getStructureInt64(
    const GstStructure* structure,
    const char* name,
    qint64* output)
{
    if (!structure || !output)
        return false;

    gint64 value64 = 0;

    if (gst_structure_get_int64(structure, name, &value64))
    {
        *output = static_cast<qint64>(value64);
        return true;
    }

    gint value = 0;

    if (gst_structure_get_int(structure, name, &value))
    {
        *output = static_cast<qint64>(value);
        return true;
    }

    guint uintValue = 0;

    if (gst_structure_get_uint(structure, name, &uintValue))
    {
        *output = static_cast<qint64>(uintValue);
        return true;
    }

    return false;
}
}

InputEngine::InputEngine(QObject* parent)
    : QObject(parent)
{
    retryTimer_.setSingleShot(true);
    watchdogTimer_.setInterval(500);
    connect(&watchdogTimer_, &QTimer::timeout, this, &InputEngine::watchdog);
    connect(&retryTimer_, &QTimer::timeout, this, [this] {
        if (!wanted_) return;
        attemptNs_ = steadyNowNs();
        { QMutexLocker lock(&mutex_); ++info_.reconnects; }
        if (!startTransport(wantedUri_)) scheduleReconnect();
    });
    busTimer_.setInterval(250);
    connect(&busTimer_, &QTimer::timeout, this, &InputEngine::pollBus);

    connect(&hlsSource_, &HlsTsSource::dataReceived, this,
            [this](const QByteArray& data, qint64 arrivalNs)
            {
                if (!isRunning())
                    return;
                const quint64 size = static_cast<quint64>(data.size());
                {
                    QMutexLocker locker(&mutex_);
                    info_.chunksReceived += 1;
                     info_.lastReceiveNs = arrivalNs;
                     info_.connected = true;
                    info_.lastChunkBytes = size;
                    info_.maxChunkBytes = qMax(info_.maxChunkBytes, size);
                    if (info_.minChunkBytes == 0)
                        info_.minChunkBytes = size;
                    else
                        info_.minChunkBytes = qMin(info_.minChunkBytes, size);
                    info_.totalBytesReceived += size;
                }
                emit dataReceived(data, arrivalNs);
            });
    connect(&hlsSource_, &HlsTsSource::statusMessage,
            this, &InputEngine::statusMessage);
    connect(&hlsSource_, &HlsTsSource::errorMessage,
            this, &InputEngine::errorMessage);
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
            "udpsrc name=input_source uri=%1 "
            "buffer-size=8388608 do-timestamp=true ! %2"
        ).arg(gstQuote(uri), sink);

    case Protocol::SRT:
        return QString(
            "srtclientsrc name=input_source uri=%1 "
            "poll-timeout=1000 do-timestamp=true ! %2"
        ).arg(gstQuote(uri), sink);

    case Protocol::HLS:
        // HLS is downloaded as raw MPEG-TS in HlsTsSource, not GStreamer.
        return {};

    case Protocol::HTTP:
        return QString(
            "souphttpsrc name=input_source location=%1 ! %2"
        ).arg(gstQuote(uri), sink);

    default:
        return {};
    }
}

void InputEngine::resetRuntimeInfo(
    const QString& uri,
    Protocol protocol)
{
    QMutexLocker locker(&mutex_);

    info_ = RuntimeInfo{};
    info_.protocol = protocol;
    info_.protocolName = protocolName(protocol);
    info_.uri = uri;
    info_.running = false;

    const QUrl url(uri);
    info_.secureHttp =
        url.scheme().compare("https", Qt::CaseInsensitive) == 0;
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
    const QString trimmed = uri.trimmed();
    const auto protocol = detectProtocol(trimmed);
    if (protocol == Protocol::Unknown || !QUrl(trimmed).isValid()) { emit errorMessage("Unsupported or invalid URL."); return false; }
    resetRuntimeInfo(trimmed, protocol);
    wanted_ = true;
    wantedUri_ = trimmed;
    retryMs_ = 2000;
    attemptNs_ = outageNs_ = steadyNowNs();
    { QMutexLocker lock(&mutex_); info_.running = true; }
    emit runningChanged(true);
    watchdogTimer_.start();
    if (!startTransport(trimmed)) scheduleReconnect();
    return true;
}

bool InputEngine::startTransport(const QString& uri)
{
    Protocol protocol = Protocol::Unknown;
    const QString trimmed = uri.trimmed();

    if (detectProtocol(trimmed) == Protocol::HLS)
    {
        if (!hlsSource_.start(QUrl(trimmed)))
        {
            return false;
        }
        emit statusMessage(QString("Input started: %1 (HLS TS segments)")
                               .arg(trimmed));
        return true;
    }

    const QString pipelineDescription =
        buildPipeline(trimmed, &protocol);

    if (pipelineDescription.isEmpty())
    {
        emit errorMessage(
            "Unsupported URL. Use udp://, srt://, http:// or https://."
        );
        return false;
    }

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

        emit errorMessage(
            QString("Pipeline creation failed: %1").arg(message)
        );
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

    sourceElement_ = gst_bin_get_by_name(
        GST_BIN(pipeline_),
        "input_source"
    );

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
        gst_element_set_state(pipeline_, GST_STATE_NULL);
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
    return true;
}

void InputEngine::stopTransport()
{
    busTimer_.stop();
    hlsSource_.stop();
    if (pipeline_) gst_element_set_state(pipeline_, GST_STATE_NULL);
    cleanup();
    QMutexLocker lock(&mutex_);
    info_.connected = false;
    info_.lastReceiveNs = 0;
    info_.srtStatsAvailable = false;
}

void InputEngine::stop()
{
    const bool wasRunning = wanted_;
    wanted_ = false;
    retryTimer_.stop();
    watchdogTimer_.stop();
    stopTransport();
    {
        QMutexLocker lock(&mutex_);
        if (outageNs_ > 0) info_.downtimeMs += (steadyNowNs() - outageNs_) / 1000000;
        info_.running = false;
    }
    outageNs_ = 0;
    if (wasRunning) { emit runningChanged(false); emit statusMessage("Input stopped."); }
}

void InputEngine::scheduleReconnect()
{
    if (!wanted_ || retryTimer_.isActive()) return;
    stopTransport();
    emit sourceDiscontinuity();
    if (!outageNs_) outageNs_ = steadyNowNs();
    emit statusMessage(QString("Reconnecting in %1 ms").arg(retryMs_));
    retryTimer_.start(retryMs_);
    retryMs_ = qMin(30000, retryMs_ * 2);
}

void InputEngine::watchdog()
{
    if (!wanted_) return;
    const auto info = runtimeInfo();
    const auto now = steadyNowNs();
    if (info.connected && outageNs_)
    {
        { QMutexLocker lock(&mutex_); info_.downtimeMs += (now - outageNs_) / 1000000; }
        outageNs_ = 0;
        retryMs_ = 2000;
        emit statusMessage("Input receiving data.");
    }
    if (retryTimer_.isActive()) return;
    const auto last = info.lastReceiveNs > 0 ? info.lastReceiveNs : attemptNs_;
    const qint64 timeout = info.protocol == Protocol::HLS ? 60000000000LL : 5000000000LL;
    if (now - last > timeout) { emit errorMessage("Input watchdog: no data, restarting transport."); scheduleReconnect(); }
}

void InputEngine::cleanup()
{
    if (sourceElement_)
    {
        gst_object_unref(sourceElement_);
        sourceElement_ = nullptr;
    }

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

GstFlowReturn InputEngine::onNewSample(
    GstAppSink* sink,
    gpointer userData)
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

                const quint64 size =
                    static_cast<quint64>(mapInfo.size);

                self->info_.chunksReceived += 1;
                self->info_.lastReceiveNs = steadyNowNs();
                self->info_.connected = true;
                self->info_.lastChunkBytes = size;
                self->info_.maxChunkBytes =
                    qMax(self->info_.maxChunkBytes, size);

                if (self->info_.minChunkBytes == 0)
                    self->info_.minChunkBytes = size;
                else
                    self->info_.minChunkBytes =
                        qMin(self->info_.minChunkBytes, size);

                self->info_.totalBytesReceived += size;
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

void InputEngine::updateNativeStats()
{
    RuntimeInfo local = runtimeInfo();

    if (local.protocol != Protocol::SRT || !sourceElement_)
        return;

    if (!g_object_class_find_property(
            G_OBJECT_GET_CLASS(sourceElement_), "stats"))
        return;

    GstStructure* stats = nullptr;

    g_object_get(
        G_OBJECT(sourceElement_),
        "stats",
        &stats,
        nullptr
    );

    if (!stats)
        return;

    quint64 bytesReceivedTotal = 0;
    quint64 bytesReceived = 0;
    quint64 bytesLost = 0;
    quint64 bytesRetransmitted = 0;
    quint64 bytesDropped = 0;

    qint64 packetsReceived = -1;
    qint64 packetsLost = -1;
    qint64 packetsRetransmitted = -1;
    qint64 packetsDropped = -1;
    qint64 negotiatedLatency = -1;

    double receiveRate = -1.0;
    double rtt = -1.0;
    double bandwidth = -1.0;

    getStructureUInt64(
        stats,
        "bytes-received-total",
        &bytesReceivedTotal
    );

    getStructureUInt64(
        stats,
        "bytes-received",
        &bytesReceived
    );

    getStructureUInt64(
        stats,
        "bytes-received-lost",
        &bytesLost
    );

    getStructureUInt64(
        stats,
        "bytes-retransmitted",
        &bytesRetransmitted
    );

    getStructureUInt64(
        stats,
        "bytes-received-dropped",
        &bytesDropped
    );

    if (bytesDropped == 0)
    {
        getStructureUInt64(
            stats,
            "bytes-sent-dropped",
            &bytesDropped
        );
    }

    getStructureInt64(
        stats,
        "packets-received",
        &packetsReceived
    );

    getStructureInt64(
        stats,
        "packets-received-lost",
        &packetsLost
    );

    getStructureInt64(
        stats,
        "packets-retransmitted",
        &packetsRetransmitted
    );

    if (!getStructureInt64(
            stats,
            "packets-received-dropped",
            &packetsDropped))
    {
        getStructureInt64(
            stats,
            "packets-sent-dropped",
            &packetsDropped
        );
    }

    getStructureInt64(
        stats,
        "negotiated-latency-ms",
        &negotiatedLatency
    );

    getStructureDouble(
        stats,
        "receive-rate-mbps",
        &receiveRate
    );

    getStructureDouble(
        stats,
        "rtt-ms",
        &rtt
    );

    getStructureDouble(
        stats,
        "bandwidth-mbps",
        &bandwidth
    );

    gchar* text = gst_structure_to_string(stats);

    {
        QMutexLocker locker(&mutex_);

        info_.srtStatsAvailable = true;

        info_.srtBytesReceivedTotal =
            bytesReceivedTotal > 0
                ? bytesReceivedTotal
                : bytesReceived;

        info_.srtPacketsReceived = packetsReceived;
        info_.srtPacketsLost = packetsLost;
        info_.srtPacketsRetransmitted = packetsRetransmitted;
        info_.srtPacketsDropped = packetsDropped;

        info_.srtBytesLost = bytesLost;
        info_.srtBytesRetransmitted = bytesRetransmitted;
        info_.srtBytesDropped = bytesDropped;

        info_.srtReceiveRateMbps = receiveRate;
        info_.srtRttMs = rtt;
        info_.srtBandwidthMbps = bandwidth;
        info_.srtNegotiatedLatencyMs =
            static_cast<int>(negotiatedLatency);

        info_.srtStatsText =
            text ? QString::fromUtf8(text) : QString();
    }

    if (text)
        g_free(text);

    gst_structure_free(stats);
}

void InputEngine::pollBus()
{
    updateNativeStats();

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

            QString full =
                QString("GStreamer ERROR: %1").arg(messageText);

            if (debug && *debug)
                full += QString(" | %1").arg(QString::fromUtf8(debug));

            if (error)
                g_error_free(error);
            if (debug)
                g_free(debug);

            emit errorMessage(full);
            gst_message_unref(message);
            scheduleReconnect();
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
            scheduleReconnect();
            return;

        default:
            break;
        }

        gst_message_unref(message);
    }
}
