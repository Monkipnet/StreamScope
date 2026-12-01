#include "MainWindow.h"
#include "MonitorHistory.h"
#include <QElapsedTimer>
#include <QTimer>
#include <memory>
#include <cstring>

#include <gst/gst.h>

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSslSocket>
#include <QDebug>

int main(int argc, char* argv[])
{
    // Initialize Qt first: it provides a reliable applicationDirPath() on Windows.
    bool headless=false;
    for(int i=1;i<argc;++i) if(std::strcmp(argv[i],"--headless")==0) headless=true;
    std::unique_ptr<QCoreApplication> application;
    if(headless) application=std::make_unique<QCoreApplication>(argc,argv);
    else application=std::make_unique<QApplication>(argc,argv);
    auto& app=*application;
    QApplication::setApplicationName("StreamScope");
    QApplication::setApplicationVersion("0.8.0");
    QApplication::setOrganizationName("StreamScope");

#ifdef Q_OS_WIN
    // A bundled GStreamer installation must not depend on the developer's
    // machine-wide plugin search paths. Use bundled plugins only when present.
    const QDir applicationDir(QCoreApplication::applicationDirPath());
    const QString localPluginDir = applicationDir.filePath("lib/gstreamer-1.0");
    if (QDir(localPluginDir).exists())
    {
        const QByteArray plugins = QDir::toNativeSeparators(localPluginDir).toUtf8();
        const QByteArray appPath = QDir::toNativeSeparators(applicationDir.absolutePath()).toUtf8();
        qputenv("PATH", appPath + ";" + qgetenv("PATH"));
        const QString gioModules = applicationDir.filePath("lib/gio/modules");
        if (QDir(gioModules).exists())
            qputenv("GIO_EXTRA_MODULES", QDir::toNativeSeparators(gioModules).toUtf8());
        const QString certificates = applicationDir.filePath("ssl/certs/ca-bundle.crt");
        if (QFileInfo::exists(certificates))
            qputenv("G_TLS_CA_FILE", QDir::toNativeSeparators(certificates).toUtf8());
        g_setenv("GST_PLUGIN_PATH_1_0", plugins.constData(), TRUE);
        g_setenv("GST_PLUGIN_SYSTEM_PATH_1_0", "", TRUE);

        const QString scannerPath = applicationDir.filePath(
            "libexec/gstreamer-1.0/gst-plugin-scanner.exe");
        if (QFileInfo::exists(scannerPath))
        {
            const QByteArray scanner = QDir::toNativeSeparators(scannerPath).toUtf8();
            g_setenv("GST_PLUGIN_SCANNER", scanner.constData(), TRUE);
            g_setenv("GST_PLUGIN_SCANNER_1_0", scanner.constData(), TRUE);
        }
    }
#endif

    gst_init(&argc, &argv);
    if (app.arguments().contains("--runtime-check"))
    {
        bool ok = QSslSocket::supportsSsl();
        for (const char* name : {"udpsrc", "souphttpsrc", "srtclientsrc", "appsink", "queue"})
        {
            GstElement* element = gst_element_factory_make(name, nullptr);
            if (!element)
            {
                qCritical() << "Missing runtime element:" << name;
                ok = false;
            }
            else
                gst_object_unref(element);
        }
        gst_deinit();
        return ok ? 0 : 1;
    }
    if(headless)
    {
        const auto args=app.arguments();
        auto option=[&](const QString& key) { int i=args.indexOf(key); return i>=0&&i+1<args.size()?args[i+1]:QString(); };
        const auto url=option("--url"), report=option("--report"), dir=option("--report-dir");
        if(url.isEmpty() || report.endsWith(".pdf",Qt::CaseInsensitive)) { qCritical()<<"Use --headless --url URL [--seconds N] [--report file.csv|json|xlsx|html] [--report-dir DIR]"; gst_deinit(); return 2; }
        int rc=0;
        {
            AnalysisWorker worker;
            InputEngine input;
            MonitorHistory history;
            QElapsedTimer elapsed, session;
            elapsed.start(); session.start();
            QObject::connect(&input,&InputEngine::dataReceived,&app,[&](const QByteArray& bytes,qint64 ns){worker.submit(bytes,ns);},Qt::DirectConnection);
            QObject::connect(&input,&InputEngine::sourceDiscontinuity,&app,[&]{worker.markDiscontinuity();});
            QObject::connect(&input,&InputEngine::errorMessage,&app,[](const QString& msg){qWarning().noquote()<<msg;});
            QTimer tick;
            const qint64 duration=option("--seconds").toLongLong();
            auto sample=[&] {
                const double seconds=qMax<qint64>(1,elapsed.restart())/1000.0;
                const auto s=worker.snapshotAndResetRates(seconds); const auto info=input.runtimeInfo();
                history.add(s,seconds,info.connected,info.isHls,worker.queueStats().droppedChunks,info.reconnects);
                QString error; if(!history.exportPeriodic(dir,&error)) {qWarning().noquote()<<error; rc=1;}
            };
            QObject::connect(&tick,&QTimer::timeout,&app,[&]{sample(); if(duration>0 && session.elapsed()/1000>=duration) app.quit();});
            QObject::connect(&app,&QCoreApplication::aboutToQuit,&app,[&]{
                tick.stop(); input.stop(); worker.finish(); sample();
                QString error; if(!report.isEmpty() && !history.exportTo(report,&error)) {qWarning().noquote()<<error;rc=1;}
            });
            if(!input.start(url)) rc=2; else {tick.start(1000);app.exec();}
        }
        gst_deinit(); return rc;
    }
    int result;
    {
        MainWindow window;
        window.show();
        result = app.exec();
    }
    gst_deinit();
    return result;
}
