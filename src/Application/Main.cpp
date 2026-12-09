#include "Application/MainWindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QApplication::setApplicationName("Redwind Contract Planner");
    QApplication::setOrganizationName("Redwind Hauling");

    MainWindow window;
    window.show();

    return application.exec();
}
