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
    const auto distance = distancesGm_.find(normalizedPair(fromStationId, toStationId));
    if (distance == distancesGm_.end()) {
        return std::nullopt;
    }
    return distance->second;
}

RouteDistanceResult DistanceMatrix::calculateRouteDistance(
    const std::vector<EntityId> &stationSequence) const
{
    RouteDistanceResult result{0.0, {}};
    for (std::size_t index = 1; index < stationSequence.size(); ++index) {
        const auto &from = stationSequence[index - 1];
        const auto &to = stationSequence[index];
        const auto distance = distanceBetween(from, to);
        if (!distance) {
            result.unavailableLegs.push_back({from, to});
            result.totalGm.reset();
        } else if (result.totalGm) {
            *result.totalGm += *distance;
        }
    }
    return result;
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

} // namespace pyro::core
