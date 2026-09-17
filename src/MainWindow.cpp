#include "MainWindow.h"

#include <gst/gst.h>

#include <QDateTime>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QWidget>

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    buildUi();

    connect(
        startButton_,
        &QPushButton::clicked,
        this,
        &MainWindow::startInput
    );

    connect(
        stopButton_,
        &QPushButton::clicked,
        this,
        &MainWindow::stopInput
    );

    connect(
        &input_,
        &InputEngine::dataReceived,
        this,
        &MainWindow::onDataReceived
    );

    connect(
        &input_,
        &InputEngine::statusMessage,
        this,
        &MainWindow::appendStatus
    );

    connect(
        &input_,
        &InputEngine::errorMessage,
        this,
        &MainWindow::appendError
    );

    connect(
        &input_,
        &InputEngine::runningChanged,
        this,
        &MainWindow::onRunningChanged
    );

    statsTimer_.setInterval(1000);
    connect(
        &statsTimer_,
        &QTimer::timeout,
        this,
        &MainWindow::updateStatistics
    );

    statsElapsed_.start();
    statsTimer_.start();

    gstVersionLabel_->setText(
        QString("GStreamer: %1").arg(gst_version_string())
    );

    appendStatus("StreamScope v0.2.1 started.");
    checkGStreamerPlugins();
}

void MainWindow::buildUi()
{
    setWindowTitle("StreamScope 0.2.1 - MPEG-TS Stream Analyzer");
    resize(1180, 780);

    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);

    auto* title = new QLabel(
        "<h2 style='margin:0'>StreamScope 0.2.1</h2>"
        "<div>UDP / HTTP / HLS / SRT / MPEG-TS Analyzer</div>",
        central
    );
    root->addWidget(title);

    auto* inputRow = new QHBoxLayout();

    urlEdit_ = new QLineEdit(central);
    urlEdit_->setPlaceholderText(
        "udp://236.1.1.1:20000 | "
        "srt://192.168.148.17:5900?mode=caller&latency=500 | "
        "http://server/live.ts | http://server/live.m3u8"
    );

    startButton_ = new QPushButton("Start", central);
    stopButton_ = new QPushButton("Stop", central);
    stopButton_->setEnabled(false);

    inputRow->addWidget(urlEdit_, 1);
    inputRow->addWidget(startButton_);
    inputRow->addWidget(stopButton_);
    root->addLayout(inputRow);

    auto* statusRow = new QHBoxLayout();

    stateLabel_ = new QLabel("State: STOPPED", central);
    gstVersionLabel_ = new QLabel(central);

    statusRow->addWidget(stateLabel_);
    statusRow->addStretch(1);
    statusRow->addWidget(gstVersionLabel_);

    root->addLayout(statusRow);

    auto* statsBox = new QGroupBox("Live MPEG-TS statistics", central);
    auto* statsLayout = new QFormLayout(statsBox);

    bitrateValue_ = new QLabel("0.000 Mbps", statsBox);
    packetValue_ = new QLabel("0", statsBox);
    ccValue_ = new QLabel("0", statsBox);
    teiValue_ = new QLabel("0", statsBox);
    syncValue_ = new QLabel("0", statsBox);
    gapValue_ = new QLabel("0.000 ms", statsBox);
    gapCountersValue_ = new QLabel(">50: 0   >100: 0   >250: 0", statsBox);

    statsLayout->addRow("Total bitrate:", bitrateValue_);
    statsLayout->addRow("TS packets:", packetValue_);
    statsLayout->addRow("CC errors:", ccValue_);
    statsLayout->addRow("TEI errors:", teiValue_);
    statsLayout->addRow("Sync losses:", syncValue_);
    statsLayout->addRow("Max input gap:", gapValue_);
    statsLayout->addRow("Input gaps (ms):", gapCountersValue_);

    root->addWidget(statsBox);

    auto* splitter = new QSplitter(Qt::Vertical, central);

    pidTable_ = new QTableWidget(splitter);
    pidTable_->setColumnCount(7);
    pidTable_->setHorizontalHeaderLabels({
        "PID",
        "Type",
        "Packets",
        "Bitrate Mbps",
        "CC Errors",
        "TEI",
        "PCR"
    });

    pidTable_->horizontalHeader()->setSectionResizeMode(
        1,
        QHeaderView::Stretch
    );

    pidTable_->setAlternatingRowColors(true);
    pidTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    pidTable_->setSelectionBehavior(QAbstractItemView::SelectRows);

    log_ = new QPlainTextEdit(splitter);
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(3000);

    splitter->addWidget(pidTable_);
    splitter->addWidget(log_);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);

    root->addWidget(splitter, 1);

    setCentralWidget(central);
}

void MainWindow::checkGStreamerPlugins()
{
    struct Check
    {
        const char* element;
        const char* name;
    };

    const Check checks[] = {
        {"udpsrc", "UDP"},
        {"souphttpsrc", "HTTP/HTTPS"},
        {"hlsdemux", "HLS"},
        {"srtclientsrc", "SRT"},
        {"appsink", "appsink"},
        {"tsparse", "MPEG-TS parser"},
        {"tsdemux", "MPEG-TS demux"}
    };

    for (const auto& check : checks)
    {
        GstElementFactory* factory =
            gst_element_factory_find(check.element);

        if (factory)
        {
            appendStatus(
                QString("%1 [%2]: OK")
                    .arg(check.name, check.element)
            );
            gst_object_unref(factory);
        }
        else
        {
            appendError(
                QString("%1 [%2]: MISSING")
                    .arg(check.name, check.element)
            );
        }
    }
}

void MainWindow::startInput()
{
    const QString uri = urlEdit_->text().trimmed();

    if (uri.isEmpty())
    {
        appendError("Enter an input URL first.");
        return;
    }

    analyzer_.reset();
    pidTable_->setRowCount(0);

    if (input_.start(uri))
    {
        statsElapsed_.restart();
        updateStatistics();
    }
}

void MainWindow::stopInput()
{
    input_.stop();
}

void MainWindow::onDataReceived(
    const QByteArray& data,
    qint64 arrivalNs)
{
    analyzer_.pushData(data, arrivalNs);
}

void MainWindow::updateStatistics()
{
    qint64 elapsedMs = statsElapsed_.restart();

    if (elapsedMs <= 0)
        elapsedMs = 1000;

    const double seconds =
        static_cast<double>(elapsedMs) / 1000.0;

    const auto snapshot =
        analyzer_.snapshotAndResetRates(seconds);

    bitrateValue_->setText(
        QString::number(snapshot.bitrateMbps, 'f', 3) + " Mbps"
    );

    packetValue_->setText(
        QString::number(snapshot.totalPackets)
    );

    ccValue_->setText(
        QString::number(snapshot.ccErrors)
    );

    teiValue_->setText(
        QString::number(snapshot.teiErrors)
    );

    syncValue_->setText(
        QString::number(snapshot.syncLosses)
    );

    gapValue_->setText(
        QString("%1 ms (last %2 ms)")
            .arg(snapshot.maxGapMs, 0, 'f', 3)
            .arg(snapshot.lastGapMs, 0, 'f', 3)
    );

    gapCountersValue_->setText(
        QString(">50: %1   >100: %2   >250: %3")
            .arg(snapshot.gapsOver50Ms)
            .arg(snapshot.gapsOver100Ms)
            .arg(snapshot.gapsOver250Ms)
    );

    updatePidTable(snapshot.pids);
}

void MainWindow::updatePidTable(
    const QVector<TsAnalyzer::PidSnapshot>& pids)
{
    pidTable_->setRowCount(pids.size());

    int row = 0;

    for (const auto& pid : pids)
    {
        const QString pidHex =
            QString("0x%1 (%2)")
                .arg(pid.pid, 4, 16, QLatin1Char('0'))
                .arg(pid.pid)
                .toUpper();

        auto setCell = [this, row](int column, const QString& text)
        {
            auto* item = new QTableWidgetItem(text);

            if (column != 1)
                item->setTextAlignment(
                    Qt::AlignRight | Qt::AlignVCenter
                );

            pidTable_->setItem(row, column, item);
        };

        setCell(0, pidHex);
        setCell(1, pid.type);
        setCell(2, QString::number(pid.packets));
        setCell(3, QString::number(pid.bitrateMbps, 'f', 3));
        setCell(4, QString::number(pid.ccErrors));
        setCell(5, QString::number(pid.teiErrors));
        setCell(6, QString::number(pid.pcrCount));

        ++row;
    }
}

void MainWindow::appendStatus(const QString& text)
{
    const QString timestamp =
        QDateTime::currentDateTime().toString("HH:mm:ss.zzz");

    log_->appendPlainText(
        QString("[%1] %2").arg(timestamp, text)
    );
}

void MainWindow::appendError(const QString& text)
{
    appendStatus(QString("ERROR: %1").arg(text));
}

void MainWindow::onRunningChanged(bool running)
{
    startButton_->setEnabled(!running);
    stopButton_->setEnabled(running);
    urlEdit_->setEnabled(!running);

    stateLabel_->setText(
        running ? "State: RUNNING" : "State: STOPPED"
    );
}
