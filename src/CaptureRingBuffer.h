#pragma once

#include <QObject>
#include <QVariantMap>

#include <deque>

class CaptureRingBuffer final : public QObject
{
    Q_OBJECT

public:
    explicit CaptureRingBuffer(QObject* parent = nullptr);

    void setPreSeconds(int seconds);
    void setPostSeconds(int seconds);

    void reset();

    void push(const QByteArray& data, qint64 arrivalNs);

    bool trigger(
        const QString& reason,
        qint64 arrivalNs,
        const QVariantMap& metadata = {}
    );

    void flush();

    // Called on normal application exit. Deletes only StreamScope-generated
    // capture files in the application's own captures/ directory.
    static void cleanCaptureDirectoryOnExit();

    bool capturePending() const
    {
        return capturePending_;
    }

signals:
    void captureStarted(const QString& reason);
    void captureSaved(const QString& tsPath);
    void captureError(const QString& message);

private:
    struct Chunk
    {
        qint64 arrivalNs = 0;
        QByteArray data;
    };

    void trim(qint64 nowNs);
    void finalize();

    static QString safeName(const QString& input);

    std::deque<Chunk> ring_;
    std::deque<Chunk> capture_;

    int preSeconds_ = 30;
    int postSeconds_ = 5;

    bool capturePending_ = false;
    qint64 finishNs_ = 0;

    QString reason_;
    QVariantMap metadata_;
};
