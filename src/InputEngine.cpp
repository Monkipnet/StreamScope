#include "InputEngine.h"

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

QString InputEngine::gstQuote(const QString& value)
{
    QString escaped = value;
    escaped.replace("\\", "\\\\");
    escaped.replace("\"", "\\\"");
    return QString("\"%1\"").arg(escaped);
}

QString InputEngine::buildPipeline(const QString& uri, QString* protocol) const
{
    const QString lower = uri.toLower();

    const QString sink =
        "queue max-size-time=3000000000 max-size-bytes=33554432 max-size-buffers=0 "
        "! appsink name=analysis_sink emit-signals=true sync=false "
        "max-buffers=256 drop=false";

    if (lower.startsWith("udp://"))
    {
        if (protocol)
            *protocol = "UDP";

        return QString(
            "udpsrc uri=%1 buffer-size=8388608 do-timestamp=true ! %2"
        ).arg(gstQuote(uri), sink);
    }

    if (lower.startsWith("srt://"))
    {
        if (protocol)
            *protocol = "SRT";

        return QString(
            "srtclientsrc uri=%1 poll-timeout=1000 do-timestamp=true ! %2"
        ).arg(gstQuote(uri), sink);
    }

    if (lower.startsWith("http://") || lower.startsWith("https://"))
    {
        if (lower.contains(".m3u8"))
        {
            if (protocol)
                *protocol = "HLS";

            // hlsdemux has a dynamic source pad; gst_parse_launch installs
            // delayed linking for this form.
            return QString(
                "souphttpsrc location=%1 ! hlsdemux name=h "
                "h. ! %2"
            ).arg(gstQuote(uri), sink);
        }

        if (protocol)
            *protocol = "HTTP/HTTPS";

        return QString(
            "souphttpsrc location=%1 ! %2"
        ).arg(gstQuote(uri), sink);
    }

    if (protocol)
        *protocol = "UNKNOWN";

    return {};
}

bool InputEngine::start(const QString& uri)
{
    stop();

    QString protocol;
    const QString pipelineDescription = buildPipeline(uri.trimmed(), &protocol);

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

    currentUri_ = uri.trimmed();
    running_ = true;
    busTimer_.start();

    emit statusMessage(
        QString("Input started: %1 (%2)")
            .arg(currentUri_, protocol)
    );
    emit runningChanged(true);

    return true;
}

void InputEngine::stop()
{
    if (!pipeline_ && !running_)
        return;

    busTimer_.stop();

    if (pipeline_)
        gst_element_set_state(pipeline_, GST_STATE_NULL);

    cleanup();

    if (running_)
    {
        running_ = false;
        emit runningChanged(false);
        emit statusMessage("Input stopped.");
    }

    currentUri_.clear();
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
