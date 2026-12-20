#include "Core/World/WorldModel.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>

namespace pyro::core {
namespace {

std::string normalizedName(std::string value)
{
    const auto notSpace = [](unsigned char ch) { return !std::isspace(ch); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), notSpace));
    value.erase(std::find_if(value.rbegin(), value.rend(), notSpace).base(), value.end());
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    constexpr std::string_view suffix = " system";
    if (value.size() >= suffix.size()
        && value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0) {
        value.erase(value.size() - suffix.size());
    }
    return value;
}

std::string gatewayTargetName(const std::string &stationName)
{
    const auto normalized = normalizedName(stationName);
    constexpr std::string_view suffix = " gateway";
    if (normalized.size() <= suffix.size()
        || normalized.compare(normalized.size() - suffix.size(), suffix.size(), suffix) != 0) {
        return {};
    }
    return normalized.substr(0, normalized.size() - suffix.size());
}

} // namespace

WorldMapValidationResult validateWorldMap(const WorldMapData &world)
{
    WorldMapValidationResult result;
    std::map<EntityId, const WorldSystem *> systemsById;
    std::map<EntityId, const WorldLocation *> locationsById;
    std::set<EntityId> systemSourceIds;
    std::set<EntityId> locationSourceIds;

    for (const auto &system : world.systems) {
        if (system.id.empty() || system.sourceUuid.empty() || system.name.empty()) {
            result.errors.emplace_back("World systems require an app ID, source UUID, and name");
        }
        if (!systemsById.emplace(system.id, &system).second) {
            result.errors.emplace_back("World system IDs must be unique");
        }
        if (!system.sourceUuid.empty() && !systemSourceIds.insert(system.sourceUuid).second) {
            result.errors.emplace_back("World system source UUIDs must be unique");
        }
    }

    for (const auto &location : world.locations) {
        if (location.id.empty() || location.sourceUuid.empty() || location.name.empty()) {
            result.errors.emplace_back("World locations require an app ID, source UUID, and name");
        }
        if (!locationsById.emplace(location.id, &location).second) {
            result.errors.emplace_back("World location IDs must be unique");
        }
        if (!location.sourceUuid.empty() && !locationSourceIds.insert(location.sourceUuid).second) {
            result.errors.emplace_back("World location source UUIDs must be unique");
        }
        if (!systemsById.contains(location.systemId)) {
            result.errors.emplace_back("World location references an unknown system: " + location.id);
        }
        if (location.parentLocationId) {
            const auto parent = std::find_if(world.locations.begin(), world.locations.end(),
                [&location](const WorldLocation &candidate) {
                    return candidate.id == *location.parentLocationId;
                });
            if (parent == world.locations.end()) {
                result.errors.emplace_back("World location references an unknown parent: " + location.id);
            } else if (parent->systemId != location.systemId) {
                result.errors.emplace_back("World location parent belongs to a different system: " + location.id);
            }
            if (*location.parentLocationId == location.id) {
                result.errors.emplace_back("World location cannot be its own parent: " + location.id);
            }
        }
        if ((location.mapX && !std::isfinite(*location.mapX))
            || (location.mapY && !std::isfinite(*location.mapY))) {
            result.errors.emplace_back("World map coordinates must be finite when provided");
        }
        if (location.sourcePosition && std::any_of(location.sourcePosition->components.begin(),
                location.sourcePosition->components.end(), [](double component) {
                    return !std::isfinite(component);
                })) {
            result.errors.emplace_back("Raw source position components must be finite when provided");
        }
    }

    std::set<EntityId> jumpgateIds;
    for (const auto &gate : world.jumpgates) {
        if (gate.id.empty() || !jumpgateIds.insert(gate.id).second) {
            result.errors.emplace_back("Jumpgate IDs must be non-empty and unique");
        }
        if (gate.fromSystemId == gate.toSystemId
            || !systemsById.contains(gate.fromSystemId) || !systemsById.contains(gate.toSystemId)) {
            result.errors.emplace_back("Jumpgate must connect two known, distinct systems");
        }
        const auto from = locationsById.find(gate.fromEndpointLocationId);
        const auto to = locationsById.find(gate.toEndpointLocationId);
        if (from == locationsById.end() || to == locationsById.end()) {
            result.errors.emplace_back("Jumpgate endpoints must reference known world locations");
        } else if (from->second->systemId != gate.fromSystemId
                   || to->second->systemId != gate.toSystemId) {
            result.errors.emplace_back("Jumpgate endpoint system does not match the connection");
        }
        if (gate.distanceGm && (!std::isfinite(*gate.distanceGm) || *gate.distanceGm < 0.0)) {
            result.errors.emplace_back("Jumpgate distance must be a finite non-negative Gm value");
        }
    }
    return result;
}

WorldGatewayInferenceResult inferNamedGatewayConnections(const WorldMapData &world)
{
    WorldGatewayInferenceResult result;
    std::map<std::string, std::vector<const WorldSystem *>> systemsByName;
    std::map<EntityId, const WorldSystem *> systemsById;
    std::map<std::pair<EntityId, std::string>, std::vector<const WorldLocation *>> gatewaysBySystemAndName;

    for (const auto &system : world.systems) {
        systemsByName[normalizedName(system.name)].push_back(&system);
        systemsById.emplace(system.id, &system);
    }
    for (const auto &location : world.locations) {
        if (!gatewayTargetName(location.name).empty()) {
            gatewaysBySystemAndName[{location.systemId, normalizedName(location.name)}].push_back(&location);
        }
    }

    std::set<std::pair<EntityId, EntityId>> linkedPairs;
    for (const auto &location : world.locations) {
        const std::string targetName = gatewayTargetName(location.name);
        if (targetName.empty()) continue;

        const auto sourceSystem = systemsById.find(location.systemId);
        const auto targetSystems = systemsByName.find(targetName);
        if (sourceSystem == systemsById.end() || targetSystems == systemsByName.end()
            || targetSystems->second.size() != 1 || targetSystems->second.front()->id == location.systemId) {
            result.unresolvedGatewayLocationIds.push_back(location.id);
            continue;
        }

        const auto *targetSystem = targetSystems->second.front();
        const std::string reciprocalName = normalizedName(
            normalizedName(sourceSystem->second->name) + " Gateway");
        const auto reciprocal = gatewaysBySystemAndName.find({targetSystem->id, reciprocalName});
        if (reciprocal == gatewaysBySystemAndName.end() || reciprocal->second.size() != 1) {
            result.unresolvedGatewayLocationIds.push_back(location.id);
            continue;
        }

        const auto *reciprocalLocation = reciprocal->second.front();
        auto pair = std::minmax(location.id, reciprocalLocation->id);
        if (!linkedPairs.emplace(pair.first, pair.second).second) continue;

        const bool currentIsCanonicalFirst = location.id == pair.first;
        const auto *firstLocation = currentIsCanonicalFirst ? &location : reciprocalLocation;
        const auto *secondLocation = currentIsCanonicalFirst ? reciprocalLocation : &location;
        const auto *firstSystem = systemsById.at(firstLocation->systemId);
        const auto *secondSystem = systemsById.at(secondLocation->systemId);
        result.jumpgates.push_back({
            "gateway:" + pair.first + ":" + pair.second,
            firstSystem->id,
            secondSystem->id,
            firstLocation->id,
            secondLocation->id,
            std::nullopt,
            true,
            "Reciprocal destination-system Gateway names"});
    }
    return result;
}

void configureWorldTravel(DistanceMatrix &distances, const WorldMapData &world)
{
    const auto validation = validateWorldMap(world);
    if (!validation.isValid()) {
        throw std::invalid_argument("Cannot configure travel for invalid world data: "
                                    + validation.errors.front());
    }
    for (const auto &location : world.locations) {
        distances.setLocationSystem(location.id, location.systemId);
        const bool planetaryEndpoint = location.kind == WorldLocationKind::LandingZone
            || location.kind == WorldLocationKind::SurfaceLocation;
        distances.setLocationIsPlanetaryEndpoint(location.id, planetaryEndpoint);
    }
    std::set<std::pair<EntityId, EntityId>> configuredSystemPairs;
    for (const auto &gate : world.jumpgates) {
        distances.setJumpgateConnection(gate.id, gate.fromSystemId, gate.toSystemId,
            gate.fromEndpointLocationId, gate.toEndpointLocationId, JumpgateTravelDistanceGm,
            gate.bidirectional, gate.sourceReference);
        configuredSystemPairs.insert(std::minmax(gate.fromSystemId, gate.toSystemId));
    }
    const auto inferred = inferNamedGatewayConnections(world);
    for (const auto &gate : inferred.jumpgates) {
        if (configuredSystemPairs.contains(std::minmax(gate.fromSystemId, gate.toSystemId))) continue;
        distances.setJumpgateConnection(gate.id, gate.fromSystemId, gate.toSystemId,
            gate.fromEndpointLocationId, gate.toEndpointLocationId, JumpgateTravelDistanceGm,
            gate.bidirectional, gate.sourceReference);
    }
}

} // namespace pyro::core
