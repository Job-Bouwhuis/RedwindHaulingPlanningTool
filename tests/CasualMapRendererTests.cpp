#include "UI/Export/CasualMapRenderer.h"

#include <QTemporaryDir>
#include <QtTest>

using namespace pyro::core;
using pyro::ui::CasualMapRenderer;

class CasualMapRendererTests final : public QObject
{
    Q_OBJECT

private slots:
    void rendersAndSavesAStandalonePngFromPlanData()
    {
        const Fleet fleet{"fleet", "Main Fleet", {{"ship-1", "Hauler A", 4}}};
        CasualFleetPlanResult plan;
        plan.routePlan.shipRoutes.push_back({
            "ship-1",
            Route{std::string{"checkmate"}, {{"patch-city", 2}, {"gaslight", 1}}},
        });
        plan.routePlan.unassignedContractsByStation.emplace("ruin", 3);
        plan.routePlan.warnings.emplace_back("One station remains unassigned.");
        plan.statistics.totalAvailableContracts = 6;
        plan.statistics.assignedContracts = 3;
        plan.statistics.unassignedContracts = 3;

        const CasualMapRenderer renderer;
        const QImage image = renderer.render(fleet, plan, QSize{1600, 1000});
        QVERIFY(!image.isNull());
        QCOMPARE(image.format(), QImage::Format_ARGB32_Premultiplied);
        QVERIFY(image.width() >= 1600);
        QVERIFY(image.height() >= 1000);
        QVERIFY(image.pixelColor(10, 10) != image.pixelColor(image.width() / 2, image.height() / 2));

        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("casual-route-plan.png"));
        QVERIFY(image.save(path, "PNG"));
        const QImage loaded(path);
        QVERIFY(!loaded.isNull());
        QCOMPARE(loaded.size(), image.size());
    }

    void canvasExpandsForLongerLegends()
    {
        const Fleet fleet{"fleet", "Fleet", {}};
        CasualFleetPlanResult plan;
        for (int index = 0; index < 8; ++index) {
            plan.routePlan.shipRoutes.push_back({
                "ship-" + std::to_string(index),
                Route{std::string{"checkmate"}, {}},
            });
        }

        const CasualMapRenderer renderer;
        const QImage image = renderer.render(fleet, plan, QSize{1600, 1000});
        QVERIFY(!image.isNull());
        QVERIFY(image.height() > 1000);
    }
};

QTEST_MAIN(CasualMapRendererTests)
#include "CasualMapRendererTests.moc"
