#include "PidSpectrumWidget.h"

#include <QPainter>
#include <QPaintEvent>

#include <algorithm>

PidSpectrumWidget::PidSpectrumWidget(QWidget* parent)
    : QWidget(parent)
{
    setMinimumHeight(300);
}

void PidSpectrumWidget::setPids(
    const QVector<TsAnalyzer::PidSnapshot>& pids)
{
    pids_ = pids;

    std::sort(
        pids_.begin(),
        pids_.end(),
        [](const TsAnalyzer::PidSnapshot& a,
           const TsAnalyzer::PidSnapshot& b)
        {
            return a.bitrateMbps > b.bitrateMbps;
        }
    );

    if (pids_.size() > maxBars_)
        pids_.resize(maxBars_);

    update();
}

void PidSpectrumWidget::clear()
{
    pids_.clear();
    update();
}

void PidSpectrumWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF outer = rect().adjusted(1, 1, -1, -1);
    p.fillRect(outer, QColor(16, 20, 26));
    p.setPen(QPen(QColor(58, 70, 86), 1));
    p.drawRoundedRect(outer, 6, 6);

    p.setPen(Qt::white);
    QFont titleFont = font();
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.drawText(
        QRectF(10, 8, width() - 20, 18),
        Qt::AlignLeft,
        "PID Bitrate Spectrum"
    );

    if (pids_.isEmpty())
    {
        p.setPen(QColor(140, 150, 160));
        p.setFont(font());
        p.drawText(rect(), Qt::AlignCenter, "No PID data");
        return;
    }

    double maxBitrate = 0.001;
    for (const auto& pid : pids_)
        maxBitrate = qMax(maxBitrate, pid.bitrateMbps);

    const int top = 34;
    const int left = 150;
    const int right = 85;
    const int bottom = 12;
    const int availableHeight = qMax(1, height() - top - bottom);
    const qreal rowHeight =
        static_cast<qreal>(availableHeight) /
        static_cast<qreal>(qMax<qsizetype>(1, pids_.size()));

    QFont smallFont = font();
    smallFont.setPointSize(qMax(7, smallFont.pointSize() - 1));
    p.setFont(smallFont);

    int row = 0;
    for (const auto& pid : pids_)
    {
        const qreal y = top + row * rowHeight;
        const qreal h = qMax<qreal>(4.0, rowHeight - 4.0);

        const QString pidText =
            QString("0x%1")
                .arg(pid.pid, 4, 16, QLatin1Char('0'))
                .toUpper();

        QString typeText = pid.type;
        if (typeText.length() > 18)
            typeText = typeText.left(16) + "..";

        p.setPen(QColor(205, 215, 225));
        p.drawText(
            QRectF(8, y, left - 14, h),
            Qt::AlignVCenter | Qt::AlignLeft,
            QString("%1  %2").arg(pidText, typeText)
        );

        QRectF barArea(
            left,
            y + 1,
            qMax(10, width() - left - right),
            h - 2
        );

        p.fillRect(barArea, QColor(28, 36, 46));

        QColor barColor(49, 196, 255);

        if (pid.pid == 0x1FFF)
            barColor = QColor(120, 128, 138);
        else if (pid.type.contains("Audio", Qt::CaseInsensitive) ||
                 pid.type.contains("AAC", Qt::CaseInsensitive) ||
                 pid.type.contains("AC-3", Qt::CaseInsensitive))
            barColor = QColor(65, 205, 120);
        else if (pid.type.contains("PMT", Qt::CaseInsensitive) ||
                 pid.type.contains("PAT", Qt::CaseInsensitive) ||
                 pid.pid < 0x0020)
            barColor = QColor(244, 181, 44);

        const double ratio = pid.bitrateMbps / maxBitrate;

        QRectF fill = barArea;
        fill.setWidth(barArea.width() * qBound(0.0, ratio, 1.0));
        p.fillRect(fill, barColor);

        p.setPen(QColor(225, 232, 240));
        p.drawText(
            QRectF(width() - right + 5, y, right - 10, h),
            Qt::AlignVCenter | Qt::AlignRight,
            QString("%1").arg(pid.bitrateMbps, 0, 'f', 3)
        );

        ++row;
    }
}
