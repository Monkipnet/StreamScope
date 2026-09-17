#include "MainWindow.h"

#include "LevelBarWidget.h"
#include "StatusLampWidget.h"
#include "TrendWidget.h"

#include <gst/gst.h>

#include <QDateTime>
#include <QFormLayout>
#include <QGridLayout>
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

    appendStatus("StreamScope v0.3.1 started.");
    checkGStreamerPlugins();
}

void MainWindow::buildUi()
{
    setWindowTitle("StreamScope 0.3.1 - Instrument View");
    resize(1380, 900);

    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    // Compact header: save vertical space for the PID table.
    auto* headerRow = new QHBoxLayout();

    auto* title = new QLabel(
        "<b style='font-size:18px'>StreamScope 0.3.1</b>"
        " &nbsp; <span style='color:#9aa7b4'>Broadcast Stream Analyzer</span>",
        central
    );
    headerRow->addWidget(title);
    headerRow->addStretch(1);

    stateLabel_ = new QLabel("State: STOPPED", central);
    gstVersionLabel_ = new QLabel(central);
    headerRow->addWidget(stateLabel_);
    headerRow->addSpacing(14);
    headerRow->addWidget(gstVersionLabel_);
    root->addLayout(headerRow);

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

    // Instrument panel is now horizontal:
    // compact meters on the left, trend graphs on the right.
    auto* dashboardBox = new QGroupBox("Instrument panel", central);
    auto* dashboardLayout = new QHBoxLayout(dashboardBox);
    dashboardLayout->setContentsMargins(8, 8, 8, 8);
    dashboardLayout->setSpacing(8);

    auto* instrumentLeft = new QWidget(dashboardBox);
    auto* instrumentLeftLayout = new QVBoxLayout(instrumentLeft);
    instrumentLeftLayout->setContentsMargins(0, 0, 0, 0);
    instrumentLeftLayout->setSpacing(6);

    auto* lampRow = new QHBoxLayout();
    lampRow->setSpacing(6);

    inputLamp_ = new StatusLampWidget("Input", instrumentLeft);
    ccLamp_ = new StatusLampWidget("CC", instrumentLeft);
    teiLamp_ = new StatusLampWidget("TEI", instrumentLeft);
    gapLamp_ = new StatusLampWidget("Gap", instrumentLeft);

    lampRow->addWidget(inputLamp_);
    lampRow->addWidget(ccLamp_);
    lampRow->addWidget(teiLamp_);
    lampRow->addWidget(gapLamp_);
    instrumentLeftLayout->addLayout(lampRow);

    auto* meterGrid = new QGridLayout();
    meterGrid->setContentsMargins(0, 0, 0, 0);
    meterGrid->setHorizontalSpacing(6);
    meterGrid->setVerticalSpacing(6);

    bitrateBar_ = new LevelBarWidget("Transport Bitrate", "Mbps", instrumentLeft);
    ccBar_ = new LevelBarWidget("CC Errors", "count", instrumentLeft);
    teiBar_ = new LevelBarWidget("TEI Errors", "count", instrumentLeft);
    gapBar_ = new LevelBarWidget("Input Gap", "ms", instrumentLeft);

    bitrateBar_->setMaximumValue(20.0);
    bitrateBar_->setThresholds(10.0, 16.0);

    ccBar_->setMaximumValue(20.0);
    ccBar_->setThresholds(1.0, 5.0);

    teiBar_->setMaximumValue(20.0);
    teiBar_->setThresholds(1.0, 3.0);

    gapBar_->setMaximumValue(500.0);
    gapBar_->setThresholds(50.0, 150.0);

    meterGrid->addWidget(bitrateBar_, 0, 0);
    meterGrid->addWidget(ccBar_, 0, 1);
    meterGrid->addWidget(teiBar_, 1, 0);
    meterGrid->addWidget(gapBar_, 1, 1);
    instrumentLeftLayout->addLayout(meterGrid);

    auto* trendWidget = new QWidget(dashboardBox);
    auto* trendLayout = new QHBoxLayout(trendWidget);
    trendLayout->setContentsMargins(0, 0, 0, 0);
    trendLayout->setSpacing(6);

    bitrateTrend_ = new TrendWidget("Bitrate Trend", "Mbps", trendWidget);
    gapTrend_ = new TrendWidget("Gap Trend", "ms", trendWidget);

    bitrateTrend_->setFixedMaximum(20.0);
    gapTrend_->setFixedMaximum(500.0);

    trendLayout->addWidget(bitrateTrend_, 1);
    trendLayout->addWidget(gapTrend_, 1);

    dashboardLayout->addWidget(instrumentLeft, 2);
    dashboardLayout->addWidget(trendWidget, 3);

    root->addWidget(dashboardBox);

    // Main work area: numeric statistics is a narrow sidebar,
    // PID table gets almost all horizontal and vertical space.
    auto* workSplitter = new QSplitter(Qt::Vertical, central);

    auto* dataArea = new QWidget(workSplitter);
    auto* dataLayout = new QHBoxLayout(dataArea);
    dataLayout->setContentsMargins(0, 0, 0, 0);
    dataLayout->setSpacing(6);

    auto* statsBox = new QGroupBox("Numeric", dataArea);
    statsBox->setMinimumWidth(220);
    statsBox->setMaximumWidth(255);

    auto* statsLayout = new QFormLayout(statsBox);
    statsLayout->setContentsMargins(8, 8, 8, 8);
    statsLayout->setHorizontalSpacing(8);
    statsLayout->setVerticalSpacing(4);
    statsLayout->setLabelAlignment(Qt::AlignLeft);
    statsLayout->setFormAlignment(Qt::AlignTop);

    bitrateValue_ = new QLabel("0.000 Mbps", statsBox);
    packetValue_ = new QLabel("0", statsBox);
    ccValue_ = new QLabel("0", statsBox);
    teiValue_ = new QLabel("0", statsBox);
    syncValue_ = new QLabel("0", statsBox);
    gapValue_ = new QLabel("0.000 ms", statsBox);
    gapCountersValue_ = new QLabel(">50: 0  >100: 0  >250: 0", statsBox);

    const QList<QLabel*> values = {
        bitrateValue_,
        packetValue_,
        ccValue_,
        teiValue_,
        syncValue_,
        gapValue_,
        gapCountersValue_
    };

    for (QLabel* value : values)
    {
        value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
    }

    gapValue_->setWordWrap(true);
    gapCountersValue_->setWordWrap(true);

    statsLayout->addRow("Bitrate", bitrateValue_);
    statsLayout->addRow("Packets", packetValue_);
    statsLayout->addRow("CC errors", ccValue_);
    statsLayout->addRow("TEI", teiValue_);
    statsLayout->addRow("Sync loss", syncValue_);
    statsLayout->addRow("Gap max", gapValue_);
    statsLayout->addRow("Gap counts", gapCountersValue_);

    pidTable_ = new QTableWidget(dataArea);
    pidTable_->setColumnCount(7);
    pidTable_->setHorizontalHeaderLabels({
        "PID",
        "Type",
        "Packets",
        "Bitrate Mbps",
        "CC",
        "TEI",
        "PCR"
    });

    pidTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    pidTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    pidTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    pidTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    pidTable_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    pidTable_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    pidTable_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::ResizeToContents);

    pidTable_->verticalHeader()->setDefaultSectionSize(22);
    pidTable_->setAlternatingRowColors(true);
    pidTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    pidTable_->setSelectionBehavior(QAbstractItemView::SelectRows);

    dataLayout->addWidget(statsBox, 0);
    dataLayout->addWidget(pidTable_, 1);

    auto* logBox = new QGroupBox("Events / GStreamer log", workSplitter);
    auto* logLayout = new QVBoxLayout(logBox);
    logLayout->setContentsMargins(6, 6, 6, 6);

    log_ = new QPlainTextEdit(logBox);
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(3000);
    log_->setMinimumHeight(80);
    logLayout->addWidget(log_);

    workSplitter->addWidget(dataArea);
    workSplitter->addWidget(logBox);

    // PID table receives most of the height by default.
    workSplitter->setStretchFactor(0, 8);
    workSplitter->setStretchFactor(1, 2);
    workSplitter->setSizes({560, 130});

    root->addWidget(workSplitter, 1);

    setCentralWidget(central);

    resetVisualPanels();
}

void MainWindow::resetVisualPanels()
{
    inputLamp_->reset();
    ccLamp_->reset();
    teiLamp_->reset();
    gapLamp_->reset();

    bitrateBar_->reset();
    ccBar_->reset();
    teiBar_->reset();
    gapBar_->reset();

    bitrateTrend_->clear();
    gapTrend_->clear();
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
    resetVisualPanels();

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

    bitrateBar_->setValue(snapshot.bitrateMbps);
    ccBar_->setValue(static_cast<double>(snapshot.ccErrors));
    teiBar_->setValue(static_cast<double>(snapshot.teiErrors));
    gapBar_->setValue(snapshot.maxGapMs);

    bitrateTrend_->addPoint(snapshot.bitrateMbps);
    gapTrend_->addPoint(snapshot.lastGapMs);

    if (input_.isRunning() && snapshot.totalPackets > 0)
    {
        inputLamp_->setState(StatusLampWidget::State::Good);
        inputLamp_->setText("LOCK");
    }
    else if (input_.isRunning())
    {
        inputLamp_->setState(StatusLampWidget::State::Warning);
        inputLamp_->setText("NO TS");
    }
    else
    {
        inputLamp_->setState(StatusLampWidget::State::Off);
        inputLamp_->setText("STOP");
    }

    if (snapshot.ccErrors == 0)
    {
        ccLamp_->setState(StatusLampWidget::State::Good);
        ccLamp_->setText("OK");
    }
    else if (snapshot.ccErrors < 5)
    {
        ccLamp_->setState(StatusLampWidget::State::Warning);
        ccLamp_->setText(QString::number(snapshot.ccErrors));
    }
    else
    {
        ccLamp_->setState(StatusLampWidget::State::Alarm);
        ccLamp_->setText(QString::number(snapshot.ccErrors));
    }

    if (snapshot.teiErrors == 0)
    {
        teiLamp_->setState(StatusLampWidget::State::Good);
        teiLamp_->setText("OK");
    }
    else if (snapshot.teiErrors < 3)
    {
        teiLamp_->setState(StatusLampWidget::State::Warning);
        teiLamp_->setText(QString::number(snapshot.teiErrors));
    }
    else
    {
        teiLamp_->setState(StatusLampWidget::State::Alarm);
        teiLamp_->setText(QString::number(snapshot.teiErrors));
    }

    if (snapshot.maxGapMs < 50.0)
    {
        gapLamp_->setState(StatusLampWidget::State::Good);
        gapLamp_->setText("OK");
    }
    else if (snapshot.maxGapMs < 150.0)
    {
        gapLamp_->setState(StatusLampWidget::State::Warning);
        gapLamp_->setText(QString("%1 ms").arg(snapshot.maxGapMs, 0, 'f', 1));
    }
    else
    {
        gapLamp_->setState(StatusLampWidget::State::Alarm);
        gapLamp_->setText(QString("%1 ms").arg(snapshot.maxGapMs, 0, 'f', 1));
    }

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

    if (!running)
    {
        inputLamp_->setState(StatusLampWidget::State::Off);
        inputLamp_->setText("STOP");
    }
}
