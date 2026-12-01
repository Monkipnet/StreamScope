#include "MonitorHistory.h"
#include <QApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <iostream>
int main(int argc,char** argv)
{
    QApplication app(argc,argv);
    MonitorHistory history;
    TsAnalyzer::Snapshot s;
    s.bitrateMbps=10;
    const qint64 base=1700000000;
    for(int i=1;i<=86400*31;++i) {
        if(i%100==0) ++s.ccErrors;
        s.intervalGapMaxMs=(i%100==0)?150:0;
        history.add(s,1,true,false,0,0,base+i);
    }
    QTemporaryDir tmp;
    if(!tmp.isValid())return 1;
    for(const auto& ext:QStringList{"csv","json","xlsx","html","pdf"}) {
        const auto file=tmp.filePath("report."+ext);
        QString err;
        if(!history.exportTo(file,&err)){std::cerr<<err.toStdString();return 2;}
        QFile in(file);
        if(!in.open(QIODevice::ReadOnly)||in.size()<20)return 3;
        if(ext=="xlsx" && in.read(4)!=QByteArray("PK\x03\x04",4))return 4;
        if(ext=="pdf" && in.read(5)!="%PDF-")return 5;
        if(ext=="json") {
            const auto obj=QJsonDocument::fromJson(in.readAll()).object();
            const auto rows=obj.value("rows").toArray();
            if(rows.size()!=30961 || rows.first().toObject().value("CC").toString().toULongLong()!=s.ccErrors) return 6;
        }
    }
    return 0;
}
