#include "Core/World/HaulingContractClassifier.h"

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <utility>

namespace pyro::core {
namespace {

std::string lowercase(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

bool containsAny(const std::string &text, std::initializer_list<const char *> terms)
{
    return std::any_of(terms.begin(), terms.end(), [&text](const char *term) {
        return text.find(term) != std::string::npos;
    });
}

bool hasKnownPositiveCargoAmount(const SourceContract &contract)
{
    return std::any_of(contract.haulingOrders.begin(), contract.haulingOrders.end(),
                       [](const SourceHaulingOrder &order) {
        const auto positive = [](const std::optional<double> &value) {
            return value.has_value() && *value > 0.0;
        };
        return positive(order.minimumScu) || positive(order.maximumScu)
            || positive(order.minimumAmount) || positive(order.maximumAmount);
    });
}

} // namespace

HaulingContractReview reviewHaulingContract(const SourceContract &contract)
{
    HaulingContractReview result;
    result.sourceUuid = contract.sourceUuid;
    result.displayName = contract.displayTitle.value_or(
        contract.title.value_or(contract.debugName));

    std::string identityText = contract.debugName + " " + contract.entryType;
    if (contract.title) identityText += " " + *contract.title;
    if (contract.displayTitle) identityText += " " + *contract.displayTitle;
    if (contract.missionType) identityText += " " + contract.missionType->name;
    if (contract.generatorClass) identityText += " " + *contract.generatorClass;

    std::string searchableText = identityText;
    if (contract.description) searchableText += " " + *contract.description;
    searchableText = lowercase(std::move(searchableText));
    const std::string identityLower = lowercase(std::move(identityText));

    const bool haulingNameSignal = containsAny(identityLower, {"haul", "hauling", "cargo"});
    const bool cargoDescriptionSignal = contract.description
        && containsAny(lowercase(*contract.description), {"haul", "hauling", "cargo", "deliver", "freight"});
    const bool hasHaulingOrders = !contract.haulingOrders.empty();
    const bool hasCargoAmount = hasKnownPositiveCargoAmount(contract);

    const bool combatMetadataSignal = contract.combatEntryCount > 0;
    const bool combatTextSignal = containsAny(searchableText, {
        "combat", "mercenary", "bounty", "pirate", "hostile", "attack", "defend",
        "destroy", "eliminate", "kill", "hijack", "salvage", "boarding", "escort"
    });
    const bool mixedMissionFamilySignal = contract.generatorClass
        && containsAny(lowercase(*contract.generatorClass), {"salvage", "mercenary", "bounty", "combat"});

    if (combatMetadataSignal || combatTextSignal || mixedMissionFamilySignal) {
        result.disposition = HaulingContractDisposition::ExcludedMixedOrCombat;
        if (combatMetadataSignal) {
            result.reasons.emplace_back("Source record includes combat encounter data.");
        }
        if (combatTextSignal) {
            result.reasons.emplace_back("Name or description contains combat, salvage, or hostile-activity terms.");
        }
        if (mixedMissionFamilySignal) {
            result.reasons.emplace_back("Generator family suggests salvage, combat, or bounty work.");
        }
        if (hasHaulingOrders) {
            result.reasons.emplace_back("Cargo orders are present, but do not make a mixed mission cargo-only.");
        }
        return result;
    }

    if (!hasHaulingOrders) {
        if (haulingNameSignal || cargoDescriptionSignal) {
            result.disposition = HaulingContractDisposition::NeedsReview;
            result.reasons.emplace_back("Cargo-related name or description has no structured hauling orders.");
        } else {
            result.disposition = HaulingContractDisposition::NotHauling;
            result.reasons.emplace_back("No dedicated cargo-hauling signal or hauling orders were found.");
        }
        return result;
    }

    if (!hasCargoAmount) {
        result.disposition = HaulingContractDisposition::NeedsReview;
        result.reasons.emplace_back("Hauling orders do not contain a known positive cargo amount.");
        return result;
    }

    if (!contract.combatFieldPresent) {
        result.disposition = HaulingContractDisposition::NeedsReview;
        result.reasons.emplace_back("Combat metadata is absent, so cargo-only status cannot be confirmed.");
        return result;
    }

    if (!haulingNameSignal && !cargoDescriptionSignal) {
        result.disposition = HaulingContractDisposition::NeedsReview;
        result.reasons.emplace_back("Cargo orders exist, but the mission name and description do not confirm a haul-only job.");
        return result;
    }

    result.disposition = HaulingContractDisposition::LikelyCargoOnly;
    result.reasons.emplace_back("Heuristic found hauling identity and positive cargo amount with no combat signal; cargo-only status is not guaranteed.");
    return result;
}

} // namespace pyro::core
