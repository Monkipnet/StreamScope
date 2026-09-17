#pragma once

#include "InputEngine.h"
#include "TsAnalyzer.h"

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

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void startInput();
    void stopInput();
    void onDataReceived(const QByteArray& data, qint64 arrivalNs);
    void updateStatistics();
    void appendStatus(const QString& text);
    void appendError(const QString& text);
    void onRunningChanged(bool running);

private:
    void buildUi();
    void checkGStreamerPlugins();
    void updatePidTable(const QVector<TsAnalyzer::PidSnapshot>& pids);
    void updateQualityTable(
        const InputEngine::RuntimeInfo& info,
        const TsAnalyzer::Snapshot& snapshot
    );
    void resetVisualPanels();

    InputEngine input_;
    TsAnalyzer analyzer_;

    QLineEdit* urlEdit_ = nullptr;
    QPushButton* startButton_ = nullptr;
    QPushButton* stopButton_ = nullptr;

    QLabel* stateLabel_ = nullptr;
    QLabel* gstVersionLabel_ = nullptr;

    QLabel* bitrateValue_ = nullptr;
    QLabel* payloadBitrateValue_ = nullptr;
    QLabel* nullBitrateValue_ = nullptr;
    QLabel* packetValue_ = nullptr;
    QLabel* ccValue_ = nullptr;
    QLabel* teiValue_ = nullptr;
    QLabel* syncValue_ = nullptr;
    QLabel* gapValue_ = nullptr;
    QLabel* gapCountersValue_ = nullptr;
    QLabel* patValue_ = nullptr;
    QLabel* pmtValue_ = nullptr;
    QLabel* programValue_ = nullptr;
    QLabel* videoPidValue_ = nullptr;
    QLabel* audioPidValue_ = nullptr;

    QLabel* protocolValue_ = nullptr;
    QLabel* uriValue_ = nullptr;
    QLabel* totalBytesValue_ = nullptr;
    QLabel* chunksValue_ = nullptr;
    QLabel* lastChunkValue_ = nullptr;
    QLabel* maxChunkValue_ = nullptr;
    QLabel* modeValue_ = nullptr;
    QLabel* latencyValue_ = nullptr;
    QLabel* flagsValue_ = nullptr;

    QLabel* timingGapValue_ = nullptr;
    QLabel* timingCountsValue_ = nullptr;
    QLabel* timingPcrValue_ = nullptr;
    QLabel* timingPsiValue_ = nullptr;

    StatusLampWidget* inputLamp_ = nullptr;
    StatusLampWidget* ccLamp_ = nullptr;
    StatusLampWidget* teiLamp_ = nullptr;
    StatusLampWidget* gapLamp_ = nullptr;

    LevelBarWidget* bitrateBar_ = nullptr;
    LevelBarWidget* ccBar_ = nullptr;
    LevelBarWidget* teiBar_ = nullptr;
    LevelBarWidget* gapBar_ = nullptr;

    TrendWidget* bitrateTrend_ = nullptr;
    TrendWidget* gapTrend_ = nullptr;

    QTableWidget* pidTable_ = nullptr;
    QTableWidget* qualityTable_ = nullptr;
    QPlainTextEdit* log_ = nullptr;
    QTabWidget* tabs_ = nullptr;

    QTimer statsTimer_;
    QElapsedTimer statsElapsed_;
};
