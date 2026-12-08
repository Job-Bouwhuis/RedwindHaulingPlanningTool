#include "Core/Routing/InitialRoutingEngine.h"
#include "Core/World/PyroWorld.h"

#include <QtTest>

using namespace pyro::core;

class RoutingTests final : public QObject
{
    Q_OBJECT

private slots:
    void nearestNeighborRouteIsImprovedByTwoOpt()
    {
        DistanceMatrix distances({"start", "bravo", "charlie", "delta"});
        distances.setDistance("start", "bravo", 1.0);
        distances.setDistance("start", "charlie", 2.0);
        distances.setDistance("start", "delta", 8.0);
        distances.setDistance("bravo", "charlie", 4.0);
        distances.setDistance("bravo", "delta", 5.0);
        distances.setDistance("charlie", "delta", 10.0);

        const SingleShipRoutingRequest request{
            "start", ContractSet{{{"bravo", 1}, {"charlie", 1}, {"delta", 1}}},
        };
        const InitialRoutingEngine engine;
        const auto result = engine.calculateSingleShipRoute(request, distances);

        QVERIFY(result.isComplete());
        QCOMPARE(result.route.stops.size(), std::size_t{3});
        QCOMPARE(result.route.stops[0].stationId, std::string{"charlie"});
        QCOMPARE(result.route.stops[1].stationId, std::string{"bravo"});
        QCOMPARE(result.route.stops[2].stationId, std::string{"delta"});
        QCOMPARE(result.assignedContractCount, std::int64_t{3});
        QCOMPARE(result.routeDistanceGm, std::optional<double>{11.0});
    }

    void equalDistanceChoicesUseStationIdTieBreak()
    {
        DistanceMatrix distances({"start", "alpha", "bravo"});
        distances.setDistance("start", "alpha", 1.0);
        distances.setDistance("start", "bravo", 1.0);
        distances.setDistance("alpha", "bravo", 2.0);

        const SingleShipRoutingRequest request{
            "start", ContractSet{{{"bravo", 1}, {"alpha", 1}}},
        };
        const InitialRoutingEngine engine;
        const auto result = engine.calculateSingleShipRoute(request, distances);

        QVERIFY(result.isComplete());
        QCOMPARE(result.route.stops.front().stationId, std::string{"alpha"});
    }

    void productionGridDistancesSupportCompleteRouting()
    {
        const SingleShipRoutingRequest request{
            "checkmate", ContractSet{{{"checkmate", 1}, {"patch-city", 2}}},
        };
        const InitialRoutingEngine engine;
        const auto result = engine.calculateSingleShipRoute(request, pyroDistanceMatrix());

        QVERIFY(result.isComplete());
        QVERIFY(result.warnings.empty());
        QVERIFY(result.allContractsAssigned());
        QVERIFY(result.unassignedContractsByStation.empty());
        QCOMPARE(result.assignedContractCount, std::int64_t{3});
        QCOMPARE(result.route.stops.size(), std::size_t{2});
        QCOMPARE(result.routeDistanceGm, std::optional<double>{10.1});
    }

    void rejectsNegativeContractCounts()
    {
        DistanceMatrix distances({"start"});
        const SingleShipRoutingRequest request{
            "start", ContractSet{{{"start", -1}}},
        };
        const InitialRoutingEngine engine;
        const auto result = engine.calculateSingleShipRoute(request, distances);

        QVERIFY(!result.isComplete());
        QVERIFY(!result.warnings.empty());
        QVERIFY(result.route.stops.empty());
    }
};

QTEST_APPLESS_MAIN(RoutingTests)
#include "RoutingTests.moc"
