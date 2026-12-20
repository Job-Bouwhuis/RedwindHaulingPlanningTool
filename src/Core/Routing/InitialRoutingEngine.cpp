#include "Core/Routing/InitialRoutingEngine.h"

#include "Core/Models/Validation.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace pyro::core {
namespace {

void improveWithTwoOpt(std::vector<EntityId> &sequence, const DistanceMatrix &distances)
{
    if (sequence.size() < 4) {
        return;
    }

    constexpr double ImprovementTolerance = 1e-9;
    bool improved = true;
    while (improved) {
        improved = false;
        for (std::size_t first = 1; first + 1 < sequence.size() && !improved; ++first) {
            for (std::size_t last = first + 1; last < sequence.size(); ++last) {
                const auto oldLeft = distances.distanceBetween(sequence[first - 1], sequence[first]);
                const auto newLeft = distances.distanceBetween(sequence[first - 1], sequence[last]);
                if (!oldLeft || !newLeft) {
                    continue;
                }

                double oldBoundaryDistance = *oldLeft;
                double newBoundaryDistance = *newLeft;
                if (last + 1 < sequence.size()) {
                    const auto oldRight = distances.distanceBetween(sequence[last], sequence[last + 1]);
                    const auto newRight = distances.distanceBetween(sequence[first], sequence[last + 1]);
                    if (!oldRight || !newRight) {
                        continue;
                    }
                    oldBoundaryDistance += *oldRight;
                    newBoundaryDistance += *newRight;
                }

                if (newBoundaryDistance + ImprovementTolerance < oldBoundaryDistance) {
                    std::reverse(sequence.begin() + static_cast<std::ptrdiff_t>(first),
                                 sequence.begin() + static_cast<std::ptrdiff_t>(last + 1));
                    improved = true;
                    break;
                }
            }
        }
    }
}

} // namespace

SingleShipRouteResult InitialRoutingEngine::calculateSingleShipRoute(
    const SingleShipRoutingRequest &request, const DistanceMatrix &distances) const
{
    SingleShipRouteResult result;
    if (!request.startingStationId.empty()) {
        result.route.startingStationId = request.startingStationId;
    }

    const auto contractValidation = validate(request.contractAvailability);
    if (!contractValidation.isValid()) {
        result.warnings = contractValidation.errors;
        return result;
    }

    for (const auto &[stationId, count] : request.contractAvailability.countsByStation) {
        if (count > 0) {
            result.unassignedContractsByStation.emplace(stationId, count);
        }
    }

    if (!distances.containsStationId(request.startingStationId)) {
        result.warnings.emplace_back("Starting station is not defined in the distance matrix");
        return result;
    }

    for (auto contract = result.unassignedContractsByStation.begin();
         contract != result.unassignedContractsByStation.end();) {
        if (!distances.containsStationId(contract->first)) {
            result.warnings.emplace_back("Contract station is not defined in the distance matrix: "
                                         + contract->first);
            ++contract;
        } else {
            ++contract;
        }
    }

    std::vector<EntityId> sequence{request.startingStationId};
    std::map<EntityId, int> assignedContracts;
    EntityId currentStationId = request.startingStationId;

    const auto startingStationContracts = result.unassignedContractsByStation.find(currentStationId);
    if (startingStationContracts != result.unassignedContractsByStation.end()) {
        assignedContracts.emplace(request.startingStationId, startingStationContracts->second);
        result.unassignedContractsByStation.erase(startingStationContracts);
        sequence.push_back(request.startingStationId);
    }

    while (!result.unassignedContractsByStation.empty()) {
        std::optional<EntityId> nearestStationId;
        double nearestDistance = std::numeric_limits<double>::infinity();
        for (const auto &[stationId, count] : result.unassignedContractsByStation) {
            (void)count;
            if (!distances.containsStationId(stationId)) {
                continue;
            }
            const auto legRoute = distances.calculateRouteDistance({currentStationId, stationId});
            const auto legDistance = legRoute.totalGm;
            const bool connectedUnknownJump = !legDistance && legRoute.jumpgateCount > 0;
            if (!legDistance && !connectedUnknownJump) {
                continue;
            }
            constexpr double TieTolerance = 1e-9;
            const double comparisonDistance = legDistance.value_or(std::numeric_limits<double>::infinity());
            if (!nearestStationId || comparisonDistance < nearestDistance - TieTolerance
                || (std::abs(comparisonDistance - nearestDistance) <= TieTolerance
                    && stationId < *nearestStationId)) {
                nearestDistance = comparisonDistance;
                nearestStationId = stationId;
            }
        }

        if (!nearestStationId) {
            result.warnings.emplace_back(
                "No hardcoded distance is available from the current station to the remaining work; "
                "those contracts remain unassigned.");
            break;
        }

        const auto contractCount = result.unassignedContractsByStation.at(*nearestStationId);
        assignedContracts.emplace(*nearestStationId, contractCount);
        result.unassignedContractsByStation.erase(*nearestStationId);
        sequence.push_back(*nearestStationId);
        currentStationId = *nearestStationId;
    }

    improveWithTwoOpt(sequence, distances);
    result.route.stops.reserve(assignedContracts.size());
    for (std::size_t index = 1; index < sequence.size(); ++index) {
        const auto &stationId = sequence[index];
        const auto assigned = assignedContracts.find(stationId);
        if (assigned == assignedContracts.end()) {
            continue;
        }
        result.route.stops.push_back({stationId, assigned->second, RouteStopKind::Pickup, {}});
        result.assignedContractCount += assigned->second;
    }

    const auto routeValidation = validate(result.route);
    if (!routeValidation.isValid()) {
        result.warnings.insert(result.warnings.end(),
                               routeValidation.errors.begin(), routeValidation.errors.end());
        return result;
    }

    const auto routeDistance = distances.calculateRouteDistance(sequence);
    result.routeDistanceGm = routeDistance.totalGm;
    result.unavailableDistanceLegs = routeDistance.unavailableLegs;
    if (!routeDistance.isComplete() && result.warnings.empty()) {
        result.warnings.emplace_back("The route contains one or more unavailable distance legs");
    }
    return result;
}

} // namespace pyro::core
