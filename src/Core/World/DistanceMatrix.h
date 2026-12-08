#pragma once

#include "Core/Models/Models.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace pyro::core {

struct DistanceLeg {
    EntityId fromStationId;
    EntityId toStationId;
};

struct RouteDistanceResult {
    std::optional<double> totalGm;
    std::vector<DistanceLeg> unavailableLegs;

    [[nodiscard]] bool isComplete() const noexcept { return unavailableLegs.empty(); }
};

class DistanceMatrix final {
public:
    explicit DistanceMatrix(std::vector<EntityId> stationIds);

    void setDistance(const EntityId &fromStationId, const EntityId &toStationId, double distanceGm);
    void markUnavailable(const EntityId &fromStationId, const EntityId &toStationId);

    [[nodiscard]] bool containsStationId(const EntityId &stationId) const;
    [[nodiscard]] std::optional<double> distanceBetween(
        const EntityId &fromStationId, const EntityId &toStationId) const;
    [[nodiscard]] RouteDistanceResult calculateRouteDistance(
        const std::vector<EntityId> &stationSequence) const;

private:
    using StationPair = std::pair<EntityId, EntityId>;

    [[nodiscard]] StationPair normalizedPair(
        const EntityId &fromStationId, const EntityId &toStationId) const;
    void requireKnownStation(const EntityId &stationId) const;

    std::vector<EntityId> stationIds_;
    std::map<StationPair, double> distancesGm_;
};

[[nodiscard]] std::string formatDistanceGm(double distanceGm, int decimalPlaces = 1);

} // namespace pyro::core
