#pragma once

#include <cstdint>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pyro::core {

using EntityId = std::string;

struct Station {
    EntityId id;
    std::string name;
    double mapX = 0.0;
    double mapY = 0.0;
};

struct Ship {
    EntityId id;
    std::string name;
    int containerCapacity = 1;
    EntityId prefabId;
    // Cruise average in units of 100,000 km/s; zero means unspecified.
    double travelSpeed100kKmPerSec = 0.0;

    [[nodiscard]] std::int64_t totalCapacityScu() const noexcept
    {
        return static_cast<std::int64_t>(containerCapacity) * 32;
    }
};

struct Fleet {
    Fleet() = default;
    Fleet(EntityId fleetId,
          std::string fleetName,
          std::vector<Ship> fleetShips,
          std::optional<Ship> quickAddPreview = std::nullopt)
        : id(std::move(fleetId)),
          name(std::move(fleetName)),
          ships(std::move(fleetShips)),
          quickAddShipTemplate(std::move(quickAddPreview))
    {
    }

    EntityId id;
    std::string name;
    std::vector<Ship> ships;
    std::optional<Ship> quickAddShipTemplate;
};

// A contract is one unit of work. It carries no assumed cargo information.
struct Contract {
    Contract() = default;
    Contract(EntityId contractId, EntityId pickupStationId, EntityId deliveryStationId = {})
        : id(std::move(contractId)), stationId(std::move(pickupStationId)),
          dropoffStationId(std::move(deliveryStationId)) {}

    EntityId id;
    EntityId stationId;
    EntityId dropoffStationId;
};

// Contract availability is tracked as counts per station, without inventing
// individual contract cargo or container contents.
struct ContractSet {
    std::map<EntityId, int> countsByStation;
    // Explicit contract work when the user has recorded individual contracts.
    // Empty keeps the legacy counts-only workflow available.
    std::vector<Contract> identifiedContracts;

    [[nodiscard]] std::int64_t totalCount() const noexcept;
};

struct Team {
    EntityId id;
    std::string name;
    std::vector<EntityId> shipIds;
    std::optional<EntityId> startingStationId;
    int maxStationsPerRound = 1;
    std::string leadName;
    double stopoverBiasMinutes = 0.0;
    int boxMonkeyCount = 0;
    double cargoHandlingMinutesPerStop = 5.0;
};

enum class TeamProgressState {
    Waiting,
    Assigned,
    Working,
    Completed,
    AvailableForReassignment,
};

struct Event {
    EntityId id;
    std::string name;
    std::vector<Ship> ships;
    std::vector<Team> teams;
    bool sharedStationAccess = false;
    bool automaticReassignment = false;
};

struct EventTask {
    EntityId stationId;
    int assignedContractCount = 0;
    bool completed = false;
    std::vector<EntityId> contractIds;
};

struct TeamRoundState {
    TeamProgressState progress = TeamProgressState::Waiting;
    std::optional<EntityId> currentStationId;
    std::vector<EventTask> tasks;
};

struct EventRound {
    EntityId id;
    std::string title;
    ContractSet contractAvailability;
    ContractSet dropoffAvailability;
    std::map<EntityId, TeamRoundState> teams;
    // Each station maps to the team or teams that currently claim it.
    std::map<EntityId, std::vector<EntityId>> stationClaimOwners;
};

// Completion is deliberately a one-operation toggle so the UI can offer
// immediate completion and undo without a separate workflow.
[[nodiscard]] bool toggleTaskCompletion(EventRound &round,
                                        const EntityId &teamId,
                                        std::size_t taskIndex) noexcept;

enum class RouteStopKind {
    Pickup,
    Dropoff,
};

struct RouteStop {
    EntityId stationId;
    int assignedContractCount = 0;
    RouteStopKind kind = RouteStopKind::Pickup;
    std::vector<EntityId> contractIds;
};

struct Route {
    std::optional<EntityId> startingStationId;
    std::vector<RouteStop> stops;
};

struct ShipRoute {
    EntityId shipId;
    Route route;
};

struct RoutePlan {
    std::vector<ShipRoute> shipRoutes;
    std::map<EntityId, int> unassignedContractsByStation;
    std::vector<std::string> warnings;
    bool distanceComplete = true;
    std::size_t jumpgateCount = 0;
    bool jumpgateCountComplete = true;
};

} // namespace pyro::core
