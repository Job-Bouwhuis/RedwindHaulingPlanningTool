#pragma once

#include "Core/World/SourceDataModels.h"
#include "Core/World/DistanceMatrix.h"

#include <optional>
#include <string>
#include <vector>

namespace pyro::core {

inline constexpr double JumpgateTravelDistanceGm = 15.0;
inline constexpr double JumpgateEntryTimeMinutes = 2.0;

enum class WorldLocationKind {
    Star,
    Planet,
    Moon,
    AsteroidBelt,
    OrbitalStation,
    SpaceStation,
    JumpPoint,
    LandingZone,
    SurfaceLocation,
    Other,
};

struct WorldSystem {
    EntityId id;
    EntityId sourceUuid;
    std::string name;
};

struct WorldLocation {
    EntityId id;
    EntityId sourceUuid;
    std::string name;
    EntityId systemId;
    std::optional<EntityId> parentLocationId;
    WorldLocationKind kind = WorldLocationKind::Other;
    std::optional<SourcePosition> sourcePosition;
    // Display projection only. These values must never feed distance math.
    std::optional<double> mapX;
    std::optional<double> mapY;
};

struct WorldJumpgate {
    EntityId id;
    EntityId fromSystemId;
    EntityId toSystemId;
    EntityId fromEndpointLocationId;
    EntityId toEndpointLocationId;
    std::optional<double> distanceGm;
    bool bidirectional = true;
    std::string sourceReference;
};

struct WorldMapData {
    SourceSnapshotMetadata source;
    std::vector<WorldSystem> systems;
    std::vector<WorldLocation> locations;
    std::vector<WorldJumpgate> jumpgates;
    std::vector<std::string> importWarnings;
};

struct WorldMapValidationResult {
    std::vector<std::string> errors;
    [[nodiscard]] bool isValid() const noexcept { return errors.empty(); }
};

struct WorldGatewayInferenceResult {
    std::vector<WorldJumpgate> jumpgates;
    std::vector<EntityId> unresolvedGatewayLocationIds;
};

[[nodiscard]] WorldMapValidationResult validateWorldMap(const WorldMapData &world);
[[nodiscard]] WorldGatewayInferenceResult inferNamedGatewayConnections(const WorldMapData &world);
void configureWorldTravel(DistanceMatrix &distances, const WorldMapData &world);

} // namespace pyro::core
