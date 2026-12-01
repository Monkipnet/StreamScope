#include "MainWindow.h"

#include "LevelBarWidget.h"
#include "PidSpectrumWidget.h"
#include "StatusLampWidget.h"
#include "TrendWidget.h"

#include <gst/gst.h>

#include <QColor>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>
#include <QDateTime>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QSysInfo>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QWidget>

#include <cmath>

namespace
{
QLabel* makeValueLabel(
    QWidget* parent)
{
    auto* label =
        new QLabel("-", parent);

    label->setAlignment(
        Qt::AlignRight |
        Qt::AlignVCenter
    );

    label->setTextInteractionFlags(
        Qt::TextSelectableByMouse
    );

    return label;
}

QString boolText(bool value)
{
    return value ? "YES" : "NO";
}
}

MainWindow::MainWindow(
    QWidget* parent)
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
        [this](const QByteArray& data, qint64 arrivalNs)
        {
            analyzer_.submit(data, arrivalNs);
        },
        Qt::DirectConnection
    );

    connect(&input_, &InputEngine::sourceDiscontinuity, this, [this] { analyzer_.markDiscontinuity(); });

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

    connect(
        &hlsMonitor_,
        &HlsMonitor::statusMessage,
        this,
        &MainWindow::appendStatus
    );

    connect(QCoreApplication::instance(),
            &QCoreApplication::aboutToQuit,
            this,
            [this]()
            {
                statsTimer_.stop();
                hlsMonitor_.stop();
                input_.stop();
                analyzer_.finish();
            });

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
        QString("GStreamer: %1")
            .arg(
                gst_version_string()
            )
    );

    appendStatus(
        "StreamScope v0.8.0 started."
    );

    checkGStreamerPlugins();
}

MainWindow::~MainWindow()
{
    statsTimer_.stop();
    hlsMonitor_.stop();
    input_.stop();
    analyzer_.finish();
}

void MainWindow::buildUi()
{
    setWindowTitle(
        "StreamScope 0.8.0 - Broadcast Stream Analyzer"
    );

    resize(1480, 940);

    setStyleSheet(R"(
        QMainWindow, QWidget {
            background: #11161c;
            color: #dce6ef;
        }

        QLineEdit, QPlainTextEdit, QTableWidget {
            background: #0b1016;
            color: #e6edf3;
            border: 1px solid #354353;
            selection-background-color: #225a78;
        }

        QGroupBox {
            border: 1px solid #354353;
            border-radius: 5px;
            margin-top: 8px;
            padding-top: 8px;
            font-weight: 600;
        }

        QGroupBox::title {
            subcontrol-origin: margin;
            left: 8px;
            padding: 0 4px;
        }

        QPushButton {
            background: #263849;
            border: 1px solid #496078;
            padding: 5px 14px;
            border-radius: 4px;
        }

        QPushButton:hover {
            background: #304b61;
        }

        QPushButton:disabled {
            color: #6f7880;
            background: #1a222b;
        }

        QTabBar::tab {
            background: #1a232c;
            border: 1px solid #354353;
            padding: 7px 18px;
            margin-right: 1px;
        }

        QTabBar::tab:selected {
            background: #24465c;
        }

        QHeaderView::section {
            background: #1d2934;
            color: #e6edf3;
            padding: 4px;
            border: 1px solid #354353;
        }
    )");

    auto* central =
        new QWidget(this);

    auto* root =
        new QVBoxLayout(central);

    root->setContentsMargins(
        8, 8, 8, 8
    );

    root->setSpacing(6);

    auto* headerRow =
        new QHBoxLayout();

    auto* title =
        new QLabel(
            "<b style='font-size:18px'>"
            "StreamScope 0.8.0"
            "</b>"
            " &nbsp; "
            "<span style='color:#91a5b7'>"
            "Broadcast Stream Analyzer"
            "</span>",
            central
        );

    headerRow->addWidget(title);
    headerRow->addStretch(1);

    stateLabel_ =
        new QLabel(
            "State: STOPPED",
            central
        );

    gstVersionLabel_ =
        new QLabel(central);

    headerRow->addWidget(
        stateLabel_
    );

    headerRow->addSpacing(14);

    headerRow->addWidget(
        gstVersionLabel_
    );

    headerRow->addSpacing(14);

    monitorStatusLabel_ =
        new QLabel(
            "Live monitor: no TS recording",
            central
        );

    headerRow->addWidget(
        monitorStatusLabel_
    );

    root->addLayout(headerRow);
    auto* reportRow = new QHBoxLayout();
    historyLabel_ = new QLabel("Session statistics", central);
    driftLabel_ = new QLabel("PCR drift: N/A", central);
    auto* exportButton = new QPushButton("Export report", central);
    auto* periodic = new QPushButton("Auto reports: OFF", central);
    reportRow->addWidget(historyLabel_,1);
    reportRow->addWidget(driftLabel_);
    reportRow->addWidget(exportButton);
    reportRow->addWidget(periodic);
    root->addLayout(reportRow);
    connect(exportButton,&QPushButton::clicked,this,[this] {
        QString filter;
        auto file=QFileDialog::getSaveFileName(this,"Export monitoring history","StreamScope.csv","CSV (*.csv);;JSON (*.json);;Excel (*.xlsx);;HTML (*.html);;PDF summary (*.pdf)",&filter);
        if(!file.isEmpty() && QFileInfo(file).suffix().isEmpty()) {
            const auto start=filter.indexOf("*."); const auto end=filter.indexOf(')',start);
            if(start>=0 && end>start) file+=filter.mid(start+1,end-start-1);
        }
        if(file.isEmpty()) return;
        QString error;
        if(!history_.exportTo(file,&error)) appendError(error); else appendStatus("Report saved: "+file);
    });
    connect(periodic,&QPushButton::clicked,this,[this,periodic] {
        if(!reportDirectory_.isEmpty()) { reportDirectory_.clear(); periodic->setText("Auto reports: OFF"); return; }
        reportDirectory_=QFileDialog::getExistingDirectory(this,"Hourly JSON / daily XLSX report directory");
        if(!reportDirectory_.isEmpty()) periodic->setText("Auto reports: ON");
    });

    auto* inputRow =
        new QHBoxLayout();

    urlEdit_ =
        new QLineEdit(central);

    urlEdit_->setPlaceholderText(
        "udp://236.1.1.1:20000  |  "
        "srt://192.168.148.17:5900?mode=caller&latency=500  |  "
        "http://server/live.ts  |  "
        "http://server/live.m3u8"
    );

    startButton_ =
        new QPushButton(
            "Start",
            central
        );

    stopButton_ =
        new QPushButton(
            "Stop",
            central
        );

    stopButton_->setEnabled(false);

    auto* aboutButton =
        new QPushButton(
            "О программе",
            central
        );

    connect(
        aboutButton,
        &QPushButton::clicked,
        this,
        &MainWindow::showAbout
    );

    inputRow->addWidget(
        urlEdit_,
        1
    );

    inputRow->addWidget(
        startButton_
    );

    inputRow->addWidget(
        stopButton_
    );

    inputRow->addWidget(
        aboutButton
    );

    root->addLayout(
        inputRow
    );

    tabs_ =
        new QTabWidget(
            central
        );

    root->addWidget(
        tabs_,
        1
    );

    // ================= OVERVIEW =================
    auto* overviewTab =
        new QWidget(tabs_);

    auto* overviewLayout =
        new QVBoxLayout(
            overviewTab
        );

    overviewLayout->setContentsMargins(
        6, 6, 6, 6
    );

    overviewLayout->setSpacing(6);

    auto* lampsBox =
        new QGroupBox(
            "Signal / transport state",
            overviewTab
        );

    auto* lampsLayout =
        new QHBoxLayout(
            lampsBox
        );

    inputLamp_ =
        new StatusLampWidget(
            "Input",
            lampsBox
        );

    ccLamp_ =
        new StatusLampWidget(
            "CC",
            lampsBox
        );

    teiLamp_ =
        new StatusLampWidget(
            "TEI",
            lampsBox
        );

    gapLamp_ =
        new StatusLampWidget(
            "Gap",
            lampsBox
        );

    pcrLamp_ =
        new StatusLampWidget(
            "PCR",
            lampsBox
        );

    avLamp_ =
        new StatusLampWidget(
            "A/V",
            lampsBox
        );

    lampsLayout->addWidget(
        inputLamp_
    );
    lampsLayout->addWidget(
        ccLamp_
    );
    lampsLayout->addWidget(
        teiLamp_
    );
    lampsLayout->addWidget(
        gapLamp_
    );
    lampsLayout->addWidget(
        pcrLamp_
    );
    lampsLayout->addWidget(
        avLamp_
    );

    overviewLayout->addWidget(
        lampsBox
    );

    auto* overviewTop =
        new QSplitter(
            Qt::Horizontal,
            overviewTab
        );

    auto* metersBox =
        new QGroupBox(
            "Live meters",
            overviewTop
        );

    auto* metersGrid =
        new QGridLayout(
            metersBox
        );

    bitrateBar_ =
        new LevelBarWidget(
            "Transport Bitrate",
            "Mbps",
            metersBox
        );

    ccBar_ =
        new LevelBarWidget(
            "CC Errors",
            "count",
            metersBox
        );

    teiBar_ =
        new LevelBarWidget(
            "TEI Errors",
            "count",
            metersBox
        );

    gapBar_ =
        new LevelBarWidget(
            "Input Gap",
            "ms",
            metersBox
        );

    bitrateBar_->setMaximumValue(
        20.0
    );

    bitrateBar_->setThresholds(
        10.0,
        16.0
    );

    ccBar_->setMaximumValue(
        20.0
    );

    ccBar_->setThresholds(
        1.0,
        5.0
    );

    teiBar_->setMaximumValue(
        20.0
    );

    teiBar_->setThresholds(
        1.0,
        3.0
    );

    gapBar_->setMaximumValue(
        500.0
    );

    gapBar_->setThresholds(
        50.0,
        150.0
    );

    metersGrid->addWidget(
        bitrateBar_,
        0, 0
    );

    metersGrid->addWidget(
        ccBar_,
        0, 1
    );

    metersGrid->addWidget(
        teiBar_,
        1, 0
    );

    metersGrid->addWidget(
        gapBar_,
        1, 1
    );

    auto* trendsBox =
        new QGroupBox(
            "Transport trends",
            overviewTop
        );

    auto* trendsLayout =
        new QHBoxLayout(
            trendsBox
        );

    bitrateTrend_ =
        new TrendWidget(
            "Bitrate",
            "Mbps",
            trendsBox
        );

    gapTrend_ =
        new TrendWidget(
            "Input gap",
            "ms",
            trendsBox
        );

    bitrateTrend_->setFixedMaximum(
        20.0
    );

    gapTrend_->setFixedMaximum(
        500.0
    );

    trendsLayout->addWidget(
        bitrateTrend_,
        1
    );

    trendsLayout->addWidget(
        gapTrend_,
        1
    );

    overviewTop->addWidget(
        metersBox
    );

    overviewTop->addWidget(
        trendsBox
    );

    overviewTop->setStretchFactor(
        0, 2
    );

    overviewTop->setStretchFactor(
        1, 3
    );

    overviewLayout->addWidget(
        overviewTop,
        1
    );

    auto* summaryBox =
        new QGroupBox(
            "Transport summary",
            overviewTab
        );

    auto* summaryGrid =
        new QGridLayout(
            summaryBox
        );

    int sr = 0;

    summaryGrid->addWidget(
        new QLabel("Transport bitrate"),
        sr, 0
    );

    bitrateValue_ =
        makeValueLabel(summaryBox);

    summaryGrid->addWidget(
        bitrateValue_,
        sr, 1
    );

    summaryGrid->addWidget(
        new QLabel("Payload bitrate"),
        sr, 2
    );

    payloadBitrateValue_ =
        makeValueLabel(summaryBox);

    summaryGrid->addWidget(
        payloadBitrateValue_,
        sr, 3
    );

    ++sr;

    summaryGrid->addWidget(
        new QLabel("NULL bitrate"),
        sr, 0
    );

    nullBitrateValue_ =
        makeValueLabel(summaryBox);

    summaryGrid->addWidget(
        nullBitrateValue_,
        sr, 1
    );

    summaryGrid->addWidget(
        new QLabel("TS packets"),
        sr, 2
    );

    packetValue_ =
        makeValueLabel(summaryBox);

    summaryGrid->addWidget(
        packetValue_,
        sr, 3
    );

    ++sr;

    summaryGrid->addWidget(
        new QLabel("CC / TEI"),
        sr, 0
    );

    ccValue_ =
        makeValueLabel(summaryBox);

    summaryGrid->addWidget(
        ccValue_,
        sr, 1
    );

    summaryGrid->addWidget(
        new QLabel("Sync loss"),
        sr, 2
    );

    syncValue_ =
        makeValueLabel(summaryBox);

    summaryGrid->addWidget(
        syncValue_,
        sr, 3
    );

    ++sr;

    summaryGrid->addWidget(
        new QLabel("Gap max / last"),
        sr, 0
    );

    gapValue_ =
        makeValueLabel(summaryBox);

    summaryGrid->addWidget(
        gapValue_,
        sr, 1
    );

    summaryGrid->addWidget(
        new QLabel("PSI"),
        sr, 2
    );

    psiValue_ =
        makeValueLabel(summaryBox);

    summaryGrid->addWidget(
        psiValue_,
        sr, 3
    );

    ++sr;

    summaryGrid->addWidget(
        new QLabel("A/V sync"),
        sr, 0
    );

    avSyncValue_ =
        makeValueLabel(summaryBox);

    summaryGrid->addWidget(
        avSyncValue_,
        sr, 1
    );

    teiValue_ =
        new QLabel(summaryBox);

    teiValue_->hide();

    overviewLayout->addWidget(
        summaryBox
    );

    tabs_->addTab(
        overviewTab,
        "Overview"
    );

    // ================= PID =================
    auto* pidTab =
        new QWidget(tabs_);

    auto* pidLayout =
        new QVBoxLayout(
            pidTab
        );

    pidLayout->setContentsMargins(
        6, 6, 6, 6
    );

    auto* pidSplitter =
        new QSplitter(
            Qt::Vertical,
            pidTab
        );

    pidSpectrum_ =
        new PidSpectrumWidget(
            pidSplitter
        );

    pidTable_ =
        new QTableWidget(
            pidSplitter
        );

    pidTable_->setColumnCount(12);

    pidTable_->setHorizontalHeaderLabels({
        "PID",
        "Type",
        "Mbps",
        "Packets",
        "CC",
        "TEI",
        "PCR",
        "PCR max ms",
        "PCR var ms",
        "PTS ms",
        "DTS ms",
        "PTS jumps"
    });

    pidTable_->horizontalHeader()
        ->setSectionResizeMode(
            0,
            QHeaderView::ResizeToContents
        );

    pidTable_->horizontalHeader()
        ->setSectionResizeMode(
            1,
            QHeaderView::Stretch
        );

    for (int column = 2;
         column < 12;
         ++column)
    {
        pidTable_->horizontalHeader()
            ->setSectionResizeMode(
                column,
                QHeaderView::ResizeToContents
            );
    }

    pidTable_->verticalHeader()
        ->setDefaultSectionSize(22);

    pidTable_->setAlternatingRowColors(
        true
    );

    pidTable_->setEditTriggers(
        QAbstractItemView::NoEditTriggers
    );

    pidTable_->setSelectionBehavior(
        QAbstractItemView::SelectRows
    );

    pidSplitter->addWidget(
        pidSpectrum_
    );

    pidSplitter->addWidget(
        pidTable_
    );

    pidSplitter->setStretchFactor(
        0, 2
    );

    pidSplitter->setStretchFactor(
        1, 3
    );

    pidSplitter->setSizes({
        320,
        500
    });

    pidLayout->addWidget(
        pidSplitter
    );

    tabs_->addTab(
        pidTab,
        "PID"
    );

    // ================= TIMING =================
    auto* timingTab =
        new QWidget(tabs_);

    auto* timingLayout =
        new QVBoxLayout(
            timingTab
        );

    timingLayout->setContentsMargins(
        6, 6, 6, 6
    );

    auto* timingBox =
        new QGroupBox(
            "PCR / PTS / DTS / A-V",
            timingTab
        );

    auto* timingForm =
        new QFormLayout(
            timingBox
        );

    pcrIntervalValue_ =
        makeValueLabel(
            timingBox
        );

    pcrAverageValue_ =
        makeValueLabel(
            timingBox
        );

    pcrVariationValue_ =
        makeValueLabel(
            timingBox
        );

    pcrDiscontinuityValue_ =
        makeValueLabel(
            timingBox
        );

    ptsDtsValue_ =
        makeValueLabel(
            timingBox
        );

    ptsJumpValue_ =
        makeValueLabel(
            timingBox
        );

    timingAvSyncValue_ =
        makeValueLabel(
            timingBox
        );

    timingForm->addRow(
        "PCR interval last / max",
        pcrIntervalValue_
    );

    timingForm->addRow(
        "PCR interval average",
        pcrAverageValue_
    );

    timingForm->addRow(
        "PCR interval variation max",
        pcrVariationValue_
    );

    timingForm->addRow(
        "PCR discontinuities",
        pcrDiscontinuityValue_
    );

    timingForm->addRow(
        "PTS / DTS samples",
        ptsDtsValue_
    );

    timingForm->addRow(
        "PTS jumps",
        ptsJumpValue_
    );

    timingForm->addRow(
        "Audio PTS - Video PTS",
        timingAvSyncValue_
    );

    timingLayout->addWidget(
        timingBox
    );

    auto* timingTrends =
        new QWidget(
            timingTab
        );

    auto* timingTrendsLayout =
        new QHBoxLayout(
            timingTrends
        );

    timingTrendsLayout->setContentsMargins(
        0, 0, 0, 0
    );

    pcrTrend_ =
        new TrendWidget(
            "PCR interval variation",
            "ms",
            timingTrends
        );

    avSyncTrend_ =
        new TrendWidget(
            "A/V sync",
            "ms",
            timingTrends
        );

    pcrTrend_->setFixedMaximum(
        100.0
    );

    avSyncTrend_->setFixedRange(
        -500.0,
        500.0
    );

    timingTrendsLayout->addWidget(
        pcrTrend_,
        1
    );

    timingTrendsLayout->addWidget(
        avSyncTrend_,
        1
    );

    timingLayout->addWidget(
        timingTrends,
        1
    );

    tabs_->addTab(
        timingTab,
        "Timing"
    );

    // ================= NETWORK =================
    auto* networkTab =
        new QWidget(tabs_);

    auto* networkLayout =
        new QVBoxLayout(
            networkTab
        );

    networkLayout->setContentsMargins(
        6, 6, 6, 6
    );

    auto* networkSplitter =
        new QSplitter(
            Qt::Horizontal,
            networkTab
        );

    auto* connectionBox =
        new QGroupBox(
            "Protocol / source",
            networkSplitter
        );

    auto* connectionForm =
        new QFormLayout(
            connectionBox
        );

    protocolValue_ =
        makeValueLabel(
            connectionBox
        );

    uriValue_ =
        makeValueLabel(
            connectionBox
        );

    uriValue_->setWordWrap(true);

    totalBytesValue_ =
        makeValueLabel(
            connectionBox
        );

    chunksValue_ =
        makeValueLabel(
            connectionBox
        );

    chunkSizeValue_ =
        makeValueLabel(
            connectionBox
        );

    modeValue_ =
        makeValueLabel(
            connectionBox
        );

    latencyValue_ =
        makeValueLabel(
            connectionBox
        );

    flagsValue_ =
        makeValueLabel(
            connectionBox
        );

    flagsValue_->setWordWrap(true);

    srtNativeValue_ =
        makeValueLabel(
            connectionBox
        );

    srtRttValue_ =
        makeValueLabel(
            connectionBox
        );

    srtBandwidthValue_ =
        makeValueLabel(
            connectionBox
        );

    srtLossValue_ =
        makeValueLabel(
            connectionBox
        );

    srtRetransmitValue_ =
        makeValueLabel(
            connectionBox
        );

    srtDropValue_ =
        makeValueLabel(
            connectionBox
        );

    srtRateValue_ =
        makeValueLabel(
            connectionBox
        );

    srtNegotiatedLatencyValue_ =
        makeValueLabel(
            connectionBox
        );

    connectionForm->addRow(
        "Protocol",
        protocolValue_
    );

    connectionForm->addRow(
        "URI",
        uriValue_
    );

    connectionForm->addRow(
        "Source bytes",
        totalBytesValue_
    );

    connectionForm->addRow(
        "Chunks / buffers",
        chunksValue_
    );

    connectionForm->addRow(
        "Chunk min / last / max",
        chunkSizeValue_
    );

    connectionForm->addRow(
        "Mode",
        modeValue_
    );

    connectionForm->addRow(
        "Latency hint",
        latencyValue_
    );

    connectionForm->addRow(
        "Flags",
        flagsValue_
    );

    connectionForm->addRow(
        "SRT native stats",
        srtNativeValue_
    );

    connectionForm->addRow(
        "SRT RTT",
        srtRttValue_
    );

    connectionForm->addRow(
        "SRT bandwidth",
        srtBandwidthValue_
    );

    connectionForm->addRow(
        "SRT packets lost",
        srtLossValue_
    );

    connectionForm->addRow(
        "SRT retransmitted",
        srtRetransmitValue_
    );

    connectionForm->addRow(
        "SRT dropped",
        srtDropValue_
    );

    connectionForm->addRow(
        "SRT receive rate",
        srtRateValue_
    );

    connectionForm->addRow(
        "SRT negotiated latency",
        srtNegotiatedLatencyValue_
    );

    auto* qualityBox =
        new QGroupBox(
            "Quality checklist",
            networkSplitter
        );

    auto* qualityLayout =
        new QVBoxLayout(
            qualityBox
        );

    qualityTable_ =
        new QTableWidget(
            qualityBox
        );

    qualityTable_->setColumnCount(
        4
    );

    qualityTable_->setHorizontalHeaderLabels({
        "Metric",
        "Current",
        "Target",
        "Status"
    });

    qualityTable_->horizontalHeader()
        ->setSectionResizeMode(
            0,
            QHeaderView::Stretch
        );

    for (int column = 1;
         column < 4;
         ++column)
    {
        qualityTable_->horizontalHeader()
            ->setSectionResizeMode(
                column,
                QHeaderView::ResizeToContents
            );
    }

    qualityTable_->verticalHeader()
        ->setDefaultSectionSize(22);

    qualityTable_->setEditTriggers(
        QAbstractItemView::NoEditTriggers
    );

    qualityTable_->setSelectionMode(
        QAbstractItemView::NoSelection
    );

    qualityLayout->addWidget(
        qualityTable_
    );

    networkSplitter->addWidget(
        connectionBox
    );

    networkSplitter->addWidget(
        qualityBox
    );

    networkSplitter->setStretchFactor(
        0, 2
    );

    networkSplitter->setStretchFactor(
        1, 3
    );

    networkLayout->addWidget(
        networkSplitter,
        3
    );

    auto* hlsBox =
        new QGroupBox(
            "HLS segment publication timing",
            networkTab
        );

    auto* hlsForm =
        new QFormLayout(
            hlsBox
        );

    hlsPlaylistFetchValue_ =
        makeValueLabel(hlsBox);
    hlsTargetDurationValue_ =
        makeValueLabel(hlsBox);
    hlsSegmentDurationValue_ =
        makeValueLabel(hlsBox);
    hlsPublishIntervalValue_ =
        makeValueLabel(hlsBox);
    hlsPublishDriftValue_ =
        makeValueLabel(hlsBox);
    hlsSegmentAgeValue_ =
        makeValueLabel(hlsBox);
    hlsSequenceValue_ =
        makeValueLabel(hlsBox);
    hlsErrorValue_ =
        makeValueLabel(hlsBox);

    hlsForm->addRow(
        "Playlist GET",
        hlsPlaylistFetchValue_
    );

    hlsForm->addRow(
        "Target duration",
        hlsTargetDurationValue_
    );

    hlsForm->addRow(
        "Last EXTINF duration",
        hlsSegmentDurationValue_
    );

    hlsForm->addRow(
        "Observed publish interval",
        hlsPublishIntervalValue_
    );

    hlsForm->addRow(
        "Publish drift",
        hlsPublishDriftValue_
    );

    hlsForm->addRow(
        "Newest segment age",
        hlsSegmentAgeValue_
    );

    hlsForm->addRow(
        "Media / segment sequence",
        hlsSequenceValue_
    );

    hlsForm->addRow(
        "Playlist errors",
        hlsErrorValue_
    );

    networkLayout->addWidget(
        hlsBox
    );

    auto* nativeBox =
        new QGroupBox(
            "Native protocol statistics / raw structure",
            networkTab
        );

    auto* nativeLayout =
        new QVBoxLayout(
            nativeBox
        );

    nativeStatsText_ =
        new QPlainTextEdit(
            nativeBox
        );

    nativeStatsText_->setReadOnly(
        true
    );

    nativeStatsText_->setMaximumHeight(
        150
    );

    nativeLayout->addWidget(
        nativeStatsText_
    );

    networkLayout->addWidget(
        nativeBox,
        1
    );

    tabs_->addTab(
        networkTab,
        "Network"
    );

    // ================= TR 101 290-LIKE =================
    auto* trTab =
        new QWidget(tabs_);

    auto* trLayout =
        new QVBoxLayout(trTab);

    trLayout->setContentsMargins(
        6, 6, 6, 6
    );

    auto* trInfo =
        new QLabel(
            "<b>TR 101 290-like heuristic monitor</b> — "
            "software checks inspired by common Priority 1/2/3 "
            "transport-stream health indicators. "
            "This is not a certified ETSI measurement implementation.",
            trTab
        );

    trInfo->setWordWrap(true);
    trLayout->addWidget(trInfo);

    trTable_ =
        new QTableWidget(trTab);

    trTable_->setColumnCount(5);

    trTable_->setHorizontalHeaderLabels({
        "Priority",
        "Check",
        "Current",
        "Expectation",
        "Status"
    });

    trTable_->horizontalHeader()
        ->setSectionResizeMode(
            0,
            QHeaderView::ResizeToContents
        );

    trTable_->horizontalHeader()
        ->setSectionResizeMode(
            1,
            QHeaderView::Stretch
        );

    for (int c = 2; c < 5; ++c)
    {
        trTable_->horizontalHeader()
            ->setSectionResizeMode(
                c,
                QHeaderView::ResizeToContents
            );
    }

    trTable_->verticalHeader()
        ->setDefaultSectionSize(24);

    trTable_->setEditTriggers(
        QAbstractItemView::NoEditTriggers
    );

    trTable_->setSelectionMode(
        QAbstractItemView::NoSelection
    );

    trLayout->addWidget(trTable_);

    tabs_->addTab(
        trTab,
        "TR 101 290-like"
    );

    // ================= EVENTS =================
    auto* eventsTab =
        new QWidget(tabs_);

    auto* eventsLayout =
        new QVBoxLayout(
            eventsTab
        );

    eventsLayout->setContentsMargins(
        6, 6, 6, 6
    );

    log_ =
        new QPlainTextEdit(
            eventsTab
        );

    log_->setReadOnly(
        true
    );

    log_->setMaximumBlockCount(
        5000
    );

    eventsLayout->addWidget(
        log_
    );

    tabs_->addTab(
        eventsTab,
        "Events"
    );

    setCentralWidget(
        central
    );

    resetVisualPanels();
}

void MainWindow::resetVisualPanels()
{
    inputLamp_->reset();
    ccLamp_->reset();
    teiLamp_->reset();
    gapLamp_->reset();
    pcrLamp_->reset();
    avLamp_->reset();

    bitrateBar_->reset();
    ccBar_->reset();
    teiBar_->reset();
    gapBar_->reset();

    bitrateTrend_->clear();
    gapTrend_->clear();
    pcrTrend_->clear();
    avSyncTrend_->clear();

    pidSpectrum_->clear();

    pidTable_->setRowCount(0);
    qualityTable_->setRowCount(0);

    nativeStatsText_->clear();

    trTable_->setRowCount(0);

    monitorStatusLabel_->setText(
        "Live monitor: no TS recording"
    );

    previousCcErrors_ = previousCrcErrors_ = 0;
    previousTeiErrors_ = 0;
    previousSyncLosses_ = 0;
    previousGap250Count_ = 0;
    previousPcrRepetitionErrors_ = 0;
    previousPcrDiscontinuities_ = 0;
    previousPtsJumps_ = 0;

    previousAnalyzerDrops_ = 0;
}

void MainWindow::checkGStreamerPlugins()
{
    struct Check
    {
        const char* element;
        const char* name;
    };

    appendStatus("HLS MPEG-TS: direct Qt HTTP segment reader (no hlsdemux).");

    const Check checks[] = {
        {"udpsrc", "UDP"},
        {"souphttpsrc", "HTTP/HTTPS"},
        {"srtclientsrc", "SRT"},
        {"appsink", "appsink"},
        {"tsparse", "MPEG-TS parser"},
        {"tsdemux", "MPEG-TS demux"}
    };

    for (const auto& check : checks)
    {
        GstElementFactory* factory =
            gst_element_factory_find(
                check.element
            );

        if (factory)
        {
            appendStatus(
                QString("%1 [%2]: OK")
                    .arg(
                        check.name,
                        check.element
                    )
            );

            gst_object_unref(
                factory
            );
        }
        else
        {
            appendError(
                QString("%1 [%2]: MISSING")
                    .arg(
                        check.name,
                        check.element
                    )
            );
        }
    }
}

void MainWindow::startInput()
{
    const QString uri =
        urlEdit_->text().trimmed();

    if (uri.isEmpty())
    {
        appendError(
            "Enter an input URL first."
        );

        return;
    }

    input_.stop();
    analyzer_.reset();
    history_.reset();
    resetVisualPanels();
    hlsMonitor_.stop();

    if (input_.start(uri))
    {
        const auto info =
            input_.runtimeInfo();

        if (info.protocol ==
                InputEngine::Protocol::HLS)
        {
            hlsMonitor_.start(uri);
        }
        else
        {
            hlsMonitor_.stop();
        }

        statsElapsed_.restart();


        updateStatistics();
    }
}

void MainWindow::stopInput()
{
    hlsMonitor_.stop();
    input_.stop();
    analyzer_.finish();
}

void MainWindow::updateStatistics()
{
    qint64 elapsedMs =
        statsElapsed_.restart();

    if (elapsedMs <= 0)
        elapsedMs = 1000;

    const double seconds =
        static_cast<double>(
            elapsedMs
        ) / 1000.0;

    const auto snapshot =
        analyzer_.snapshotAndResetRates(
            seconds
        );

    const auto info =
        input_.runtimeInfo();
    const auto queue = analyzer_.queueStats();
    if(info.running) {
        history_.add(snapshot,seconds,info.connected,info.isHls,queue.droppedChunks,info.reconnects);
        QString error; if(!history_.exportPeriodic(reportDirectory_,&error)) appendError(error);
    }
    historyLabel_->setText(history_.summary());
    QStringList drift;
    if(!info.isHls && info.connected) for(const auto& p:snapshot.pids) if(p.pcrDriftValid) drift << QString("PID %1: %2 ms (%3 ppm, %4 s/h), arrival jitter max %5 ms, jumps -%6/+%7, PID gap %8 ms").arg(p.pid).arg(p.pcrDriftMs,0,'f',2).arg(p.pcrDriftPpm,0,'f',1).arg(p.pcrDriftPpm*0.0036,0,'f',3).arg(p.pcrArrivalJitterMs,0,'f',2).arg(p.pcrBackward).arg(p.pcrForward).arg(p.gapMaxMs,0,'f',2);
    driftLabel_->setText(drift.isEmpty()?"PCR drift: N/A":drift.first());
    driftLabel_->setToolTip(drift.join('\n'));
    if(info.running) stateLabel_->setText(info.connected?"State: RUNNING":"State: WAITING / RECONNECT");
    monitorStatusLabel_->setText(
        QString("Live | RAM queue: %1 KiB | dropped: %2 chunks | TS disk: 0")
            .arg(queue.queuedBytes / 1024)
            .arg(queue.droppedChunks));
    if (queue.droppedChunks > previousAnalyzerDrops_)
    {
        appendError(QString("Analyzer overload: +%1 dropped chunks; total %2 bytes")
            .arg(queue.droppedChunks - previousAnalyzerDrops_)
            .arg(queue.droppedBytes));
        previousAnalyzerDrops_ = queue.droppedChunks;
    }

    bitrateValue_->setText(
        QString("%1 Mbps")
            .arg(
                snapshot.bitrateMbps,
                0,
                'f',
                3
            )
    );

    payloadBitrateValue_->setText(
        QString("%1 Mbps")
            .arg(
                snapshot.payloadBitrateMbps,
                0,
                'f',
                3
            )
    );

    nullBitrateValue_->setText(
        QString("%1 Mbps")
            .arg(
                snapshot.nullBitrateMbps,
                0,
                'f',
                3
            )
    );

    packetValue_->setText(
        QString::number(
            snapshot.totalPackets
        )
    );

    ccValue_->setText(
        QString("CC %1 / TEI %2")
            .arg(snapshot.ccErrors)
            .arg(snapshot.teiErrors)
    );

    teiValue_->setText(
        QString::number(
            snapshot.teiErrors
        )
    );

    syncValue_->setText(
        QString::number(
            snapshot.syncLosses
        )
    );

    gapValue_->setText(
        QString("%1 / %2 ms")
            .arg(
                snapshot.maxGapMs,
                0,
                'f',
                3
            )
            .arg(
                snapshot.lastGapMs,
                0,
                'f',
                3
            )
    );

    psiValue_->setText(
        QString(
            "PAT %1 | PMT %2 | programs %3 | V/A %4/%5"
        )
            .arg(
                snapshot.patSeen
                    ? "OK"
                    : "?"
            )
            .arg(
                snapshot.pmtCount
            )
            .arg(
                snapshot.programCount
            )
            .arg(
                snapshot.videoPidCount
            )
            .arg(
                snapshot.audioPidCount
            )
    );

    if (snapshot.avSyncValid)
    {
        const QString avText =
            QString("%1 ms")
                .arg(
                    snapshot.avSyncMs,
                    0,
                    'f',
                    2
                );

        avSyncValue_->setText(
            avText
        );

        timingAvSyncValue_->setText(
            avText
        );
    }
    else
    {
        avSyncValue_->setText(
            "N/A"
        );

        timingAvSyncValue_->setText(
            "N/A"
        );
    }

    pcrIntervalValue_->setText(
        QString("%1 / %2 ms")
            .arg(
                snapshot.pcrIntervalLastMs,
                0,
                'f',
                3
            )
            .arg(
                snapshot.pcrIntervalMaxMs,
                0,
                'f',
                3
            )
    );

    pcrAverageValue_->setText(
        QString("%1 ms")
            .arg(
                snapshot.pcrIntervalAverageMs,
                0,
                'f',
                3
            )
    );

    pcrVariationValue_->setText(
        QString("%1 ms")
            .arg(
                snapshot.pcrIntervalVariationMaxMs,
                0,
                'f',
                3
            )
    );

    pcrDiscontinuityValue_->setText(
        QString::number(
            snapshot.pcrDiscontinuities
        )
    );

    ptsDtsValue_->setText(
        QString("%1 / %2")
            .arg(
                snapshot.ptsCount
            )
            .arg(
                snapshot.dtsCount
            )
    );

    ptsJumpValue_->setText(
        QString::number(
            snapshot.ptsJumps
        )
    );

    protocolValue_->setText(
        info.protocolName
    );

    uriValue_->setText(
        info.uri
    );

    totalBytesValue_->setText(
        QString::number(
            info.totalBytesReceived
        )
    );

    chunksValue_->setText(
        QString::number(
            info.chunksReceived
        )
    );

    chunkSizeValue_->setText(
        QString("%1 / %2 / %3 bytes")
            .arg(
                info.minChunkBytes
            )
            .arg(
                info.lastChunkBytes
            )
            .arg(
                info.maxChunkBytes
            )
    );

    modeValue_->setText(
        info.sourceMode.isEmpty()
            ? "-"
            : info.sourceMode
    );

    latencyValue_->setText(
        info.latencyHintMs >= 0
            ? QString("%1 ms")
                .arg(
                    info.latencyHintMs
                )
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

    flagsValue_->setText(
        flags.join(", ")
    );

    srtNativeValue_->setText(
        info.srtStatsAvailable
            ? "AVAILABLE"
            : "N/A"
    );

    srtRttValue_->setText(
        info.srtRttMs >= 0.0
            ? QString("%1 ms")
                .arg(
                    info.srtRttMs,
                    0,
                    'f',
                    3
                )
            : "N/A"
    );

    srtBandwidthValue_->setText(
        info.srtBandwidthMbps >= 0.0
            ? QString("%1 Mbps")
                .arg(
                    info.srtBandwidthMbps,
                    0,
                    'f',
                    3
                )
            : "N/A"
    );

    srtLossValue_->setText(
        info.srtPacketsLost >= 0
            ? QString::number(
                info.srtPacketsLost
              )
            : "N/A"
    );

    srtRetransmitValue_->setText(
        info.srtPacketsRetransmitted >= 0
            ? QString::number(
                info.srtPacketsRetransmitted
              )
            : "N/A (srtsrc not exposed)"
    );

    srtDropValue_->setText(
        info.srtPacketsDropped >= 0
            ? QString::number(
                info.srtPacketsDropped
              )
            : "N/A (srtsrc not exposed)"
    );

    srtRateValue_->setText(
        info.srtReceiveRateMbps >= 0.0
            ? QString("%1 Mbps")
                .arg(
                    info.srtReceiveRateMbps,
                    0,
                    'f',
                    3
                )
            : "N/A"
    );

    srtNegotiatedLatencyValue_->setText(
        info.srtNegotiatedLatencyMs >= 0
            ? QString("%1 ms")
                .arg(
                    info.srtNegotiatedLatencyMs
                )
            : "N/A"
    );

    nativeStatsText_->setPlainText(
        info.srtStatsText
    );

    bitrateBar_->setValue(
        snapshot.bitrateMbps
    );

    ccBar_->setValue(
        static_cast<double>(
            snapshot.ccErrors
        )
    );

    teiBar_->setValue(
        static_cast<double>(
            snapshot.teiErrors
        )
    );

    gapBar_->setValue(
        snapshot.maxGapMs
    );

    bitrateTrend_->addPoint(
        snapshot.bitrateMbps
    );

    gapTrend_->addPoint(
        snapshot.lastGapMs
    );

    pcrTrend_->addPoint(
        snapshot.pcrIntervalVariationMaxMs
    );

    if (snapshot.avSyncValid)
    {
        avSyncTrend_->addPoint(
            snapshot.avSyncMs
        );
    }

    if (info.running &&
        snapshot.totalPackets > 0)
    {
        inputLamp_->setState(
            StatusLampWidget::State::Good
        );

        inputLamp_->setText(
            "LOCK"
        );
    }
    else if (info.running)
    {
        inputLamp_->setState(
            StatusLampWidget::State::Warning
        );

        inputLamp_->setText(
            "NO TS"
        );
    }
    else
    {
        inputLamp_->setState(
            StatusLampWidget::State::Off
        );

        inputLamp_->setText(
            "STOP"
        );
    }

    if (snapshot.ccErrors == previousCcErrors_)
    {
        ccLamp_->setState(
            StatusLampWidget::State::Good
        );

        ccLamp_->setText(
            "OK"
        );
    }
    else if (snapshot.ccErrors < 5)
    {
        ccLamp_->setState(
            StatusLampWidget::State::Warning
        );

        ccLamp_->setText(
            QString::number(
                snapshot.ccErrors
            )
        );
    }
    else
    {
        ccLamp_->setState(
            StatusLampWidget::State::Alarm
        );

        ccLamp_->setText(
            QString::number(
                snapshot.ccErrors
            )
        );
    }

    if (snapshot.teiErrors == previousTeiErrors_)
    {
        teiLamp_->setState(
            StatusLampWidget::State::Good
        );

        teiLamp_->setText(
            "OK"
        );
    }
    else
    {
        teiLamp_->setState(
            snapshot.teiErrors < 3
                ? StatusLampWidget::State::Warning
                : StatusLampWidget::State::Alarm
        );

        teiLamp_->setText(
            QString::number(
                snapshot.teiErrors
            )
        );
    }

    if (info.isHls || snapshot.intervalGapMaxMs < 50.0)
    {
        gapLamp_->setState(
            StatusLampWidget::State::Good
        );

        gapLamp_->setText(
            "OK"
        );
    }
    else if (snapshot.intervalGapMaxMs < 150.0)
    {
        gapLamp_->setState(
            StatusLampWidget::State::Warning
        );

        gapLamp_->setText(
            QString("%1 ms")
                .arg(
                    snapshot.maxGapMs,
                    0,
                    'f',
                    1
                )
        );
    }
    else
    {
        gapLamp_->setState(
            StatusLampWidget::State::Alarm
        );

        gapLamp_->setText(
            QString("%1 ms")
                .arg(
                    snapshot.maxGapMs,
                    0,
                    'f',
                    1
                )
        );
    }

    if (snapshot.pcrPidCount == 0)
    {
        pcrLamp_->setState(
            info.running
                ? StatusLampWidget::State::Warning
                : StatusLampWidget::State::Off
        );

        pcrLamp_->setText(
            "NO PCR"
        );
    }
    else if (
        snapshot.pcrDiscontinuities == 0 &&
        snapshot.pcrIntervalMaxMs <= 100.0)
    {
        pcrLamp_->setState(
            StatusLampWidget::State::Good
        );

        pcrLamp_->setText(
            "OK"
        );
    }
    else
    {
        pcrLamp_->setState(
            StatusLampWidget::State::Warning
        );

        pcrLamp_->setText(
            QString("%1 ms")
                .arg(
                    snapshot.pcrIntervalMaxMs,
                    0,
                    'f',
                    1
                )
        );
    }

    if (!snapshot.avSyncValid)
    {
        avLamp_->setState(
            StatusLampWidget::State::Off
        );

        avLamp_->setText(
            "N/A"
        );
    }
    else if (
        std::abs(snapshot.avSyncMs) <= 100.0)
    {
        avLamp_->setState(
            StatusLampWidget::State::Good
        );

        avLamp_->setText(
            QString("%1 ms")
                .arg(
                    snapshot.avSyncMs,
                    0,
                    'f',
                    0
                )
        );
    }
    else if (
        std::abs(snapshot.avSyncMs) <= 250.0)
    {
        avLamp_->setState(
            StatusLampWidget::State::Warning
        );

        avLamp_->setText(
            QString("%1 ms")
                .arg(
                    snapshot.avSyncMs,
                    0,
                    'f',
                    0
                )
        );
    }
    else
    {
        avLamp_->setState(
            StatusLampWidget::State::Alarm
        );

        avLamp_->setText(
            QString("%1 ms")
                .arg(
                    snapshot.avSyncMs,
                    0,
                    'f',
                    0
                )
        );
    }

    updatePidTable(
        snapshot.pids
    );

    pidSpectrum_->setPids(
        snapshot.pids
    );

    const auto hlsStats =
        hlsMonitor_.stats();

    updateHlsPanel(
        hlsStats
    );

    updateQualityTable(
        info,
        snapshot
    );

    updateTrTable(info,snapshot);
    monitorStatusLabel_->setToolTip(QString("PAT current: %1 | Missing PMTs: %2 | PSI CRC errors: %3").arg(snapshot.patCurrent?"YES":"NO").arg(snapshot.missingPmts).arg(snapshot.crcErrors));

    evaluateEvents(
        info,
        snapshot
    );
}

void MainWindow::updateHlsPanel(
    const HlsMonitor::Stats& stats)
{
    if (!stats.active &&
        !stats.mediaPlaylist &&
        !stats.masterPlaylist)
    {
        hlsPlaylistFetchValue_->setText("N/A");
        hlsTargetDurationValue_->setText("N/A");
        hlsSegmentDurationValue_->setText("N/A");
        hlsPublishIntervalValue_->setText("N/A");
        hlsPublishDriftValue_->setText("N/A");
        hlsSegmentAgeValue_->setText("N/A");
        hlsSequenceValue_->setText("N/A");
        hlsErrorValue_->setText("N/A");
        return;
    }

    hlsPlaylistFetchValue_->setText(
        QString("%1 ms")
            .arg(
                stats.playlistFetchMs,
                0,
                'f',
                1
            )
    );

    hlsTargetDurationValue_->setText(
        stats.targetDurationSec > 0.0
            ? QString("%1 s")
                .arg(
                    stats.targetDurationSec,
                    0,
                    'f',
                    3
                )
            : "N/A"
    );

    hlsSegmentDurationValue_->setText(
        stats.lastSegmentDurationSec > 0.0
            ? QString("%1 s")
                .arg(
                    stats.lastSegmentDurationSec,
                    0,
                    'f',
                    3
                )
            : "N/A"
    );

    hlsPublishIntervalValue_->setText(
        stats.observedPublishIntervalMs > 0.0
            ? QString("%1 ms (avg %2)")
                .arg(
                    stats.observedPublishIntervalMs,
                    0,
                    'f',
                    1
                )
                .arg(
                    stats.averagePublishIntervalMs,
                    0,
                    'f',
                    1
                )
            : "waiting"
    );

    hlsPublishDriftValue_->setText(
        stats.segmentChanges > 1
            ? QString("%1 ms")
                .arg(
                    stats.publishDriftMs,
                    0,
                    'f',
                    1
                )
            : "waiting"
    );

    hlsSegmentAgeValue_->setText(
        stats.segmentChanges > 0
            ? QString("%1 ms")
                .arg(
                    stats.segmentAgeMs,
                    0,
                    'f',
                    0
                )
            : "waiting"
    );

    hlsSequenceValue_->setText(
        QString("%1 / %2")
            .arg(stats.mediaSequence)
            .arg(stats.lastSegmentSequence)
    );

    hlsErrorValue_->setText(
        QString("%1 / %2 requests")
            .arg(stats.playlistErrors)
            .arg(stats.playlistRequests)
    );
}

void MainWindow::updateTrTable(
    const InputEngine::RuntimeInfo& info,
    const TsAnalyzer::Snapshot& snapshot)
{
    Q_UNUSED(info);

    struct Row
    {
        QString priority;
        QString check;
        QString current;
        QString expected;
        QString status;
        QColor color;
    };

    QList<Row> rows;

    const QColor passColor(
        40, 200, 90, 70
    );

    const QColor warnColor(
        244, 181, 44, 90
    );

    const QColor failColor(
        232, 76, 61, 90
    );

    const QColor infoColor(
        70, 120, 170, 70
    );

    auto add =
        [&](const QString& priority,
            const QString& check,
            const QString& current,
            const QString& expected,
            const QString& status,
            const QColor& color)
    {
        rows.push_back(
            Row{
                priority,
                check,
                current,
                expected,
                status,
                color
            }
        );
    };

    const bool enoughData =
        snapshot.totalPackets > 1000;

    add(
        "P1",
        "TS sync / sync byte",
        QString::number(snapshot.syncLosses),
        "0",
        snapshot.syncLosses == 0
            ? "PASS"
            : "FAIL",
        snapshot.syncLosses == 0
            ? passColor
            : failColor
    );

    add(
        "P1",
        "PAT presence",
        snapshot.patSeen
            ? "present"
            : "missing",
        "present",
        snapshot.patSeen
            ? "PASS"
            : (enoughData ? "FAIL" : "WAIT"),
        snapshot.patSeen
            ? passColor
            : (enoughData ? failColor : warnColor)
    );

    add(
        "P1",
        "Continuity counter",
        QString::number(snapshot.ccErrors),
        "0 errors",
        snapshot.ccErrors == 0
            ? "PASS"
            : "FAIL",
        snapshot.ccErrors == 0
            ? passColor
            : failColor
    );

    add(
        "P1",
        "PMT presence",
        QString::number(snapshot.pmtCount),
        ">= 1 when programs exist",
        snapshot.pmtCount > 0
            ? "PASS"
            : (enoughData ? "FAIL" : "WAIT"),
        snapshot.pmtCount > 0
            ? passColor
            : (enoughData ? failColor : warnColor)
    );

    add(
        "P2",
        "Transport error indicator",
        QString::number(snapshot.teiErrors),
        "0",
        snapshot.teiErrors == 0
            ? "PASS"
            : "FAIL",
        snapshot.teiErrors == 0
            ? passColor
            : failColor
    );

    add(
        "P2",
        "PCR repetition heuristic",
        QString("%1 errors, max %2 ms")
            .arg(snapshot.pcrRepetitionErrors)
            .arg(
                snapshot.pcrIntervalMaxMs,
                0,
                'f',
                3
            ),
        "<= 100 ms",
        snapshot.pcrPidCount == 0
            ? "N/M"
            : (
                snapshot.pcrRepetitionErrors == 0
                    ? "PASS"
                    : "FAIL"
              ),
        snapshot.pcrPidCount == 0
            ? infoColor
            : (
                snapshot.pcrRepetitionErrors == 0
                    ? passColor
                    : failColor
              )
    );

    add(
        "P2",
        "PCR discontinuity",
        QString::number(
            snapshot.pcrDiscontinuities
        ),
        "0 unexpected",
        snapshot.pcrDiscontinuities == 0
            ? "PASS"
            : "WARN",
        snapshot.pcrDiscontinuities == 0
            ? passColor
            : warnColor
    );

    add(
        "P2",
        "PTS jump heuristic",
        QString::number(snapshot.ptsJumps),
        "0",
        snapshot.ptsJumps == 0
            ? "PASS"
            : "WARN",
        snapshot.ptsJumps == 0
            ? passColor
            : warnColor
    );

    add(
        "P3",
        "NIT PID 0x0010",
        snapshot.nitPidSeen
            ? "seen"
            : "not seen",
        "profile dependent",
        snapshot.nitPidSeen
            ? "INFO"
            : "N/M",
        infoColor
    );

    add(
        "P3",
        "SDT/BAT PID 0x0011",
        snapshot.sdtBatPidSeen
            ? "seen"
            : "not seen",
        "profile dependent",
        snapshot.sdtBatPidSeen
            ? "INFO"
            : "N/M",
        infoColor
    );

    add(
        "P3",
        "EIT PID 0x0012",
        snapshot.eitPidSeen
            ? "seen"
            : "not seen",
        "profile dependent",
        snapshot.eitPidSeen
            ? "INFO"
            : "N/M",
        infoColor
    );

    add(
        "P3",
        "TDT/TOT PID 0x0014",
        snapshot.tdtTotPidSeen
            ? "seen"
            : "not seen",
        "profile dependent",
        snapshot.tdtTotPidSeen
            ? "INFO"
            : "N/M",
        infoColor
    );

    if (snapshot.avSyncValid)
    {
        const double absolute =
            std::abs(snapshot.avSyncMs);

        add(
            "P3",
            "A/V PTS delta heuristic",
            QString("%1 ms")
                .arg(
                    snapshot.avSyncMs,
                    0,
                    'f',
                    2
                ),
            "|delta| <= 100 ms",
            absolute <= 100.0
                ? "PASS"
                : (
                    absolute <= 250.0
                        ? "WARN"
                        : "FAIL"
                  ),
            absolute <= 100.0
                ? passColor
                : (
                    absolute <= 250.0
                        ? warnColor
                        : failColor
                  )
        );
    }
    else
    {
        add(
            "P3",
            "A/V PTS delta heuristic",
            "N/A",
            "A+V PTS required",
            "N/M",
            infoColor
        );
    }

    trTable_->setRowCount(rows.size());

    for (int row = 0;
         row < rows.size();
         ++row)
    {
        const auto& value =
            rows.at(row);

        const QString columns[] = {
            value.priority,
            value.check,
            value.current,
            value.expected,
            value.status
        };

        for (int column = 0;
             column < 5;
             ++column)
        {
            auto* item =
                new QTableWidgetItem(
                    columns[column]
                );

            item->setBackground(
                value.color
            );

            trTable_->setItem(
                row,
                column,
                item
            );
        }
    }
}

void MainWindow::evaluateEvents(
    const InputEngine::RuntimeInfo& info,
    const TsAnalyzer::Snapshot& snapshot)
{
    if (!info.running)
        return;

    const auto report = [this](const QString& name, quint64 now, quint64& previous)
    {
        if (now > previous)
            appendStatus(QString("%1: +%2 (total %3)")
                .arg(name).arg(now - previous).arg(now));
        previous = now;
    };
    report("TS sync loss", snapshot.syncLosses, previousSyncLosses_);
    report("TEI error", snapshot.teiErrors, previousTeiErrors_);
    report("PSI CRC error",snapshot.crcErrors,previousCrcErrors_);
    report("CC error", snapshot.ccErrors, previousCcErrors_);
    if (info.protocol != InputEngine::Protocol::HLS)
        report("Input gap > 250 ms", snapshot.gapsOver250Ms, previousGap250Count_);
    report("PCR repetition", snapshot.pcrRepetitionErrors, previousPcrRepetitionErrors_);
    report("PCR discontinuity", snapshot.pcrDiscontinuities, previousPcrDiscontinuities_);
    report("PTS jump", snapshot.ptsJumps, previousPtsJumps_);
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

    auto add =
        [&](const QString& metric,
            const QString& current,
            const QString& target,
            int status)
    {
        Row row;

        row.metric =
            metric;

        row.current =
            current;

        row.target =
            target;

        if (status == 2)
        {
            row.status =
                "GOOD";

            row.color =
                QColor(
                    40,
                    200,
                    90,
                    70
                );
        }
        else if (status == 1)
        {
            row.status =
                "WARNING";

            row.color =
                QColor(
                    244,
                    181,
                    44,
                    90
                );
        }
        else
        {
            row.status =
                "ALARM";

            row.color =
                QColor(
                    232,
                    76,
                    61,
                    90
                );
        }

        rows.push_back(
            row
        );
    };

    add(
        "Input running",
        boolText(info.running),
        "YES",
        info.running ? 2 : 0
    );

    add(
        "TS lock",
        snapshot.totalPackets > 0
            ? "LOCK"
            : "NO TS",
        "LOCK",
        snapshot.totalPackets > 0
            ? 2
            : (info.running ? 1 : 0)
    );

    add(
        "CC errors",
        QString::number(
            snapshot.ccErrors
        ),
        "0",
        snapshot.ccErrors == 0
            ? 2
            : (snapshot.ccErrors < 5 ? 1 : 0)
    );

    add(
        "TEI errors",
        QString::number(
            snapshot.teiErrors
        ),
        "0",
        snapshot.teiErrors == 0
            ? 2
            : (snapshot.teiErrors < 3 ? 1 : 0)
    );

    add(
        "Sync losses",
        QString::number(
            snapshot.syncLosses
        ),
        "0",
        snapshot.syncLosses == 0
            ? 2
            : (snapshot.syncLosses < 3 ? 1 : 0)
    );

    const double gapGood =
        info.protocol ==
            InputEngine::Protocol::HLS
                ? 250.0
                : (
                    info.protocol ==
                        InputEngine::Protocol::HTTP
                            ? 100.0
                            : 50.0
                  );

    add(
        "Max input gap",
        QString("%1 ms")
            .arg(
                snapshot.maxGapMs,
                0,
                'f',
                2
            ),
        QString("< %1 ms")
            .arg(
                gapGood,
                0,
                'f',
                0
            ),
        snapshot.maxGapMs < gapGood
            ? 2
            : (
                snapshot.maxGapMs <
                    gapGood * 2.0
                        ? 1
                        : 0
              )
    );

    add(
        "PAT",
        snapshot.patSeen
            ? "YES"
            : "NO",
        "YES",
        snapshot.patSeen
            ? 2
            : 0
    );

    add(
        "PMT",
        QString::number(
            snapshot.pmtCount
        ),
        ">= 1",
        snapshot.pmtCount >= 1
            ? 2
            : 0
    );

    add(
        "PCR present",
        QString::number(
            snapshot.pcrPidCount
        ),
        ">= 1 PID",
        snapshot.pcrPidCount >= 1
            ? 2
            : 0
    );

    add(
        "PCR interval max",
        QString("%1 ms")
            .arg(
                snapshot.pcrIntervalMaxMs,
                0,
                'f',
                3
            ),
        "<= 100 ms heuristic",
        snapshot.pcrPidCount == 0
            ? 0
            : (
                snapshot.pcrIntervalMaxMs <= 100.0
                    ? 2
                    : (
                        snapshot.pcrIntervalMaxMs <= 150.0
                            ? 1
                            : 0
                      )
              )
    );

    add(
        "PCR discontinuities",
        QString::number(
            snapshot.pcrDiscontinuities
        ),
        "0",
        snapshot.pcrDiscontinuities == 0
            ? 2
            : 0
    );

    add(
        "PTS jumps",
        QString::number(
            snapshot.ptsJumps
        ),
        "0",
        snapshot.ptsJumps == 0
            ? 2
            : (
                snapshot.ptsJumps < 3
                    ? 1
                    : 0
              )
    );

    if (snapshot.avSyncValid)
    {
        const double absAv =
            std::abs(
                snapshot.avSyncMs
            );

        add(
            "A/V PTS delta",
            QString("%1 ms")
                .arg(
                    snapshot.avSyncMs,
                    0,
                    'f',
                    2
                ),
            "|delta| <= 100 ms heuristic",
            absAv <= 100.0
                ? 2
                : (
                    absAv <= 250.0
                        ? 1
                        : 0
                  )
        );
    }

    switch (info.protocol)
    {
    case InputEngine::Protocol::UDP:
        add(
            "UDP data flow",
            info.chunksReceived > 0
                ? "ACTIVE"
                : "IDLE",
            "ACTIVE",
            info.chunksReceived > 0
                ? 2
                : 0
        );

        add(
            "UDP multicast",
            boolText(
                info.isMulticast
            ),
            "source dependent",
            2
        );

        add(
            "UDP buffer payload size",
            QString("%1/%2/%3 B")
                .arg(
                    info.minChunkBytes
                )
                .arg(
                    info.lastChunkBytes
                )
                .arg(
                    info.maxChunkBytes
                ),
            "stable preferred",
            2
        );
        break;

    case InputEngine::Protocol::SRT:
        add(
            "SRT data flow",
            info.chunksReceived > 0
                ? "ACTIVE"
                : "IDLE",
            "ACTIVE",
            info.chunksReceived > 0
                ? 2
                : 0
        );

        add(
            "SRT latency hint",
            info.latencyHintMs >= 0
                ? QString("%1 ms")
                    .arg(
                        info.latencyHintMs
                    )
                : "N/A",
            "configured",
            info.latencyHintMs >= 0
                ? 2
                : 1
        );

        add(
            "SRT native stats",
            info.srtStatsAvailable
                ? "AVAILABLE"
                : "N/A",
            "AVAILABLE",
            info.srtStatsAvailable
                ? 2
                : 1
        );

        add(
            "SRT receiver loss",
            info.srtPacketsLost >= 0
                ? QString::number(info.srtPacketsLost)
                : "N/A",
            "0 preferred",
            info.srtPacketsLost < 0
                ? 1
                : (
                    info.srtPacketsLost == 0
                        ? 2
                        : 0
                  )
        );

        add(
            "SRT retransmit counter",
            info.srtPacketsRetransmitted >= 0
                ? QString::number(
                    info.srtPacketsRetransmitted
                  )
                : "N/A in srtsrc stats",
            "observe when exposed",
            info.srtPacketsRetransmitted < 0
                ? 1
                : 2
        );

        add(
            "SRT drop counter",
            info.srtPacketsDropped >= 0
                ? QString::number(
                    info.srtPacketsDropped
                  )
                : "N/A in srtsrc stats",
            "0 preferred",
            info.srtPacketsDropped < 0
                ? 1
                : (
                    info.srtPacketsDropped == 0
                        ? 2
                        : 0
                  )
        );

        break;

    case InputEngine::Protocol::HTTP:
        add(
            "HTTP data flow",
            info.chunksReceived > 0
                ? "ACTIVE"
                : "IDLE",
            "ACTIVE",
            info.chunksReceived > 0
                ? 2
                : 0
        );

        add(
            "HTTPS",
            boolText(
                info.secureHttp
            ),
            "optional",
            2
        );
        break;

    case InputEngine::Protocol::HLS:
        add(
            "HLS source",
            info.isHls
                ? "DETECTED"
                : "NO",
            "DETECTED",
            info.isHls
                ? 2
                : 0
        );

        add(
            "HLS TS payload",
            snapshot.totalPackets > 0
                ? "YES"
                : "NO / fMP4",
            "YES for TS analyzer",
            snapshot.totalPackets > 0
                ? 2
                : 1
        );

        {
            const auto hls =
                hlsMonitor_.stats();

            add(
                "HLS playlist GET",
                hls.playlistRequests > 0
                    ? QString("%1 ms")
                        .arg(
                            hls.playlistFetchMs,
                            0,
                            'f',
                            1
                        )
                    : "waiting",
                "< 500 ms heuristic",
                hls.playlistRequests == 0
                    ? 1
                    : (
                        hls.playlistFetchMs < 500.0
                            ? 2
                            : (
                                hls.playlistFetchMs < 1000.0
                                    ? 1
                                    : 0
                              )
                      )
            );

            if (hls.segmentChanges > 1)
            {
                const double drift =
                    std::abs(
                        hls.publishDriftMs
                    );

                add(
                    "HLS segment publish drift",
                    QString("%1 ms")
                        .arg(
                            hls.publishDriftMs,
                            0,
                            'f',
                            1
                        ),
                    "|drift| < 500 ms heuristic",
                    drift < 500.0
                        ? 2
                        : (
                            drift < 1500.0
                                ? 1
                                : 0
                          )
                );
            }

            if (hls.targetDurationSec > 0.0 &&
                hls.segmentChanges > 0)
            {
                const double ageLimit =
                    hls.targetDurationSec *
                    2000.0;

                add(
                    "HLS newest segment age",
                    QString("%1 ms")
                        .arg(
                            hls.segmentAgeMs,
                            0,
                            'f',
                            0
                        ),
                    QString("< %1 ms")
                        .arg(
                            ageLimit,
                            0,
                            'f',
                            0
                        ),
                    hls.segmentAgeMs < ageLimit
                        ? 2
                        : 0
                );
            }
        }

        break;

    default:
        break;
    }

    qualityTable_->setRowCount(
        rows.size()
    );

    for (int rowIndex = 0;
         rowIndex < rows.size();
         ++rowIndex)
    {
        const auto& row =
            rows.at(rowIndex);

        const QString values[] = {
            row.metric,
            row.current,
            row.target,
            row.status
        };

        for (int column = 0;
             column < 4;
             ++column)
        {
            auto* item =
                new QTableWidgetItem(
                    values[column]
                );

            item->setBackground(
                row.color
            );

            qualityTable_->setItem(
                rowIndex,
                column,
                item
            );
        }
    }
}

void MainWindow::updatePidTable(
    const QVector<
        TsAnalyzer::PidSnapshot>& pids)
{
    pidTable_->setRowCount(
        pids.size()
    );

    int row = 0;

    for (const auto& pid : pids)
    {
        const QString pidHex =
            QString("0x%1 (%2)")
                .arg(
                    pid.pid,
                    4,
                    16,
                    QLatin1Char('0')
                )
                .arg(
                    pid.pid
                )
                .toUpper();

        auto setCell =
            [this, row](
                int column,
                const QString& text)
        {
            auto* item =
                new QTableWidgetItem(
                    text
                );

            if (column != 1)
            {
                item->setTextAlignment(
                    Qt::AlignRight |
                    Qt::AlignVCenter
                );
            }

            pidTable_->setItem(
                row,
                column,
                item
            );
        };

        setCell(
            0,
            pidHex
        );

        setCell(
            1,
            pid.type
        );

        setCell(
            2,
            QString::number(
                pid.bitrateMbps,
                'f',
                3
            )
        );

        setCell(
            3,
            QString::number(
                pid.packets
            )
        );

        setCell(
            4,
            QString::number(
                pid.ccErrors
            )
        );

        setCell(
            5,
            QString::number(
                pid.teiErrors
            )
        );

        setCell(
            6,
            QString::number(
                pid.pcrCount
            )
        );

        setCell(
            7,
            pid.pcrCount > 0
                ? QString::number(
                    pid.pcrIntervalMaxMs,
                    'f',
                    3
                  )
                : "-"
        );

        setCell(
            8,
            pid.pcrCount > 0
                ? QString::number(
                    pid.pcrIntervalVariationMaxMs,
                    'f',
                    3
                  )
                : "-"
        );

        setCell(
            9,
            pid.ptsValid
                ? QString::number(
                    pid.ptsMs,
                    'f',
                    3
                  )
                : "-"
        );

        setCell(
            10,
            pid.dtsValid
                ? QString::number(
                    pid.dtsMs,
                    'f',
                    3
                  )
                : "-"
        );

        setCell(
            11,
            QString::number(
                pid.ptsJumps
            )
        );

        ++row;
    }
}

void MainWindow::appendStatus(
    const QString& text)
{
    const QString timestamp =
        QDateTime::currentDateTime()
            .toString(
                "yyyy-MM-dd HH:mm:ss.zzz"
            );

    log_->appendPlainText(
        QString("[%1] %2")
            .arg(
                timestamp,
                text
            )
    );
}

void MainWindow::appendError(
    const QString& text)
{
    appendStatus(
        QString("ERROR: %1")
            .arg(
                text
            )
    );
}

void MainWindow::showAbout()
{
    const QString gstVersion =
        QString::fromUtf8(
            gst_version_string()
        );

    const QString qtVersion =
        QString::fromLatin1(
            qVersion()
        );

    const QString platform =
        QSysInfo::prettyProductName();

    const QString text =
        QString(
            "<div style='min-width:440px'>"
            "<h2 style='margin-bottom:4px'>StreamScope</h2>"
            "<p><b>Версия:</b> 0.8.0</p>"
            "<p><b>Автор:</b> Лукомский Виталий<br>"
            "<b>E-mail:</b> "
            "<a href='mailto:monkipnet@gmail.com'>"
            "monkipnet@gmail.com"
            "</a></p>"
            "<p>Профессиональный программный анализатор "
            "UDP / SRT / HTTP / HLS / MPEG-TS потоков.</p>"
            "<hr>"
            "<p><b>Qt:</b> %1<br>"
            "<b>GStreamer:</b> %2<br>"
            "<b>Система:</b> %3</p>"
            "<p style='color:#8899aa'>"
            "TR 101 290-like diagnostics, PCR/PTS/DTS, "
            "A/V sync, PID spectrum, HLS timing, "
            "SRT statistics and continuous analysis without TS recording."
            "</p>"
            "</div>"
        )
        .arg(
            qtVersion.toHtmlEscaped(),
            gstVersion.toHtmlEscaped(),
            platform.toHtmlEscaped()
        );

    QMessageBox about(this);
    about.setWindowTitle("О программе StreamScope");
    about.setIcon(QMessageBox::Information);
    about.setTextFormat(Qt::RichText);
    about.setText(text);
    about.setStandardButtons(QMessageBox::Ok);
    about.exec();
}

void MainWindow::onRunningChanged(
    bool running)
{
    startButton_->setEnabled(
        !running
    );

    stopButton_->setEnabled(
        running
    );

    urlEdit_->setEnabled(
        !running
    );

    stateLabel_->setText(
        running
            ? "State: RUNNING"
            : "State: STOPPED"
    );

    if (!running)
    {
        hlsMonitor_.stop();
        analyzer_.finish();

        inputLamp_->setState(
            StatusLampWidget::State::Off
        );

        inputLamp_->setText(
            "STOP"
        );
    }
}
