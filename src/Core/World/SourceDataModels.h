#pragma once

#include "Core/Models/Models.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pyro::core {

// Models for data imported from scunpacked-data. These remain separate from
// the app's editable planning models so an upstream refresh can replace source
// facts without rewriting user plans or fleet profiles.
struct SourcePosition {
    // The upstream exporter names these components x, y, z. X/Y are rendered
    // directly as user-approved display geometry; preserve the full source
    // values, and never feed any component into operational distance math.
    std::vector<double> components;
    std::optional<std::string> coordinateFrame;
};

struct SourceWorldLocation {
    EntityId sourceUuid;
    std::string name;
    std::optional<EntityId> parentSourceUuid;
    std::optional<EntityId> systemSourceUuid;
    std::string sourceType;
    std::optional<std::string> sourceClassification;
    std::optional<SourcePosition> position;
    bool validQuantumTravelDestination = false;
    bool hiddenInStarmap = false;
};

struct SourceShip {
    EntityId sourceUuid;
    std::string className;
    std::string name;
    std::optional<std::string> manufacturer;
    // Optional until the repository's actual cargo-grid representation has
    // been verified and converted into SCU by the importer.
    std::optional<std::int64_t> cargoCapacityScu;
};

struct SourceHaulingOrder {
    std::string kind;
    EntityId commoditySourceUuid;
    std::string commodityName;
    std::optional<double> minimumScu;
    std::optional<double> maximumScu;
    std::optional<double> minimumAmount;
    std::optional<double> maximumAmount;
    std::optional<int> maximumContainerSize;
    std::optional<std::string> dropoffPool;
};

struct SourceContractLocationChoice {
    EntityId sourceUuid;
    std::string name;
    std::optional<EntityId> starmapSourceUuid;
};

struct SourceContractLocationPool {
    std::string key;
    std::string purpose;
    std::vector<SourceContractLocationChoice> resolvedLocations;
};

struct SourceMissionType {
    std::optional<EntityId> sourceUuid;
    std::string name;
};

struct SourceContract {
    EntityId sourceUuid;
    std::string debugName;
    std::string entryType;
    std::optional<SourceMissionType> missionType;
    std::optional<std::string> generatorClass;
    std::optional<std::string> title;
    std::optional<std::string> displayTitle;
    std::optional<std::string> description;
    std::vector<SourceContractLocationPool> locationPools;
    std::vector<SourceContractLocationChoice> requiredLocations;
    std::vector<SourceHaulingOrder> haulingOrders;
    std::vector<std::string> objectiveHandlerTypes;
    bool combatFieldPresent = false;
    std::size_t combatEntryCount = 0;
};

enum class HaulingContractDisposition {
    // Preliminary text/data heuristic only; UI must continue to label this
    // outcome as unverified until the source classifier is corpus-validated.
    LikelyCargoOnly,
    ExcludedMixedOrCombat,
    NeedsReview,
    NotHauling,
};

struct HaulingContractReview {
    EntityId sourceUuid;
    std::string displayName;
    std::string missionTypeName;
    HaulingContractDisposition disposition = HaulingContractDisposition::NeedsReview;
    std::vector<std::string> reasons;
};

struct SourceSnapshotMetadata {
    std::string repositoryUrl;
    std::string branch;
    std::string commit;
    std::string retrievedAtUtc;
    int parserSchemaVersion = 1;
};

} // namespace pyro::core
