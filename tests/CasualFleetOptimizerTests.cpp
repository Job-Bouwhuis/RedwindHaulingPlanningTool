#include "Core/Routing/CasualFleetOptimizer.h"

#include <QtTest>

using namespace pyro::core;

class CasualFleetOptimizerTests final : public QObject
{
    Q_OBJECT

private slots:
    void distributesWorkAcrossFleetAndReportsStatistics()
    {
        DistanceMatrix distances({"a", "b", "c"});
        distances.setDistance("a", "b", 10.0);
        distances.setDistance("a", "c", 2.0);
        distances.setDistance("b", "c", 3.0);

        const CasualRoutingRequest request{
            Fleet{"fleet", "Fleet", {{"ship-1", "Alpha", 4}, {"ship-2", "Beta", 4}}},
            ContractSet{{{"a", 2}, {"b", 1}, {"c", 1}}},
            true,
            {},
        };
        const CasualFleetOptimizer optimizer;
        const auto result = optimizer.optimize(request, distances);

        QVERIFY(result.isComplete());
        QCOMPARE(result.routePlan.shipRoutes.size(), std::size_t{2});
        QCOMPARE(result.statistics.totalAvailableContracts, std::int64_t{4});
        QCOMPARE(result.statistics.assignedContracts, std::int64_t{4});
        QCOMPARE(result.statistics.unassignedContracts, std::int64_t{0});
        QCOMPARE(result.statistics.activeShipCount, std::size_t{2});
        QCOMPARE(result.statistics.unusedShipCount, std::size_t{0});
        QCOMPARE(result.statistics.combinedDistanceGm, std::optional<double>{2.0});
        QCOMPARE(result.routePlan.shipRoutes[0].route.startingStationId,
                 std::optional<EntityId>{"a"});
        QCOMPARE(result.routePlan.shipRoutes[1].route.startingStationId,
                 std::optional<EntityId>{"b"});
    }

    void manualStartsAreRespectedAndUnusedShipsAreIdentified()
    {
        DistanceMatrix distances({"a", "b"});
        distances.setDistance("a", "b", 6.0);
        const CasualRoutingRequest request{
            Fleet{"fleet", "Fleet", {{"ship-1", "Alpha", 3}, {"ship-2", "Beta", 3},
                                        {"ship-3", "Gamma", 3}}},
            ContractSet{{{"a", 1}, {"b", 1}}},
            false,
            {{"ship-1", "b"}, {"ship-2", "a"}},
        };
        const CasualFleetOptimizer optimizer;
        const auto result = optimizer.optimize(request, distances);

        QVERIFY(result.isComplete());
        QCOMPARE(result.routePlan.shipRoutes.size(), std::size_t{2});
        QCOMPARE(result.routePlan.shipRoutes[0].route.startingStationId,
                 std::optional<EntityId>{"b"});
        QCOMPARE(result.routePlan.shipRoutes[1].route.startingStationId,
                 std::optional<EntityId>{"a"});
        QCOMPARE(result.unusedShipIds, std::vector<EntityId>{"ship-3"});
    }

    void missingDistancesLeaveAdditionalWorkUnassigned()
    {
        DistanceMatrix distances({"a", "b"});
        const CasualRoutingRequest request{
            Fleet{"fleet", "Fleet", {{"ship-1", "Alpha", 2}}},
            ContractSet{{{"a", 2}, {"b", 3}}},
            true,
            {},
        };
        const CasualFleetOptimizer optimizer;
        const auto result = optimizer.optimize(request, distances);

        QVERIFY(!result.isComplete());
        QCOMPARE(result.routePlan.unassignedContractsByStation.size(), std::size_t{1});
        QCOMPARE(result.routePlan.unassignedContractsByStation.at("a"), 2);
        QCOMPARE(result.statistics.totalAvailableContracts, std::int64_t{5});
        QCOMPARE(result.statistics.assignedContracts, std::int64_t{3});
        QCOMPARE(result.statistics.unassignedContracts, std::int64_t{2});
        QVERIFY(!result.statistics.combinedDistanceGm.has_value());
        QVERIFY(!result.routePlan.warnings.empty());
    }

    void missingManualStartDoesNotInventOne()
    {
        DistanceMatrix distances({"a", "b"});
        distances.setDistance("a", "b", 1.0);
        const CasualRoutingRequest request{
            Fleet{"fleet", "Fleet", {{"ship-1", "Alpha", 2}}},
            ContractSet{{{"a", 1}}},
            false,
            {},
        };
        const CasualFleetOptimizer optimizer;
        const auto result = optimizer.optimize(request, distances);

        QVERIFY(!result.isComplete());
        QVERIFY(result.routePlan.shipRoutes.empty());
        QCOMPARE(result.routePlan.unassignedContractsByStation.at("a"), 1);
        QVERIFY(!result.routePlan.warnings.empty());
    }
};

QTEST_APPLESS_MAIN(CasualFleetOptimizerTests)
#include "CasualFleetOptimizerTests.moc"
