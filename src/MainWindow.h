#pragma once

#include "InputEngine.h"
#include "TsAnalyzer.h"
#include "HlsMonitor.h"
#include "AnalysisWorker.h"
#include "MonitorHistory.h"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QTimer>

class QLabel;
class QLineEdit;
class QPushButton;
class QPlainTextEdit;
class QTableWidget;
class QTabWidget;

class LevelBarWidget;
class TrendWidget;
class StatusLampWidget;
class PidSpectrumWidget;

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

private slots:
    void startInput();
    void stopInput();

    void updateStatistics();

    void appendStatus(
        const QString& text
    );

    void appendError(
        const QString& text
    );

    void onRunningChanged(
        bool running
    );

    void showAbout();

private:
    void buildUi();
    void checkGStreamerPlugins();

    void updatePidTable(
        const QVector<
            TsAnalyzer::PidSnapshot>& pids
    );

    void updateQualityTable(
        const InputEngine::RuntimeInfo& info,
        const TsAnalyzer::Snapshot& snapshot
    );

    void updateTrTable(
        const InputEngine::RuntimeInfo& info,
        const TsAnalyzer::Snapshot& snapshot
    );

    void updateHlsPanel(
        const HlsMonitor::Stats& stats
    );

    void evaluateEvents(
        const InputEngine::RuntimeInfo& info,
        const TsAnalyzer::Snapshot& snapshot
    );

    void resetVisualPanels();

    AnalysisWorker analyzer_;
    InputEngine input_;
    HlsMonitor hlsMonitor_;
    MonitorHistory history_;
    QString reportDirectory_;
    QLabel* historyLabel_ = nullptr;
    QLabel* driftLabel_ = nullptr;

    QLineEdit* urlEdit_ = nullptr;
    QPushButton* startButton_ = nullptr;
    QPushButton* stopButton_ = nullptr;

    QLabel* stateLabel_ = nullptr;
    QLabel* gstVersionLabel_ = nullptr;
    QLabel* monitorStatusLabel_ = nullptr;

    QLabel* bitrateValue_ = nullptr;
    QLabel* payloadBitrateValue_ = nullptr;
    QLabel* nullBitrateValue_ = nullptr;
    QLabel* packetValue_ = nullptr;
    QLabel* ccValue_ = nullptr;
    QLabel* teiValue_ = nullptr;
    QLabel* syncValue_ = nullptr;
    QLabel* gapValue_ = nullptr;
    QLabel* psiValue_ = nullptr;
    QLabel* avSyncValue_ = nullptr;

    QLabel* pcrIntervalValue_ = nullptr;
    QLabel* pcrAverageValue_ = nullptr;
    QLabel* pcrVariationValue_ = nullptr;
    QLabel* pcrDiscontinuityValue_ = nullptr;
    QLabel* ptsDtsValue_ = nullptr;
    QLabel* ptsJumpValue_ = nullptr;
    QLabel* timingAvSyncValue_ = nullptr;

    QLabel* protocolValue_ = nullptr;
    QLabel* uriValue_ = nullptr;
    QLabel* totalBytesValue_ = nullptr;
    QLabel* chunksValue_ = nullptr;
    QLabel* chunkSizeValue_ = nullptr;
    QLabel* modeValue_ = nullptr;
    QLabel* latencyValue_ = nullptr;
    QLabel* flagsValue_ = nullptr;
    QLabel* srtNativeValue_ = nullptr;
    QLabel* srtRttValue_ = nullptr;
    QLabel* srtBandwidthValue_ = nullptr;
    QLabel* srtLossValue_ = nullptr;
    QLabel* srtRetransmitValue_ = nullptr;
    QLabel* srtDropValue_ = nullptr;
    QLabel* srtRateValue_ = nullptr;
    QLabel* srtNegotiatedLatencyValue_ = nullptr;

    QLabel* hlsPlaylistFetchValue_ = nullptr;
    QLabel* hlsTargetDurationValue_ = nullptr;
    QLabel* hlsSegmentDurationValue_ = nullptr;
    QLabel* hlsPublishIntervalValue_ = nullptr;
    QLabel* hlsPublishDriftValue_ = nullptr;
    QLabel* hlsSegmentAgeValue_ = nullptr;
    QLabel* hlsSequenceValue_ = nullptr;
    QLabel* hlsErrorValue_ = nullptr;

    StatusLampWidget* inputLamp_ = nullptr;
    StatusLampWidget* ccLamp_ = nullptr;
    StatusLampWidget* teiLamp_ = nullptr;
    StatusLampWidget* gapLamp_ = nullptr;
    StatusLampWidget* pcrLamp_ = nullptr;
    StatusLampWidget* avLamp_ = nullptr;

    LevelBarWidget* bitrateBar_ = nullptr;
    LevelBarWidget* ccBar_ = nullptr;
    LevelBarWidget* teiBar_ = nullptr;
    LevelBarWidget* gapBar_ = nullptr;

    TrendWidget* bitrateTrend_ = nullptr;
    TrendWidget* gapTrend_ = nullptr;
    TrendWidget* pcrTrend_ = nullptr;
    TrendWidget* avSyncTrend_ = nullptr;

    PidSpectrumWidget* pidSpectrum_ = nullptr;

    QTableWidget* pidTable_ = nullptr;
    QTableWidget* qualityTable_ = nullptr;
    QTableWidget* trTable_ = nullptr;

    QPlainTextEdit* nativeStatsText_ = nullptr;
    QPlainTextEdit* log_ = nullptr;

    QTabWidget* tabs_ = nullptr;

    quint64 previousAnalyzerDrops_ = 0;

    quint64 previousCcErrors_ = 0, previousCrcErrors_ = 0;
    quint64 previousTeiErrors_ = 0;
    quint64 previousSyncLosses_ = 0;
    quint64 previousGap250Count_ = 0;
    quint64 previousPcrRepetitionErrors_ = 0;
    quint64 previousPcrDiscontinuities_ = 0;
    quint64 previousPtsJumps_ = 0;



    QTimer statsTimer_;
    QElapsedTimer statsElapsed_;
};
