#include "mainwindow.h"
#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    SerialMonitor monitor;
    monitor.show();
    return app.exec();
}
