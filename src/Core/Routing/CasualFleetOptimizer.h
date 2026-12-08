#pragma once

#include "Core/Models/Models.h"
#include "Core/World/DistanceMatrix.h"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pyro::core {

struct CasualRoutingRequest {
    CasualRoutingRequest() = default;
    CasualRoutingRequest(Fleet fleetValue,
                         ContractSet pickupAvailability,
                         bool chooseStartsAutomatically,
                         std::map<EntityId, EntityId> manualStarts,
                         ContractSet dropoffCounts = {},
                         bool requirePickupDropoffPairing = false,
                         int maxBoxSize = 32,
                         int estimatedBoxes = 3)
        : fleet(std::move(fleetValue)),
          contractAvailability(std::move(pickupAvailability)),
          chooseStartingStationsAutomatically(chooseStartsAutomatically),
          manualStartingStationsByShip(std::move(manualStarts)),
          dropoffAvailability(std::move(dropoffCounts)),
          requirePickupDropoffPairs(requirePickupDropoffPairing),
          maxBoxSizeScu(maxBoxSize),
          estimatedBoxesPerContract(estimatedBoxes)
    {
    }

    Fleet fleet;
    ContractSet contractAvailability;
    bool chooseStartingStationsAutomatically = true;
    std::map<EntityId, EntityId> manualStartingStationsByShip;
    ContractSet dropoffAvailability;
    bool requirePickupDropoffPairs = false;
    int maxBoxSizeScu = 32;
    int estimatedBoxesPerContract = 3;
};

struct CasualFleetStatistics {
    std::int64_t totalAvailableContracts = 0;
    std::int64_t assignedContracts = 0;
    std::int64_t unassignedContracts = 0;
    std::size_t activeShipCount = 0;
    std::size_t unusedShipCount = 0;
    std::optional<double> combinedDistanceGm;
};

struct CasualFleetPlanResult {
    RoutePlan routePlan;
    std::vector<EntityId> unusedShipIds;
    std::map<EntityId, double> individualDistancesGm;
    CasualFleetStatistics statistics;

    [[nodiscard]] bool isComplete() const noexcept
    {
        return routePlan.unassignedContractsByStation.empty()
            && routePlan.warnings.empty() && statistics.combinedDistanceGm.has_value();
    }
};

class CasualFleetOptimizer final {
public:
    [[nodiscard]] CasualFleetPlanResult optimize(
        const CasualRoutingRequest &request,
        const DistanceMatrix &distances) const;
};

} // namespace pyro::core
