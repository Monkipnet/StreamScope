#include "MainWindow.h"

#include <gst/gst.h>

#include <QApplication>
#include <QMessageBox>

int main(int argc, char* argv[])
{
    gst_init(&argc, &argv);

    QApplication app(argc, argv);

    QApplication::setApplicationName("StreamScope");
    QApplication::setApplicationVersion("0.1.0");
    QApplication::setOrganizationName("StreamScope");

    MainWindow window;
    window.show();

    const int result = app.exec();

    gst_deinit();

    return result;
}
