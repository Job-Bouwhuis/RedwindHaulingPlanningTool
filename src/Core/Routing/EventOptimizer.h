#pragma once

#include "Core/Models/Models.h"
#include "Core/World/DistanceMatrix.h"

#include <map>
#include <string>
#include <vector>

namespace pyro::core {

struct EventOptimizationResult {
    EventRound round;
    RoutePlan routePlan;
    std::map<EntityId, double> teamDistancesGm;
    std::map<EntityId, double> teamEstimatedReturnMinutes;
    std::map<EntityId, int> unclaimedContractsByStation;
    std::vector<std::string> warnings;
};

struct EventCargoEstimate {
    int maxBoxSizeScu = 32;
    int boxesPerContract = 3;
};

class EventOptimizer final {
public:
    [[nodiscard]] EventOptimizationResult assignInitial(
        const Event &event,
        const EventRound &round,
        const DistanceMatrix &distances,
        EventCargoEstimate cargoEstimate = {}) const;

    [[nodiscard]] EventOptimizationResult reassignAvailableTeam(
        const Event &event,
        const EventRound &round,
        const EntityId &teamId,
        const DistanceMatrix &distances) const;

    [[nodiscard]] EventOptimizationResult refresh(
        const Event &event,
        const EventRound &round,
        const DistanceMatrix &distances,
        std::vector<std::string> warnings = {}) const;
};

} // namespace pyro::core
