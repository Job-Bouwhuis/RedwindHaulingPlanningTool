#include "Core/World/DistanceMatrix.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace pyro::core {

DistanceMatrix::DistanceMatrix(std::vector<EntityId> stationIds)
    : stationIds_(std::move(stationIds))
{
    std::unordered_set<EntityId> uniqueIds;
    for (const auto &stationId : stationIds_) {
        if (stationId.empty() || !uniqueIds.insert(stationId).second) {
            throw std::invalid_argument("Distance matrix station IDs must be non-empty and unique");
        }
        distancesGm_.emplace(StationPair{stationId, stationId}, 0.0);
    }
}

void DistanceMatrix::setDistance(
    const EntityId &fromStationId, const EntityId &toStationId, double distanceGm)
{
    requireKnownStation(fromStationId);
    requireKnownStation(toStationId);
    if (!std::isfinite(distanceGm) || distanceGm < 0.0) {
        throw std::invalid_argument("Distance must be a finite, non-negative value in Gm");
    }
    if (fromStationId == toStationId && distanceGm != 0.0) {
        throw std::invalid_argument("A station's distance to itself must be zero");
    }
    if (fromStationId != toStationId && distanceGm == 0.0) {
        throw std::invalid_argument("Distance between distinct stations must be positive");
    }
    distancesGm_[normalizedPair(fromStationId, toStationId)] = distanceGm;
}

void DistanceMatrix::markUnavailable(
    const EntityId &fromStationId, const EntityId &toStationId)
{
    requireKnownStation(fromStationId);
    requireKnownStation(toStationId);
    if (fromStationId == toStationId) {
        throw std::invalid_argument("A station's distance to itself is always zero");
    }
    distancesGm_.erase(normalizedPair(fromStationId, toStationId));
}

void DistanceMatrix::setLocationSystem(const EntityId &locationId, const EntityId &systemId)
{
    requireKnownStation(locationId);
    if (systemId.empty()) {
        throw std::invalid_argument("System ID must not be empty");
    }
    systemByLocationId_[locationId] = systemId;
}

void DistanceMatrix::setLocationIsPlanetaryEndpoint(
    const EntityId &locationId, bool isPlanetaryEndpoint)
{
    requireKnownStation(locationId);
    if (isPlanetaryEndpoint) planetaryEndpointIds_.insert(locationId);
    else planetaryEndpointIds_.erase(locationId);
}

void DistanceMatrix::setJumpgateConnection(
    const EntityId &connectionId,
    const EntityId &fromSystemId,
    const EntityId &toSystemId,
    const EntityId &fromEndpointLocationId,
    const EntityId &toEndpointLocationId,
    std::optional<double> distanceGm,
    bool bidirectional,
    std::string sourceReference)
{
    if (connectionId.empty() || fromSystemId.empty() || toSystemId.empty()
        || fromSystemId == toSystemId) {
        throw std::invalid_argument("Jumpgate connection requires an ID and two distinct systems");
    }
    requireKnownStation(fromEndpointLocationId);
    requireKnownStation(toEndpointLocationId);
    if (distanceGm && (!std::isfinite(*distanceGm) || *distanceGm < 0.0)) {
        throw std::invalid_argument("Jumpgate distance must be a finite non-negative Gm value");
    }
    if (systemByLocationId_[fromEndpointLocationId] != fromSystemId
        || systemByLocationId_[toEndpointLocationId] != toSystemId) {
        throw std::invalid_argument("Jumpgate endpoint system assignments do not match its connection");
    }
    jumpgateEdges_[connectionId] = JumpgateEdge{
        connectionId, fromSystemId, toSystemId, fromEndpointLocationId,
        toEndpointLocationId, distanceGm, bidirectional, std::move(sourceReference)};
}

void DistanceMatrix::removeJumpgateConnection(const EntityId &connectionId)
{
    jumpgateEdges_.erase(connectionId);
}

bool DistanceMatrix::containsStationId(const EntityId &stationId) const
{
    return std::find(stationIds_.begin(), stationIds_.end(), stationId) != stationIds_.end();
}

std::optional<double> DistanceMatrix::distanceBetween(
    const EntityId &fromStationId, const EntityId &toStationId) const
{
    if (fromStationId.empty() || toStationId.empty()) {
        return std::nullopt;
    }
    const auto fromSystem = systemByLocationId_.find(fromStationId);
    const auto toSystem = systemByLocationId_.find(toStationId);
    if (fromStationId != toStationId && fromSystem != systemByLocationId_.end()
        && toSystem != systemByLocationId_.end() && fromSystem->second != toSystem->second) {
        const auto route = calculateRouteDistance({fromStationId, toStationId});
        return route.totalGm;
    }

    const auto direct = distancesGm_.find(normalizedPair(fromStationId, toStationId));
    return direct == distancesGm_.end() ? std::nullopt : std::optional<double>(direct->second);
}

RouteDistanceResult DistanceMatrix::calculateRouteDistance(
    const std::vector<EntityId> &stationSequence) const
{
    RouteDistanceResult result{0.0, {}, {}, 0};
    for (std::size_t index = 1; index < stationSequence.size(); ++index) {
        const auto &from = stationSequence[index - 1];
        const auto &to = stationSequence[index];

        const auto fromSystem = systemByLocationId_.find(from);
        const auto toSystem = systemByLocationId_.find(to);
        if (fromSystem != systemByLocationId_.end() && toSystem != systemByLocationId_.end()
            && fromSystem->second != toSystem->second) {
            const auto gates = shortestJumpgatePath(fromSystem->second, toSystem->second);
            if (gates) {
                EntityId currentLocation = from;
                for (const auto &[gate, forward] : *gates) {
                    const EntityId &entryEndpoint = forward
                        ? gate.fromEndpointLocationId : gate.toEndpointLocationId;
                    const EntityId &exitEndpoint = forward
                        ? gate.toEndpointLocationId : gate.fromEndpointLocationId;
                    const auto withinSystem = calculateDirectRouteDistance(currentLocation, entryEndpoint);
                    result.legs.insert(result.legs.end(), withinSystem.legs.begin(), withinSystem.legs.end());
                    result.unavailableLegs.insert(result.unavailableLegs.end(),
                        withinSystem.unavailableLegs.begin(), withinSystem.unavailableLegs.end());
                    if (result.totalGm && withinSystem.totalGm) {
                        *result.totalGm += *withinSystem.totalGm;
                    } else {
                        result.totalGm.reset();
                    }

                    DistanceLeg gateLeg{entryEndpoint, exitEndpoint,
                                        DistanceLegKind::Jumpgate, gate.distanceGm};
                    result.legs.push_back(gateLeg);
                    ++result.jumpgateCount;
                    if (!gate.distanceGm) {
                        result.unavailableLegs.push_back(gateLeg);
                        result.totalGm.reset();
                    } else if (result.totalGm) {
                        *result.totalGm += *gate.distanceGm;
                    }
                    currentLocation = exitEndpoint;
                }

                const auto finalLeg = calculateDirectRouteDistance(currentLocation, to);
                result.legs.insert(result.legs.end(), finalLeg.legs.begin(), finalLeg.legs.end());
                result.unavailableLegs.insert(result.unavailableLegs.end(),
                    finalLeg.unavailableLegs.begin(), finalLeg.unavailableLegs.end());
                if (result.totalGm && finalLeg.totalGm) {
                    *result.totalGm += *finalLeg.totalGm;
                } else {
                    result.totalGm.reset();
                }
                continue;
            }

            DistanceLeg unknownGateLeg{from, to,
                DistanceLegKind::UnknownInterSystemConnection, std::nullopt};
            result.legs.push_back(unknownGateLeg);
            result.unavailableLegs.push_back(unknownGateLeg);
            result.jumpgateCountComplete = false;
            result.totalGm.reset();
            continue;
        }

        const auto direct = calculateDirectRouteDistance(from, to);
        result.legs.insert(result.legs.end(), direct.legs.begin(), direct.legs.end());
        result.unavailableLegs.insert(result.unavailableLegs.end(),
            direct.unavailableLegs.begin(), direct.unavailableLegs.end());
        if (result.totalGm && direct.totalGm) *result.totalGm += *direct.totalGm;
        else result.totalGm.reset();
    }
    return result;
}

RouteDistanceResult DistanceMatrix::calculateDirectRouteDistance(
    const EntityId &fromStationId, const EntityId &toStationId) const
{
    const auto distance = distancesGm_.find(normalizedPair(fromStationId, toStationId));
    const auto kind = planetaryEndpointIds_.contains(fromStationId)
            || planetaryEndpointIds_.contains(toStationId)
        ? DistanceLegKind::PlanetaryEndpoint : DistanceLegKind::WithinSystem;
    if (distance == distancesGm_.end()) {
        DistanceLeg leg{fromStationId, toStationId, kind, std::nullopt};
        return {std::nullopt, {leg}, {leg}, 0};
    }
    DistanceLeg leg{fromStationId, toStationId, kind, distance->second};
    return {distance->second, {}, {leg}, 0};
}

std::optional<std::vector<std::pair<DistanceMatrix::JumpgateEdge, bool>>>
DistanceMatrix::shortestJumpgatePath(
    const EntityId &fromSystemId, const EntityId &toSystemId) const
{
    using Parent = std::pair<EntityId, std::pair<EntityId, bool>>;
    std::map<EntityId, Parent> parentBySystem;
    std::vector<EntityId> pending{fromSystemId};
    parentBySystem.emplace(fromSystemId, Parent{{}, {{}, true}});

    for (std::size_t index = 0; index < pending.size(); ++index) {
        const EntityId current = pending[index];
        if (current == toSystemId) break;

        for (const auto &[unusedId, gate] : jumpgateEdges_) {
            (void)unusedId;
            EntityId next;
            bool forward = true;
            if (gate.fromSystemId == current) {
                next = gate.toSystemId;
            } else if (gate.bidirectional && gate.toSystemId == current) {
                next = gate.fromSystemId;
                forward = false;
            } else {
                continue;
            }
            if (parentBySystem.contains(next)) continue;
            parentBySystem.emplace(next, Parent{current, {gate.id, forward}});
            pending.push_back(next);
        }
    }

    if (!parentBySystem.contains(toSystemId)) return std::nullopt;

    std::vector<std::pair<JumpgateEdge, bool>> path;
    EntityId cursor = toSystemId;
    while (cursor != fromSystemId) {
        const auto parent = parentBySystem.at(cursor);
        const auto gate = jumpgateEdges_.find(parent.second.first);
        if (gate == jumpgateEdges_.end()) return std::nullopt;
        path.emplace_back(gate->second, parent.second.second);
        cursor = parent.first;
    }
    std::reverse(path.begin(), path.end());
    return path;
}

DistanceMatrix::StationPair DistanceMatrix::normalizedPair(
    const EntityId &fromStationId, const EntityId &toStationId) const
{
    requireKnownStation(fromStationId);
    requireKnownStation(toStationId);
    if (fromStationId < toStationId) {
        return {fromStationId, toStationId};
    }
    return {toStationId, fromStationId};
}

void DistanceMatrix::requireKnownStation(const EntityId &stationId) const
{
    if (!containsStationId(stationId)) {
        throw std::invalid_argument("Distance matrix lookup referenced an unknown station ID");
    }
}

std::string formatDistanceGm(double distanceGm, int decimalPlaces)
{
    if (!std::isfinite(distanceGm) || distanceGm < 0.0 || decimalPlaces < 0 || decimalPlaces > 9) {
        throw std::invalid_argument("Distance formatting requires a finite non-negative value and 0-9 decimals");
    }
    std::ostringstream formatted;
    formatted.imbue(std::locale::classic());
    formatted << std::fixed << std::setprecision(decimalPlaces) << distanceGm << " Gm";
    return formatted.str();
}

void updateJumpgateSummary(RoutePlan &plan, const DistanceMatrix &distances)
{
    plan.distanceComplete = true;
    plan.jumpgateCount = 0;
    plan.jumpgateCountComplete = true;
    for (const auto &shipRoute : plan.shipRoutes) {
        std::vector<EntityId> sequence;
        if (shipRoute.route.startingStationId) {
            sequence.push_back(*shipRoute.route.startingStationId);
        }
        for (const auto &stop : shipRoute.route.stops) {
            sequence.push_back(stop.stationId);
        }
        const auto route = distances.calculateRouteDistance(sequence);
        plan.distanceComplete = plan.distanceComplete && route.isComplete();
        plan.jumpgateCount += route.jumpgateCount;
        plan.jumpgateCountComplete = plan.jumpgateCountComplete && route.jumpgateCountComplete;
    }
    if (!plan.jumpgateCountComplete) {
        const std::string message =
            "Jumpgate count is incomplete because one or more cross-system connections are unmapped";
        if (std::find(plan.warnings.begin(), plan.warnings.end(), message) == plan.warnings.end()) {
            plan.warnings.push_back(message);
        }
    }
    if (!plan.distanceComplete) {
        const std::string message =
            "One or more route legs have no authoritative Gm distance; route totals are incomplete";
        if (std::find(plan.warnings.begin(), plan.warnings.end(), message) == plan.warnings.end()) {
            plan.warnings.push_back(message);
        }
    }
}

} // namespace pyro::core
