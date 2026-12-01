#include "MainWindow.h"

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
    QApplication app(argc, argv);
    QApplication::setApplicationName("StreamScope");
    QApplication::setApplicationVersion("0.7.0");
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
    int result;
    {
        MainWindow window;
        window.show();
        result = app.exec();
    }
    gst_deinit();
    return result;
}
