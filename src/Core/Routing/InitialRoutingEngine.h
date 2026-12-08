#pragma once

#include "Core/Models/Models.h"
#include "Core/World/DistanceMatrix.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace pyro::core {

struct SingleShipRoutingRequest {
    EntityId startingStationId;
    ContractSet contractAvailability;
};

struct SingleShipRouteResult {
    Route route;
    std::map<EntityId, int> unassignedContractsByStation;
    std::optional<double> routeDistanceGm;
    std::vector<DistanceLeg> unavailableDistanceLegs;
    std::vector<std::string> warnings;
    std::int64_t assignedContractCount = 0;

    [[nodiscard]] bool allContractsAssigned() const noexcept
    {
        return unassignedContractsByStation.empty();
    }

    [[nodiscard]] bool isComplete() const noexcept
    {
        return allContractsAssigned() && routeDistanceGm.has_value()
            && unavailableDistanceLegs.empty() && warnings.empty();
    }
};

class InitialRoutingEngine final {
public:
    [[nodiscard]] SingleShipRouteResult calculateSingleShipRoute(
        const SingleShipRoutingRequest &request,
        const DistanceMatrix &distances) const;
};

} // namespace pyro::core
