#include "CaptureRingBuffer.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>

CaptureRingBuffer::CaptureRingBuffer(QObject* parent)
    : QObject(parent)
{
}

void CaptureRingBuffer::setPreSeconds(int seconds)
{
    preSeconds_ = qBound(1, seconds, 300);
}

void CaptureRingBuffer::setPostSeconds(int seconds)
{
    postSeconds_ = qBound(0, seconds, 60);
}

void CaptureRingBuffer::reset()
{
    ring_.clear();
    capture_.clear();

    capturePending_ = false;
    finishNs_ = 0;

    reason_.clear();
    metadata_.clear();
}

void CaptureRingBuffer::trim(qint64 nowNs)
{
    const qint64 keepNs =
        static_cast<qint64>(preSeconds_) *
        1'000'000'000LL;

    const qint64 minimumNs = nowNs - keepNs;

    while (!ring_.empty() &&
           ring_.front().arrivalNs < minimumNs)
    {
        ring_.pop_front();
    }
}

void CaptureRingBuffer::push(
    const QByteArray& data,
    qint64 arrivalNs)
{
    if (data.isEmpty())
        return;

    Chunk chunk;
    chunk.arrivalNs = arrivalNs;
    chunk.data = data;

    ring_.push_back(chunk);
    trim(arrivalNs);

    if (!capturePending_)
        return;

    capture_.push_back(std::move(chunk));

    if (arrivalNs >= finishNs_)
        finalize();
}

bool CaptureRingBuffer::trigger(
    const QString& reason,
    qint64 arrivalNs,
    const QVariantMap& metadata)
{
    if (capturePending_ || ring_.empty())
        return false;

    capturePending_ = true;

    finishNs_ =
        arrivalNs +
        static_cast<qint64>(postSeconds_) *
        1'000'000'000LL;

    reason_ = reason;
    metadata_ = metadata;

    capture_ = ring_;

    emit captureStarted(reason_);

    if (postSeconds_ == 0)
        finalize();

    return true;
}

void CaptureRingBuffer::flush()
{
    if (capturePending_)
        finalize();
}

void CaptureRingBuffer::cleanCaptureDirectoryOnExit()
{
    // Captures are written beside StreamScope.exe; never take a directory
    // from a stream URL, a user-selected path, or the current working dir.
    const QString path =
        QDir(QCoreApplication::applicationDirPath()).filePath("captures");
    const QFileInfo directoryInfo(path);

    if (!directoryInfo.exists())
        return;

    // Do not follow symlinks/junctions or delete anything outside the
    // application's own (non-recursively scanned) captures directory.
    if (!directoryInfo.isDir() ||
        directoryInfo.isSymLink() ||
        directoryInfo.isJunction())
    {
        qWarning().noquote()
            << "Capture cleanup skipped unsafe directory:" << path;
        return;
    }

    const QDir directory(path);

    // A capture name is created in finalize() using a timestamp and a
    // sanitized event reason. Leave unrelated files in captures/ intact.
    const QRegularExpression generatedName(
        R"(^StreamScope_\d{8}_\d{6}_\d{3}_[A-Za-z0-9_-]{1,48}\.(ts|json)$)");

    const QFileInfoList files = directory.entryInfoList(
        QStringList{ "StreamScope_*.ts", "StreamScope_*.json" },
        QDir::Files | QDir::NoSymLinks | QDir::NoDotAndDotDot);

    for (const QFileInfo& file : files)
    {
        if (!generatedName.match(file.fileName()).hasMatch())
            continue;

        if (!QFile::remove(file.absoluteFilePath()))
        {
            qWarning().noquote()
                << "Could not remove capture on exit:"
                << file.absoluteFilePath();
        }
    }

    // Remove the folder only if nothing else remains in it.
    QDir().rmdir(path);
}

QString CaptureRingBuffer::safeName(const QString& input)
{
    QString out = input;

    out.replace(
        QRegularExpression("[^A-Za-z0-9_-]+"),
        "_"
    );

    if (out.length() > 48)
        out = out.left(48);

    if (out.isEmpty())
        out = "event";

    return out;
}

void CaptureRingBuffer::finalize()
{
    if (!capturePending_ || capture_.empty())
    {
        capturePending_ = false;
        capture_.clear();
        return;
    }

    const QString captureDir =
        QDir(QCoreApplication::applicationDirPath())
            .filePath("captures");

    QDir dir;

    if (!dir.mkpath(captureDir))
    {
        emit captureError(
            QString("Cannot create capture directory: %1")
                .arg(captureDir)
        );

        capturePending_ = false;
        capture_.clear();
        return;
    }

    const QString stamp =
        QDateTime::currentDateTime()
            .toString("yyyyMMdd_HHmmss_zzz");

    const QString base =
        QString("StreamScope_%1_%2")
            .arg(stamp, safeName(reason_));

    const QString tsPath =
        QDir(captureDir).filePath(base + ".ts");

    QFile tsFile(tsPath);

    if (!tsFile.open(QIODevice::WriteOnly))
    {
        emit captureError(
            QString("Cannot create capture: %1")
                .arg(tsPath)
        );

        capturePending_ = false;
        capture_.clear();
        return;
    }

    quint64 totalBytes = 0;

    for (const Chunk& chunk : capture_)
    {
        const qint64 written = tsFile.write(chunk.data);

        if (written > 0)
            totalBytes += static_cast<quint64>(written);
    }

    tsFile.close();

    QJsonObject json;
    json["reason"] = reason_;
    json["timestamp"] =
        QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    json["pre_seconds"] = preSeconds_;
    json["post_seconds"] = postSeconds_;
    json["bytes"] = static_cast<double>(totalBytes);
    json["ts_file"] = tsPath;

    for (auto it = metadata_.cbegin();
         it != metadata_.cend();
         ++it)
    {
        json[it.key()] = QJsonValue::fromVariant(it.value());
    }

    const QString jsonPath =
        QDir(captureDir).filePath(base + ".json");

    QFile jsonFile(jsonPath);

    if (jsonFile.open(QIODevice::WriteOnly))
    {
        jsonFile.write(
            QJsonDocument(json).toJson(QJsonDocument::Indented)
        );
        jsonFile.close();
    }

    capturePending_ = false;
    capture_.clear();

    emit captureSaved(tsPath);
}
