#pragma once

#include "Core/Models/Models.h"

#include <map>
#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace pyro::core {

enum class DistanceLegKind {
    WithinSystem,
    PlanetaryEndpoint,
    Jumpgate,
    UnknownInterSystemConnection,
};

struct DistanceLeg {
    EntityId fromStationId;
    EntityId toStationId;
    DistanceLegKind kind = DistanceLegKind::WithinSystem;
    std::optional<double> distanceGm;
};

struct RouteDistanceResult {
    std::optional<double> totalGm;
    std::vector<DistanceLeg> unavailableLegs;
    std::vector<DistanceLeg> legs;
    std::size_t jumpgateCount = 0;
    bool jumpgateCountComplete = true;

    [[nodiscard]] bool isComplete() const noexcept { return unavailableLegs.empty(); }
};

class DistanceMatrix final {
public:
    explicit DistanceMatrix(std::vector<EntityId> stationIds);

    void setDistance(const EntityId &fromStationId, const EntityId &toStationId, double distanceGm);
    void markUnavailable(const EntityId &fromStationId, const EntityId &toStationId);
    void setLocationSystem(const EntityId &locationId, const EntityId &systemId);
    void setLocationIsPlanetaryEndpoint(const EntityId &locationId, bool isPlanetaryEndpoint = true);
    void setJumpgateConnection(const EntityId &connectionId,
                               const EntityId &fromSystemId,
                               const EntityId &toSystemId,
                               const EntityId &fromEndpointLocationId,
                               const EntityId &toEndpointLocationId,
                               std::optional<double> distanceGm = std::nullopt,
                               bool bidirectional = true,
                               std::string sourceReference = {});
    void removeJumpgateConnection(const EntityId &connectionId);

    [[nodiscard]] bool containsStationId(const EntityId &stationId) const;
    [[nodiscard]] std::optional<double> distanceBetween(
        const EntityId &fromStationId, const EntityId &toStationId) const;
    [[nodiscard]] RouteDistanceResult calculateRouteDistance(
        const std::vector<EntityId> &stationSequence) const;

private:
    using StationPair = std::pair<EntityId, EntityId>;

    struct JumpgateEdge {
        EntityId id;
        EntityId fromSystemId;
        EntityId toSystemId;
        EntityId fromEndpointLocationId;
        EntityId toEndpointLocationId;
        std::optional<double> distanceGm;
        bool bidirectional = true;
        std::string sourceReference;
    };

    [[nodiscard]] StationPair normalizedPair(
        const EntityId &fromStationId, const EntityId &toStationId) const;
    [[nodiscard]] std::optional<std::vector<std::pair<JumpgateEdge, bool>>>
        shortestJumpgatePath(const EntityId &fromSystemId, const EntityId &toSystemId) const;
    [[nodiscard]] RouteDistanceResult calculateDirectRouteDistance(
        const EntityId &fromStationId, const EntityId &toStationId) const;
    void requireKnownStation(const EntityId &stationId) const;

    std::vector<EntityId> stationIds_;
    std::map<StationPair, double> distancesGm_;
    std::map<EntityId, EntityId> systemByLocationId_;
    std::set<EntityId> planetaryEndpointIds_;
    std::map<EntityId, JumpgateEdge> jumpgateEdges_;
};

[[nodiscard]] std::string formatDistanceGm(double distanceGm, int decimalPlaces = 1);
void updateJumpgateSummary(RoutePlan &plan, const DistanceMatrix &distances);

} // namespace pyro::core
