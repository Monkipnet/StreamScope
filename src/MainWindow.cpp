#include "MainWindow.h"

#include <gst/gst.h>

#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle("StreamScope 0.1");
    resize(900, 600);

    auto* central = new QWidget(this);
    auto* mainLayout = new QVBoxLayout(central);

    auto* title = new QLabel(
        "<h2>StreamScope</h2>"
        "<p>UDP / HTTP / HLS / SRT / MPEG-TS Analyzer</p>",
        central
    );

    mainLayout->addWidget(title);

    auto* inputLayout = new QHBoxLayout();

    urlEdit_ = new QLineEdit(central);
    urlEdit_->setPlaceholderText(
        "udp://239.1.1.1:1234   |   "
        "srt://192.168.1.10:5900   |   "
        "https://server/stream.m3u8"
    );

    startButton_ = new QPushButton("Check input", central);

    inputLayout->addWidget(urlEdit_, 1);
    inputLayout->addWidget(startButton_);

    mainLayout->addLayout(inputLayout);

    gstVersionLabel_ = new QLabel(central);
    mainLayout->addWidget(gstVersionLabel_);

    log_ = new QPlainTextEdit(central);
    log_->setReadOnly(true);
    mainLayout->addWidget(log_, 1);

    setCentralWidget(central);

    connect(
        startButton_,
        &QPushButton::clicked,
        this,
        &MainWindow::checkInput
    );

    const gchar* gstVersion = gst_version_string();

    gstVersionLabel_->setText(
        QString("GStreamer: %1").arg(gstVersion)
    );

    appendStatus("StreamScope started.");
    checkGStreamerPlugins();
}

void MainWindow::appendStatus(const QString& text)
{
    const QString timestamp =
        QDateTime::currentDateTime().toString("HH:mm:ss.zzz");

    log_->appendPlainText(
        QString("[%1] %2").arg(timestamp, text)
    );
}

void MainWindow::checkGStreamerPlugins()
{
    struct PluginCheck
    {
        const char* element;
        const char* description;
    };

    const PluginCheck plugins[] = {
        {"udpsrc",       "UDP input"},
        {"souphttpsrc",  "HTTP/HTTPS input"},
        {"hlsdemux",     "HLS input"},
        {"srtclientsrc", "SRT input"},
        {"tsparse",      "MPEG-TS parser"},
        {"tsdemux",      "MPEG-TS demux"},
        {"mpegtsmux",    "MPEG-TS mux"}
    };

    appendStatus("Checking GStreamer elements...");

    for (const auto& plugin : plugins)
    {
        GstElementFactory* factory =
            gst_element_factory_find(plugin.element);

        if (factory)
        {
            appendStatus(
                QString("%1 [%2] : OK")
                    .arg(plugin.description)
                    .arg(plugin.element)
            );

            gst_object_unref(factory);
        }
        else
        {
            appendStatus(
                QString("%1 [%2] : MISSING")
                    .arg(plugin.description)
                    .arg(plugin.element)
            );
        }
    }
}

void MainWindow::checkInput()
{
    const QString uri = urlEdit_->text().trimmed();

    if (uri.isEmpty())
    {
        appendStatus("Input URL is empty.");
        return;
    }

    QString protocol = "unknown";

    if (uri.startsWith("udp://", Qt::CaseInsensitive))
        protocol = "UDP";
    else if (uri.startsWith("srt://", Qt::CaseInsensitive))
        protocol = "SRT";
    else if (uri.startsWith("http://", Qt::CaseInsensitive))
        protocol = "HTTP";
    else if (uri.startsWith("https://", Qt::CaseInsensitive))
    {
        if (uri.contains(".m3u8", Qt::CaseInsensitive))
            protocol = "HLS";
        else
            protocol = "HTTP/HTTPS";
    }

    appendStatus(
        QString("Input: %1").arg(uri)
    );

    appendStatus(
        QString("Detected protocol: %1").arg(protocol)
    );
}
