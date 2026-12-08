#include "Core/Models/Models.h"
#include "Core/Models/Validation.h"
#include "Core/World/DistanceMatrix.h"
#include "Core/World/PyroWorld.h"

#include <QtTest>

#include <limits>
#include <stdexcept>

using namespace pyro::core;

class ModelTests final : public QObject
{
    Q_OBJECT

private slots:
    void shipCapacityIsDerivedFromContainerSlots()
    {
        const Ship ship{"ship-1", "Hauler", 4};
        QCOMPARE(ship.totalCapacityScu(), std::int64_t{128});
        QVERIFY(validate(ship).isValid());
        QVERIFY(!validate(Ship{"ship-2", "", 0}).isValid());
    }

    void fleetUsesIdsForIdentityAndAllowsDuplicateNames()
    {
        const Fleet fleet{"fleet-1", "", {{"ship-1", "Twin", 2}, {"ship-2", "Twin", 3}}};
        QVERIFY(validate(fleet).isValid());

        const Fleet duplicateIds{"fleet-2", "Fleet", {{"ship-1", "One", 2}, {"ship-1", "Two", 2}}};
        QVERIFY(!validate(duplicateIds).isValid());
    }

    void contractAvailabilityIsAWorkCount()
    {
        const Contract contract{"contract-1", "station-1"};
        QVERIFY(validate(contract).isValid());

        const ContractSet contracts{{{"station-1", 3}, {"station-2", 0}}};
        QCOMPARE(contracts.totalCount(), std::int64_t{3});
        QVERIFY(validate(contracts).isValid());
        QVERIFY(!validate(ContractSet{{{"station-1", -1}}}).isValid());
    }

    void stationRequiresFiniteCoordinates()
    {
        QVERIFY(validate(Station{"station-1", "Checkmate", 10.0, -4.0}).isValid());
        QVERIFY(!validate(Station{"station-2", "Patch City", 0.0,
                                  std::numeric_limits<double>::infinity()}).isValid());
    }

    void teamAndRoutesValidateAssignments()
    {
        const Team team{"team-1", "Alpha", {"ship-1"}, std::string{"station-1"}, 2};
        QVERIFY(validate(team).isValid());
        QVERIFY(!validate(Team{"team-2", "", {"ship-1", "ship-1"}, std::nullopt, 1}).isValid());

        const Route route{std::string{"station-1"}, {{"station-2", 3}}};
        QVERIFY(validate(route).isValid());
        QVERIFY(!validate(Route{std::nullopt, {{"station-2", 0}}}).isValid());

        const RoutePlan plan{{{"ship-1", route}}, {{"station-3", 1}}, {}};
        QVERIFY(validate(plan).isValid());
    }

    void eventAndRoundModelsValidateTeamAssignmentsAndClaims()
    {
        Event event{"event-1", "Friday Haul", {{"ship-1", "Atlas", 4}, {"ship-2", "Mule", 2}},
                    {{"team-1", "Alpha", {"ship-1"}, std::string{"checkmate"}, 2},
                     {"team-2", "Bravo", {"ship-2"}, std::string{"gaslight"}, 1}}};
        QVERIFY(validate(event).isValid());

        EventRound round{"round-1", "Round 1", {{{"patch-city", 4}, {"gaslight", 3}}}, {}, {}};
        round.stationClaimOwners = {{"patch-city", {"team-1"}}, {"gaslight", {"team-2"}}};
        round.teams = {
            {"team-1", {TeamProgressState::Assigned, std::string{"checkmate"}, {{"patch-city", 4, false}}}},
            {"team-2", {TeamProgressState::Waiting, std::nullopt, {{"gaslight", 3, false}}}},
        };
        QVERIFY(validate(round, event).isValid());

        QVERIFY(toggleTaskCompletion(round, "team-1", 0));
        QVERIFY(round.teams.at("team-1").tasks[0].completed);
        QVERIFY(toggleTaskCompletion(round, "team-1", 0));
        QVERIFY(!round.teams.at("team-1").tasks[0].completed);
        QVERIFY(!toggleTaskCompletion(round, "missing-team", 0));
        QVERIFY(!toggleTaskCompletion(round, "team-1", 1));
    }

    void eventRoundEnforcesExclusiveClaimsAndStationLimits()
    {
        Event event{"event-1", "Event", {{"ship-1", "Atlas", 4}, {"ship-2", "Mule", 2}},
                    {{"team-1", "Alpha", {"ship-1"}, std::nullopt, 1},
                     {"team-2", "Bravo", {"ship-2"}, std::nullopt, 2}}};
        EventRound round{"round-1", "Round", {{{"patch-city", 2}, {"gaslight", 2}}}, {}, {}};
        round.stationClaimOwners = {{"patch-city", {"team-1", "team-2"}},
                                    {"gaslight", {"team-1"}}};
        round.teams = {{"team-1", {TeamProgressState::Assigned, std::nullopt,
                                    {{"patch-city", 1, false}, {"gaslight", 1, false}}}},
                       {"team-2", {TeamProgressState::Assigned, std::nullopt,
                                    {{"patch-city", 1, false}}}}};
        QVERIFY(!validate(round, event).isValid());

        event.sharedStationAccess = true;
        QVERIFY(!validate(round, event).isValid()); // team-1 still exceeds its one-station limit
        round.teams.at("team-1").tasks.pop_back();
        round.stationClaimOwners.erase("gaslight");
        QVERIFY(validate(round, event).isValid());
    }

    void pyroStationCatalogMatchesUserListAndDistancesRemainUnavailable()
    {
        const auto &stations = pyroStations();
        const std::vector<std::string> expectedNames{
            "Checkmate", "Patch City", "Gaslight", "Rat", "Endgame", "Orbituary",
            "Megumi", "Starlight", "Rod's", "Dudley", "Stanton Gateway",
            "Nyx Gateway", "Ruin",
        };
        QCOMPARE(stations.size(), expectedNames.size());
        for (std::size_t index = 0; index < expectedNames.size(); ++index) {
            QCOMPARE(stations[index].name, expectedNames[index]);
        }

        const auto &distances = pyroDistanceMatrix();
        const std::vector<std::vector<double>> expectedUpperTriangle{
            {10.1, 48.3, 53.2, 59.9, 27.9, 65.4, 26.2, 32.5, 77.6, 47.8, 57.7, 76.7},
            {41.2, 56.9, 50.5, 35.4, 73.5, 33.6, 26.9, 78.7, 54.5, 56.1, 85.9},
            {54.9, 56.5, 55.8, 113.8, 54.5, 58.0, 60.6, 95.6, 32.8, 105.0},
            {101.3, 30.1, 99.3, 30.9, 83.8, 29.0, 90.2, 21.1, 56.0},
            {85.6, 108.3, 83.8, 34.5, 115.2, 86.5, 87.7, 136.4},
            {70.5, 1.8, 60.5, 58.5, 60.1, 47.6, 51.9},
            {70.4, 74.0, 128.3, 21.7, 117.1, 78.3},
            {58.7, 59.0, 59.4, 47.3, 53.6},
            {104.9, 52.3, 80.6, 106.6},
            {118.5, 27.8, 78.3},
            {103.4, 82.6},
            {85.5},
            {},
        };
        for (std::size_t from = 0; from < expectedUpperTriangle.size(); ++from) {
            for (std::size_t offset = 0; offset < expectedUpperTriangle[from].size(); ++offset) {
                const auto &fromId = stations[from].id;
                const auto &toId = stations[from + offset + 1].id;
                const auto expected = expectedUpperTriangle[from][offset];
                QCOMPARE(distances.distanceBetween(fromId, toId), std::optional<double>{expected});
                QCOMPARE(distances.distanceBetween(toId, fromId), std::optional<double>{expected});
            }
        }
        QVERIFY(distances.distanceBetween("checkmate", "checkmate") == std::optional<double>{0.0});
    }

    void unavailableRouteLegsAreReportedWithoutEstimatedFallback()
    {
        DistanceMatrix distances({"a", "b", "c"});
        distances.setDistance("a", "b", 12.5);

        const auto incomplete = distances.calculateRouteDistance({"a", "b", "c"});
        QVERIFY(!incomplete.isComplete());
        QVERIFY(!incomplete.totalGm.has_value());
        QCOMPARE(incomplete.unavailableLegs.size(), std::size_t{1});
        QCOMPARE(incomplete.unavailableLegs.front().fromStationId, std::string{"b"});

        const auto complete = distances.calculateRouteDistance({"b", "a"});
        QVERIFY(complete.isComplete());
        QCOMPARE(complete.totalGm, std::optional<double>{12.5});
    }

    void distanceFormattingUsesGm()
    {
        QCOMPARE(formatDistanceGm(12.345), std::string{"12.3 Gm"});
        QCOMPARE(formatDistanceGm(12.345, 2), std::string{"12.35 Gm"});
        QVERIFY_EXCEPTION_THROWN(static_cast<void>(formatDistanceGm(-1.0)), std::invalid_argument);
    }
};

QTEST_APPLESS_MAIN(ModelTests)
#include "ModelTests.moc"
