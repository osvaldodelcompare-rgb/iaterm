#include "mainwindow.h"
#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("Asistente de Terminal");
    app.setOrganizationName("asistente-terminal");

    MainWindow w;
    w.show();

    return app.exec();
}
