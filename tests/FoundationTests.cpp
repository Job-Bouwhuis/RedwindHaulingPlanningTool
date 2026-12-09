#include "Application/MainWindow.h"

#include <QtTest>

class FoundationTests final : public QObject
{
    Q_OBJECT

private slots:
    void mainWindowHasApplicationTitle()
    {
        const MainWindow window;
        QCOMPARE(window.windowTitle(), QStringLiteral("Redwind Contract Planner"));
        QVERIFY(window.centralWidget() != nullptr);
    }
};

QTEST_MAIN(FoundationTests)
#include "FoundationTests.moc"
