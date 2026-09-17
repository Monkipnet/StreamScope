#pragma once

#include <QObject>
#include <QTimer>
#include <QString>
#include <QByteArray>

#include <gst/gst.h>
#include <gst/app/gstappsink.h>

class InputEngine final : public QObject
{
    Q_OBJECT

public:
    explicit InputEngine(QObject* parent = nullptr);
    ~InputEngine() override;

    bool start(const QString& uri);
    void stop();

    bool isRunning() const noexcept { return running_; }
    QString currentUri() const { return currentUri_; }

signals:
    void dataReceived(const QByteArray& data, qint64 arrivalNs);
    void statusMessage(const QString& text);
    void errorMessage(const QString& text);
    void runningChanged(bool running);

private slots:
    void pollBus();

private:
    static GstFlowReturn onNewSample(GstAppSink* sink, gpointer userData);

    QString buildPipeline(const QString& uri, QString* protocol) const;
    static QString gstQuote(const QString& value);
    void cleanup();

    GstElement* pipeline_ = nullptr;
    GstElement* appSinkElement_ = nullptr;
    GstBus* bus_ = nullptr;

    QTimer busTimer_;
    bool running_ = false;
    QString currentUri_;
};
