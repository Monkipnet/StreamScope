#include "MonitorHistory.h"
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextDocument>
#include <QPdfWriter>
#include <QDataStream>
#include <algorithm>
#include <cmath>

namespace {
constexpr std::array<int,4> widths{1,10,60,300};
constexpr std::array<int,4> limits{3600,8640,10080,8640};
const QStringList columns{"Resolution_s","UTC_from","UTC_to","Measured_s","Avg_Mbps","Min_Mbps","Max_Mbps","Max_gap_ms","PCR_drift_ms_worst_abs","CC","TEI","Sync","CRC","PCR_discontinuities","Analyzer_drop_chunks","Reconnect_attempts","Unavailable_s"};
quint64 delta(quint64 now, quint64& old) { const auto d = now >= old ? now - old : now; old = now; return d; }
QString n(double d) { return QString::number(d,'f',3); }
QString iso(qint64 sec) { return QDateTime::fromSecsSinceEpoch(sec,Qt::UTC).toString(Qt::ISODate); }
bool save(const QString& name, const QByteArray& data) {
    QSaveFile file(name);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}
quint32 crc32(const QByteArray& b) {
    quint32 crc = 0xffffffffu;
    for (unsigned char c : b) {
        crc ^= c;
        for (int i=0;i<8;++i) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1)));
    }
    return ~crc;
}
// Small ZIP store writer, used only for OOXML reports; no TS data.
QByteArray zip(const QList<QPair<QByteArray,QByteArray>>& entries) {
    QByteArray out, central;
    QDataStream o(&out,QIODevice::WriteOnly), c(&central,QIODevice::WriteOnly);
    o.setByteOrder(QDataStream::LittleEndian); c.setByteOrder(QDataStream::LittleEndian);
    for (const auto& e : entries) {
        auto offset = quint32(out.size()), size = quint32(e.second.size()), crc = crc32(e.second);
        auto len = quint16(e.first.size());
        o << quint32(0x04034b50) << quint16(20) << quint16(0) << quint16(0) << quint16(0) << quint16(0x21) << crc << size << size << len << quint16(0);
        o.writeRawData(e.first.constData(),len); o.writeRawData(e.second.constData(),size);
        c << quint32(0x02014b50) << quint16(20) << quint16(20) << quint16(0) << quint16(0) << quint16(0) << quint16(0x21) << crc << size << size << len << quint16(0) << quint16(0) << quint16(0) << quint16(0) << quint32(0) << offset;
        c.writeRawData(e.first.constData(),len);
    }
    auto pos = quint32(out.size());
    o.writeRawData(central.constData(),central.size());
    auto count = quint16(entries.size());
    o << quint32(0x06054b50) << quint16(0) << quint16(0) << count << count << quint32(central.size()) << pos << quint16(0);
    return out;
}
}
void MonitorHistory::reset() { *this = MonitorHistory{}; }
void MonitorHistory::merge(Row& a,const Row& b) {
    if (a.seconds == 0) { a = b; return; }
    a.end = b.end; a.seconds += b.seconds; a.mbpsSum += b.mbpsSum;
    a.minMbps = std::min(a.minMbps,b.minMbps); a.maxMbps = std::max(a.maxMbps,b.maxMbps);
    a.gapMs = std::max(a.gapMs,b.gapMs);
    if (b.driftValid && (!a.driftValid || std::abs(b.driftMs)>std::abs(a.driftMs))) { a.driftValid=true; a.driftMs=b.driftMs; }
    a.cc+=b.cc; a.tei+=b.tei; a.sync+=b.sync; a.crc+=b.crc; a.pcr+=b.pcr;
    a.drops+=b.drops; a.reconnects+=b.reconnects; a.unavailable+=b.unavailable;
}
void MonitorHistory::add(const TsAnalyzer::Snapshot& s,double seconds,bool connected,bool hls,quint64 drops,quint64 reconnects,qint64 utcSeconds) {
    Row r; r.end=utcSeconds < 0 ? QDateTime::currentSecsSinceEpoch() : utcSeconds; r.start=r.end-qMax<qint64>(1,qRound64(seconds));
    r.seconds=seconds; r.mbpsSum=s.bitrateMbps*seconds; r.minMbps=r.maxMbps=s.bitrateMbps;
    r.gapMs=hls?0:s.intervalGapMaxMs; r.cc=delta(s.ccErrors,cc_); r.tei=delta(s.teiErrors,tei_);
    r.sync=delta(s.syncLosses,sync_); r.crc=delta(s.crcErrors,crc_); r.pcr=delta(s.pcrDiscontinuities,pcr_);
    r.drops=delta(drops,drops_); r.reconnects=delta(reconnects,reconnects_); r.unavailable=connected?0:seconds;
    if (!hls && connected) for (const auto& p:s.pids)
        if(p.pcrDriftValid && (!r.driftValid || std::abs(p.pcrDriftMs)>std::abs(r.driftMs))) { r.driftValid=true; r.driftMs=p.pcrDriftMs; }
    merge(total_,r);
    for (size_t i=0;i<history_.size();++i) {
        auto& list=history_[i];
        if (!list.empty() && list.back().end/widths[i]==r.end/widths[i]) merge(list.back(),r);
        else list.push_back(r);
        while (list.size()>static_cast<size_t>(limits[i])) list.pop_front();
    }
}
QString MonitorHistory::summary() const {
    return QString("Measured %1 h | mean %2 Mbps | CC %3 | CRC %4 | drops %5 | reconnects %6 | unavailable %7 s")
        .arg(n(total_.seconds/3600)).arg(n(total_.seconds?total_.mbpsSum/total_.seconds:0)).arg(total_.cc).arg(total_.crc).arg(total_.drops).arg(total_.reconnects).arg(n(total_.unavailable));
}
QStringList MonitorHistory::fields(const Row& r,int resolution) {
    return {QString::number(resolution),iso(r.start),iso(r.end),n(r.seconds),n(r.seconds?r.mbpsSum/r.seconds:0),n(r.minMbps),n(r.maxMbps),n(r.gapMs),
        r.driftValid?n(r.driftMs):QString(),QString::number(r.cc),QString::number(r.tei),QString::number(r.sync),QString::number(r.crc),QString::number(r.pcr),QString::number(r.drops),QString::number(r.reconnects),n(r.unavailable)};
}
bool MonitorHistory::exportTo(const QString& filename,QString* error) const {
    const auto ext=QFileInfo(filename).suffix().toLower();
    bool ok=false;
    QList<QStringList> rows; rows<<fields(total_,0);
    for(size_t i=0;i<history_.size();++i) for(const auto& r:history_[i]) rows<<fields(r,widths[i]);
    if(ext=="csv") {
        QByteArray bytes=columns.join(';').toUtf8()+"\n";
        for(const auto& r:rows) bytes+=r.join(';').toUtf8()+"\n";
        ok=save(filename,bytes);
    } else if(ext=="json") {
        QJsonArray data;
        for(const auto& r:rows) { QJsonObject obj; for(qsizetype i=0;i<columns.size();++i) obj.insert(columns[i],r[i]); data.append(obj); }
        ok=save(filename,QJsonDocument(QJsonObject{{"summary",summary()},{"ts_disk_bytes",0},{"rows",data}}).toJson());
    } else if(ext=="xlsx") {
        QByteArray sheet="<?xml version=\"1.0\" encoding=\"UTF-8\"?><worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\"><sheetData>";
        auto append=[&](const QStringList& r,bool heading) {
            sheet+="<row>";
            for(qsizetype i=0;i<r.size();++i) {
                if(!heading && i!=1 && i!=2 && !r[i].isEmpty()) sheet+="<c><v>"+r[i].toUtf8()+"</v></c>";
                else sheet+="<c t=\"inlineStr\"><is><t>"+r[i].toHtmlEscaped().toUtf8()+"</t></is></c>";
            }
            sheet+="</row>";
        };
        append(columns,true); for(const auto& r:rows) append(r,false); sheet+="</sheetData></worksheet>";
        ok=save(filename,zip({
            {"[Content_Types].xml","<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/><Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/><Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/></Types>"},
            {"_rels/.rels","<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>"},
            {"xl/workbook.xml","<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><sheets><sheet name=\"Monitor\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>"},
            {"xl/_rels/workbook.xml.rels","<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/></Relationships>"},
            {"xl/worksheets/sheet1.xml",sheet}}));
    } else if(ext=="html" || ext=="pdf") {
        QString html="<html><meta charset='utf-8'><h1>StreamScope Live Monitor</h1><p>"+summary().toHtmlEscaped()+"</p><p>TS disk writes: 0. Resolution 0 = session totals. Resolutions overlap; do not sum across them.</p>";
        if(ext=="html") {
            html+="<table border='1'><tr><th>"+columns.join("</th><th>")+"</th></tr>";
            for(const auto& r:rows) html+="<tr><td>"+r.join("</td><td>")+"</td></tr>";
            html+="</table>";
            ok=save(filename,(html+"</html>").toUtf8());
        } else {
            html+="<h2>Session totals</h2><table border='1' cellpadding='3'>";
            auto row=rows.first(); for(qsizetype i=0;i<columns.size();++i) html+="<tr><td>"+columns[i]+"</td><td>"+row[i]+"</td></tr>";
            html+="</table></html>";
            QSaveFile file(filename);
            if(file.open(QIODevice::WriteOnly)) {
                { QPdfWriter writer(&file); writer.setResolution(96); QTextDocument doc; doc.setHtml(html); doc.print(&writer); }
                ok=file.commit();
            }
        }
    }
    if(!ok && error) *error="Cannot export report: "+filename;
    return ok;
}
bool MonitorHistory::exportPeriodic(const QString& directory,QString* error) {
    if(directory.isEmpty()) return true;
    const auto now=QDateTime::currentSecsSinceEpoch(), hour=now/3600, day=now/86400;
    if(!hourly_) { hourly_=hour; daily_=day; return true; }
    QDir dir(directory); if(!dir.exists() && !QDir().mkpath(directory)) { if(error)*error="Cannot create report directory"; return false; }
    bool ok=true;
    if(hour!=hourly_) { ok=exportTo(dir.filePath(QString("StreamScope_hour_%1.json").arg(hourly_)),error); if(ok)hourly_=hour; }
    if(day!=daily_) { const bool saved=exportTo(dir.filePath(QString("StreamScope_day_%1.xlsx").arg(daily_)),error); if(saved)daily_=day; ok=ok&&saved; }
    return ok;
}
