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
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QWidget>

namespace
{
QString boolText(bool value)
{
    return value ? "YES" : "NO";
}
}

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

    appendStatus("StreamScope v0.4.0 started.");
    checkGStreamerPlugins();
}

void MainWindow::buildUi()
{
    setWindowTitle("StreamScope 0.4.0 - Broadcast Analyzer");
    resize(1420, 920);

    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    auto* headerRow = new QHBoxLayout();

    auto* title = new QLabel(
        "<b style='font-size:18px'>StreamScope 0.4.0</b>"
        " &nbsp; <span style='color:#9aa7b4'>Overview / PID / Timing / Network / Events</span>",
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

    tabs_ = new QTabWidget(central);
    root->addWidget(tabs_, 1);

    // --- Overview tab ---
    auto* overviewTab = new QWidget(tabs_);
    auto* overviewLayout = new QVBoxLayout(overviewTab);
    overviewLayout->setContentsMargins(6, 6, 6, 6);
    overviewLayout->setSpacing(6);

    auto* dashboardBox = new QGroupBox("Instrument overview", overviewTab);
    auto* dashboardLayout = new QHBoxLayout(dashboardBox);
    dashboardLayout->setContentsMargins(8, 8, 8, 8);
    dashboardLayout->setSpacing(8);

    auto* leftPanel = new QWidget(dashboardBox);
    auto* leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(6);

    auto* lampRow = new QHBoxLayout();
    lampRow->setSpacing(6);

    inputLamp_ = new StatusLampWidget("Input", leftPanel);
    ccLamp_ = new StatusLampWidget("CC", leftPanel);
    teiLamp_ = new StatusLampWidget("TEI", leftPanel);
    gapLamp_ = new StatusLampWidget("Gap", leftPanel);

    lampRow->addWidget(inputLamp_);
    lampRow->addWidget(ccLamp_);
    lampRow->addWidget(teiLamp_);
    lampRow->addWidget(gapLamp_);
    leftLayout->addLayout(lampRow);

    auto* meterGrid = new QGridLayout();
    meterGrid->setContentsMargins(0, 0, 0, 0);
    meterGrid->setHorizontalSpacing(6);
    meterGrid->setVerticalSpacing(6);

    bitrateBar_ = new LevelBarWidget("Transport Bitrate", "Mbps", leftPanel);
    ccBar_ = new LevelBarWidget("CC Errors", "count", leftPanel);
    teiBar_ = new LevelBarWidget("TEI Errors", "count", leftPanel);
    gapBar_ = new LevelBarWidget("Input Gap", "ms", leftPanel);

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
    leftLayout->addLayout(meterGrid);

    auto* trendPanel = new QWidget(dashboardBox);
    auto* trendLayout = new QHBoxLayout(trendPanel);
    trendLayout->setContentsMargins(0, 0, 0, 0);
    trendLayout->setSpacing(6);

    bitrateTrend_ = new TrendWidget("Bitrate Trend", "Mbps", trendPanel);
    gapTrend_ = new TrendWidget("Gap Trend", "ms", trendPanel);

    bitrateTrend_->setFixedMaximum(20.0);
    gapTrend_->setFixedMaximum(500.0);

    trendLayout->addWidget(bitrateTrend_, 1);
    trendLayout->addWidget(gapTrend_, 1);

    dashboardLayout->addWidget(leftPanel, 2);
    dashboardLayout->addWidget(trendPanel, 3);

    overviewLayout->addWidget(dashboardBox);

    auto* summaryBox = new QGroupBox("Transport summary", overviewTab);
    auto* summaryLayout = new QGridLayout(summaryBox);
    summaryLayout->setContentsMargins(8, 8, 8, 8);
    summaryLayout->setHorizontalSpacing(18);
    summaryLayout->setVerticalSpacing(4);

    auto makeValueLabel = [](QWidget* parent) -> QLabel*
    {
        auto* label = new QLabel("-", parent);
        label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return label;
    };

    int r = 0;
    summaryLayout->addWidget(new QLabel("Transport bitrate"), r, 0);
    bitrateValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(bitrateValue_, r, 1);
    summaryLayout->addWidget(new QLabel("Payload bitrate"), r, 2);
    payloadBitrateValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(payloadBitrateValue_, r, 3);
    ++r;

    summaryLayout->addWidget(new QLabel("NULL bitrate"), r, 0);
    nullBitrateValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(nullBitrateValue_, r, 1);
    summaryLayout->addWidget(new QLabel("TS packets"), r, 2);
    packetValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(packetValue_, r, 3);
    ++r;

    summaryLayout->addWidget(new QLabel("CC errors"), r, 0);
    ccValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(ccValue_, r, 1);
    summaryLayout->addWidget(new QLabel("TEI errors"), r, 2);
    teiValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(teiValue_, r, 3);
    ++r;

    summaryLayout->addWidget(new QLabel("Sync losses"), r, 0);
    syncValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(syncValue_, r, 1);
    summaryLayout->addWidget(new QLabel("Gap max / last"), r, 2);
    gapValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(gapValue_, r, 3);
    ++r;

    summaryLayout->addWidget(new QLabel("Gap counters"), r, 0);
    gapCountersValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(gapCountersValue_, r, 1);
    summaryLayout->addWidget(new QLabel("PAT / PMT"), r, 2);
    patValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(patValue_, r, 3);
    ++r;

    summaryLayout->addWidget(new QLabel("Programs"), r, 0);
    programValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(programValue_, r, 1);
    summaryLayout->addWidget(new QLabel("Video / Audio PIDs"), r, 2);
    videoPidValue_ = makeValueLabel(summaryBox);
    summaryLayout->addWidget(videoPidValue_, r, 3);

    pmtValue_ = new QLabel(summaryBox); // hidden helper for storage
    pmtValue_->hide();
    audioPidValue_ = new QLabel(summaryBox);
    audioPidValue_->hide();

    overviewLayout->addWidget(summaryBox);
    overviewLayout->addStretch(1);
    tabs_->addTab(overviewTab, "Overview");

    // --- PID tab ---
    auto* pidTab = new QWidget(tabs_);
    auto* pidLayout = new QVBoxLayout(pidTab);
    pidLayout->setContentsMargins(6, 6, 6, 6);

    pidTable_ = new QTableWidget(pidTab);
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

    pidLayout->addWidget(pidTable_);
    tabs_->addTab(pidTab, "PID");

    // --- Timing tab ---
    auto* timingTab = new QWidget(tabs_);
    auto* timingLayout = new QVBoxLayout(timingTab);
    timingLayout->setContentsMargins(6, 6, 6, 6);
    timingLayout->setSpacing(6);

    auto* timingBox = new QGroupBox("Timing and continuity", timingTab);
    auto* timingForm = new QFormLayout(timingBox);
    timingForm->setContentsMargins(8, 8, 8, 8);
    timingForm->setVerticalSpacing(5);

    timingGapValue_ = makeValueLabel(timingBox);
    timingCountsValue_ = makeValueLabel(timingBox);
    timingPcrValue_ = makeValueLabel(timingBox);
    timingPsiValue_ = makeValueLabel(timingBox);

    timingForm->addRow("Gap max / last", timingGapValue_);
    timingForm->addRow("Gap counters", timingCountsValue_);
    timingForm->addRow("PCR-bearing PIDs", timingPcrValue_);
    timingForm->addRow("PSI discovery", timingPsiValue_);

    timingLayout->addWidget(timingBox);

    auto* timingTrends = new QWidget(timingTab);
    auto* timingTrendsLayout = new QHBoxLayout(timingTrends);
    timingTrendsLayout->setContentsMargins(0, 0, 0, 0);
    timingTrendsLayout->setSpacing(6);

    auto* timingBitrateTrend = new TrendWidget("Bitrate Trend", "Mbps", timingTrends);
    timingBitrateTrend->setFixedMaximum(20.0);
    auto* timingGapTrend = new TrendWidget("Gap Trend", "ms", timingTrends);
    timingGapTrend->setFixedMaximum(500.0);

    // Use the same pointers as overview so values stay consistent visually.
    delete bitrateTrend_;
    delete gapTrend_;
    bitrateTrend_ = timingBitrateTrend;
    gapTrend_ = timingGapTrend;

    timingTrendsLayout->addWidget(bitrateTrend_, 1);
    timingTrendsLayout->addWidget(gapTrend_, 1);

    timingLayout->addWidget(timingTrends, 1);
    tabs_->addTab(timingTab, "Timing");

    // Recreate overview trend widgets after moving to timing tab
    auto* overviewTrendPanel = dashboardLayout->itemAt(1)->widget();
    auto* overviewTrendLayout = static_cast<QHBoxLayout*>(overviewTrendPanel->layout());
    auto* overviewBitrateTrend = new TrendWidget("Bitrate Trend", "Mbps", overviewTrendPanel);
    auto* overviewGapTrend = new TrendWidget("Gap Trend", "ms", overviewTrendPanel);
    overviewBitrateTrend->setFixedMaximum(20.0);
    overviewGapTrend->setFixedMaximum(500.0);
    overviewTrendLayout->addWidget(overviewBitrateTrend, 1);
    overviewTrendLayout->addWidget(overviewGapTrend, 1);

    // Keep timing tab graphs as primary update targets, but keep overview graphs present too.
    // The update routine will refresh both via QObject hierarchy search using object names.
    overviewBitrateTrend->setObjectName("overviewBitrateTrend");
    overviewGapTrend->setObjectName("overviewGapTrend");
    bitrateTrend_->setObjectName("timingBitrateTrend");
    gapTrend_->setObjectName("timingGapTrend");

    // --- Network tab ---
    auto* networkTab = new QWidget(tabs_);
    auto* networkLayout = new QVBoxLayout(networkTab);
    networkLayout->setContentsMargins(6, 6, 6, 6);
    networkLayout->setSpacing(6);

    auto* connectionBox = new QGroupBox("Connection / protocol", networkTab);
    auto* connectionForm = new QFormLayout(connectionBox);
    connectionForm->setContentsMargins(8, 8, 8, 8);
    connectionForm->setHorizontalSpacing(8);
    connectionForm->setVerticalSpacing(4);

    protocolValue_ = makeValueLabel(connectionBox);
    uriValue_ = makeValueLabel(connectionBox);
    uriValue_->setWordWrap(true);
    totalBytesValue_ = makeValueLabel(connectionBox);
    chunksValue_ = makeValueLabel(connectionBox);
    lastChunkValue_ = makeValueLabel(connectionBox);
    maxChunkValue_ = makeValueLabel(connectionBox);
    modeValue_ = makeValueLabel(connectionBox);
    latencyValue_ = makeValueLabel(connectionBox);
    flagsValue_ = makeValueLabel(connectionBox);
    flagsValue_->setWordWrap(true);

    connectionForm->addRow("Protocol", protocolValue_);
    connectionForm->addRow("URI", uriValue_);
    connectionForm->addRow("Source bytes", totalBytesValue_);
    connectionForm->addRow("Chunks", chunksValue_);
    connectionForm->addRow("Last chunk", lastChunkValue_);
    connectionForm->addRow("Max chunk", maxChunkValue_);
    connectionForm->addRow("Mode", modeValue_);
    connectionForm->addRow("Latency hint", latencyValue_);
    connectionForm->addRow("Flags", flagsValue_);

    networkLayout->addWidget(connectionBox);

    auto* qualityBox = new QGroupBox("Quality checklist", networkTab);
    auto* qualityLayout = new QVBoxLayout(qualityBox);
    qualityLayout->setContentsMargins(8, 8, 8, 8);

    qualityTable_ = new QTableWidget(qualityBox);
    qualityTable_->setColumnCount(4);
    qualityTable_->setHorizontalHeaderLabels({
        "Metric",
        "Current",
        "Target",
        "Status"
    });
    qualityTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    qualityTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    qualityTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    qualityTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    qualityTable_->verticalHeader()->setDefaultSectionSize(22);
    qualityTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    qualityTable_->setSelectionMode(QAbstractItemView::NoSelection);
    qualityLayout->addWidget(qualityTable_);

    networkLayout->addWidget(qualityBox, 1);
    tabs_->addTab(networkTab, "Network");

    // --- Events tab ---
    auto* eventsTab = new QWidget(tabs_);
    auto* eventsLayout = new QVBoxLayout(eventsTab);
    eventsLayout->setContentsMargins(6, 6, 6, 6);

    log_ = new QPlainTextEdit(eventsTab);
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(3000);
    eventsLayout->addWidget(log_);

    tabs_->addTab(eventsTab, "Events");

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

    const auto trends = findChildren<TrendWidget*>();
    for (TrendWidget* trend : trends)
        trend->clear();

    const QList<QLabel*> labels = {
        bitrateValue_, payloadBitrateValue_, nullBitrateValue_, packetValue_,
        ccValue_, teiValue_, syncValue_, gapValue_, gapCountersValue_,
        patValue_, programValue_, protocolValue_, uriValue_, totalBytesValue_,
        chunksValue_, lastChunkValue_, maxChunkValue_, modeValue_, latencyValue_,
        flagsValue_, timingGapValue_, timingCountsValue_, timingPcrValue_,
        timingPsiValue_, videoPidValue_
    };

    for (QLabel* label : labels)
        label->setText("-");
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
    qualityTable_->setRowCount(0);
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

    const auto info = input_.runtimeInfo();

    bitrateValue_->setText(
        QString::number(snapshot.bitrateMbps, 'f', 3) + " Mbps"
    );
    payloadBitrateValue_->setText(
        QString::number(snapshot.payloadBitrateMbps, 'f', 3) + " Mbps"
    );
    nullBitrateValue_->setText(
        QString::number(snapshot.nullBitrateMbps, 'f', 3) + " Mbps"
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
        QString("%1 ms / %2 ms")
            .arg(snapshot.maxGapMs, 0, 'f', 3)
            .arg(snapshot.lastGapMs, 0, 'f', 3)
    );
    gapCountersValue_->setText(
        QString(">50: %1  >100: %2  >250: %3")
            .arg(snapshot.gapsOver50Ms)
            .arg(snapshot.gapsOver100Ms)
            .arg(snapshot.gapsOver250Ms)
    );
    patValue_->setText(
        QString("%1 / %2")
            .arg(snapshot.patSeen ? "PAT OK" : "PAT ?")
            .arg(snapshot.pmtCount)
    );
    pmtValue_->setText(QString::number(snapshot.pmtCount));
    programValue_->setText(QString::number(snapshot.programCount));
    videoPidValue_->setText(
        QString("%1 / %2")
            .arg(snapshot.videoPidCount)
            .arg(snapshot.audioPidCount)
    );
    audioPidValue_->setText(QString::number(snapshot.audioPidCount));

    protocolValue_->setText(info.protocolName);
    uriValue_->setText(info.uri);
    totalBytesValue_->setText(QString::number(info.totalBytesReceived));
    chunksValue_->setText(QString::number(info.chunksReceived));
    lastChunkValue_->setText(QString("%1 bytes").arg(info.lastChunkBytes));
    maxChunkValue_->setText(QString("%1 bytes").arg(info.maxChunkBytes));
    modeValue_->setText(info.sourceMode.isEmpty() ? "-" : info.sourceMode);
    latencyValue_->setText(
        info.latencyHintMs >= 0
            ? QString("%1 ms").arg(info.latencyHintMs)
            : "-"
    );

    QStringList flags;
    if (info.secureHttp)
        flags << "HTTPS";
    if (info.isMulticast)
        flags << "Multicast";
    if (info.isHls)
        flags << "HLS";
    if (flags.isEmpty())
        flags << "-";
    flagsValue_->setText(flags.join(", "));

    timingGapValue_->setText(
        QString("%1 ms / %2 ms")
            .arg(snapshot.maxGapMs, 0, 'f', 3)
            .arg(snapshot.lastGapMs, 0, 'f', 3)
    );
    timingCountsValue_->setText(
        QString(">50: %1   >100: %2   >250: %3")
            .arg(snapshot.gapsOver50Ms)
            .arg(snapshot.gapsOver100Ms)
            .arg(snapshot.gapsOver250Ms)
    );
    timingPcrValue_->setText(QString::number(snapshot.pcrPidCount));
    timingPsiValue_->setText(
        QString("PAT=%1 PMT=%2 Programs=%3")
            .arg(snapshot.patSeen ? "YES" : "NO")
            .arg(snapshot.pmtCount)
            .arg(snapshot.programCount)
    );

    bitrateBar_->setValue(snapshot.bitrateMbps);
    ccBar_->setValue(static_cast<double>(snapshot.ccErrors));
    teiBar_->setValue(static_cast<double>(snapshot.teiErrors));
    gapBar_->setValue(snapshot.maxGapMs);

    const auto trends = findChildren<TrendWidget*>();
    for (TrendWidget* trend : trends)
    {
        if (trend->objectName().contains("Bitrate", Qt::CaseInsensitive))
            trend->addPoint(snapshot.bitrateMbps);
        else if (trend->objectName().contains("Gap", Qt::CaseInsensitive))
            trend->addPoint(snapshot.lastGapMs);
    }

    if (info.running && snapshot.totalPackets > 0)
    {
        inputLamp_->setState(StatusLampWidget::State::Good);
        inputLamp_->setText("LOCK");
    }
    else if (info.running)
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
    updateQualityTable(info, snapshot);
}

void MainWindow::updateQualityTable(
    const InputEngine::RuntimeInfo& info,
    const TsAnalyzer::Snapshot& snapshot)
{
    struct Row
    {
        QString metric;
        QString current;
        QString target;
        QString status;
        QColor color;
    };

    QList<Row> rows;

    auto addStatusRow = [&](const QString& metric,
                            const QString& current,
                            const QString& target,
                            bool good,
                            bool warning = false)
    {
        Row row;
        row.metric = metric;
        row.current = current;
        row.target = target;

        if (good)
        {
            row.status = "GOOD";
            row.color = QColor(40, 200, 90, 70);
        }
        else if (warning)
        {
            row.status = "WARNING";
            row.color = QColor(244, 181, 44, 90);
        }
        else
        {
            row.status = "ALARM";
            row.color = QColor(232, 76, 61, 90);
        }

        rows.push_back(row);
    };

    addStatusRow(
        "Input running",
        info.running ? "YES" : "NO",
        "YES",
        info.running,
        false
    );

    addStatusRow(
        "TS lock",
        snapshot.totalPackets > 0 ? "LOCK" : "NO TS",
        "LOCK",
        snapshot.totalPackets > 0,
        info.running
    );

    addStatusRow(
        "CC errors",
        QString::number(snapshot.ccErrors),
        "0",
        snapshot.ccErrors == 0,
        snapshot.ccErrors < 5
    );

    addStatusRow(
        "TEI errors",
        QString::number(snapshot.teiErrors),
        "0",
        snapshot.teiErrors == 0,
        snapshot.teiErrors < 3
    );

    addStatusRow(
        "Sync losses",
        QString::number(snapshot.syncLosses),
        "0",
        snapshot.syncLosses == 0,
        snapshot.syncLosses < 3
    );

    const double gapLimit =
        info.protocol == InputEngine::Protocol::HLS ? 250.0 :
        info.protocol == InputEngine::Protocol::HTTP ? 100.0 : 50.0;

    addStatusRow(
        "Max input gap",
        QString("%1 ms").arg(snapshot.maxGapMs, 0, 'f', 2),
        QString("< %1 ms").arg(gapLimit, 0, 'f', 0),
        snapshot.maxGapMs < gapLimit,
        snapshot.maxGapMs < (gapLimit * 2.0)
    );

    addStatusRow(
        "PAT present",
        snapshot.patSeen ? "YES" : "NO",
        "YES",
        snapshot.patSeen,
        false
    );

    addStatusRow(
        "PMT count",
        QString::number(snapshot.pmtCount),
        ">= 1",
        snapshot.pmtCount >= 1,
        false
    );

    addStatusRow(
        "Programs found",
        QString::number(snapshot.programCount),
        ">= 1",
        snapshot.programCount >= 1,
        false
    );

    addStatusRow(
        "Payload bitrate",
        QString("%1 Mbps").arg(snapshot.payloadBitrateMbps, 0, 'f', 3),
        "> 0",
        snapshot.payloadBitrateMbps > 0.0,
        false
    );

    switch (info.protocol)
    {
    case InputEngine::Protocol::UDP:
        addStatusRow(
            "UDP delivery",
            info.chunksReceived > 0 ? "ACTIVE" : "IDLE",
            "ACTIVE",
            info.chunksReceived > 0,
            info.running
        );
        addStatusRow(
            "Multicast flag",
            boolText(info.isMulticast),
            "depends on source",
            true,
            false
        );
        break;

    case InputEngine::Protocol::SRT:
        addStatusRow(
            "SRT chunk flow",
            info.chunksReceived > 0 ? "ACTIVE" : "IDLE",
            "ACTIVE",
            info.chunksReceived > 0,
            info.running
        );
        addStatusRow(
            "Latency hint",
            info.latencyHintMs >= 0
                ? QString("%1 ms").arg(info.latencyHintMs)
                : "N/A",
            "configured",
            info.latencyHintMs >= 0,
            true
        );
        break;

    case InputEngine::Protocol::HTTP:
        addStatusRow(
            "HTTP data flow",
            info.chunksReceived > 0 ? "ACTIVE" : "IDLE",
            "ACTIVE",
            info.chunksReceived > 0,
            info.running
        );
        addStatusRow(
            "HTTPS",
            boolText(info.secureHttp),
            "optional",
            true,
            false
        );
        break;

    case InputEngine::Protocol::HLS:
        addStatusRow(
            "HLS manifest",
            "DETECTED",
            "DETECTED",
            info.isHls,
            false
        );
        addStatusRow(
            "TS in HLS",
            snapshot.totalPackets > 0 ? "YES" : "NO / non-TS",
            "YES",
            snapshot.totalPackets > 0,
            true
        );
        break;

    default:
        break;
    }

    qualityTable_->setRowCount(rows.size());

    int rowIndex = 0;
    for (const auto& row : rows)
    {
        auto* metricItem = new QTableWidgetItem(row.metric);
        auto* currentItem = new QTableWidgetItem(row.current);
        auto* targetItem = new QTableWidgetItem(row.target);
        auto* statusItem = new QTableWidgetItem(row.status);

        const QList<QTableWidgetItem*> items = {
            metricItem, currentItem, targetItem, statusItem
        };

        for (auto* item : items)
        {
            item->setBackground(row.color);
            qualityTable_->setItem(rowIndex, item == metricItem ? 0 :
                                             item == currentItem ? 1 :
                                             item == targetItem ? 2 : 3,
                                   item);
        }

        ++rowIndex;
    }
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
