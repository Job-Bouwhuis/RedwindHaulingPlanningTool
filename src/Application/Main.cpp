#include "Application/MainWindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QApplication::setApplicationName("Pyro Logistics Planner");
    QApplication::setOrganizationName("Redwind Hauling");

    MainWindow window;
    window.show();

    return application.exec();
}
