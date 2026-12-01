#include "MainWindow.h"

#include <gst/gst.h>

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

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
    MainWindow window;
    window.show();
    const int result = app.exec();
    gst_deinit();
    return result;
}
