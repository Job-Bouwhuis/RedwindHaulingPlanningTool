#include "Core/Models/Validation.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <unordered_set>

namespace pyro::core {
namespace {

void requireId(const EntityId &id, const char *description, ValidationResult &result)
{
    if (id.empty()) {
        result.errors.emplace_back(std::string(description) + " ID must not be empty");
    }
}

} // namespace

ValidationResult validate(const Station &station)
{
    ValidationResult result;
    requireId(station.id, "Station", result);
    if (!std::isfinite(station.mapX) || !std::isfinite(station.mapY)) {
        result.errors.emplace_back("Station map coordinates must be finite");
    }
    return result;
}

ValidationResult validate(const Ship &ship)
{
    ValidationResult result;
    requireId(ship.id, "Ship", result);
    if (ship.containerCapacity <= 0) {
        result.errors.emplace_back("Ship container capacity must be positive");
    }
    if (!std::isfinite(ship.travelSpeed100kKmPerSec) || ship.travelSpeed100kKmPerSec < 0.0) {
        result.errors.emplace_back("Ship travel speed must be finite and non-negative");
    }
    return result;
}

ValidationResult validate(const Fleet &fleet)
{
    ValidationResult result;
    requireId(fleet.id, "Fleet", result);
    std::unordered_set<EntityId> ids;
    for (const auto &ship : fleet.ships) {
        const auto shipResult = validate(ship);
        result.errors.insert(result.errors.end(), shipResult.errors.begin(), shipResult.errors.end());
        if (!ids.insert(ship.id).second) {
            result.errors.emplace_back("Fleet ship IDs must be unique");
        }
    }
    if (fleet.quickAddShipTemplate) {
        const auto templateResult = validate(*fleet.quickAddShipTemplate);
        result.errors.insert(result.errors.end(), templateResult.errors.begin(), templateResult.errors.end());
    }
    return result;
}

ValidationResult validate(const Contract &contract)
{
    ValidationResult result;
    requireId(contract.id, "Contract", result);
    requireId(contract.stationId, "Contract station", result);
    return result;
}

ValidationResult validate(const ContractSet &contracts)
{
    ValidationResult result;
    std::set<EntityId> contractIds;
    std::map<EntityId, int> identifiedCountsByStation;
    for (const auto &[stationId, count] : contracts.countsByStation) {
        requireId(stationId, "Contract station", result);
        if (count < 0) {
            result.errors.emplace_back("Contract counts must not be negative");
        }
    }
    for (const auto &contract : contracts.identifiedContracts) {
        const auto contractValidation = validate(contract);
        result.errors.insert(result.errors.end(), contractValidation.errors.begin(),
                             contractValidation.errors.end());
        if (!contractIds.insert(contract.id).second)
            result.errors.emplace_back("Identified contract IDs must be unique");
        requireId(contract.dropoffStationId, "Identified contract dropoff station", result);
        ++identifiedCountsByStation[contract.stationId];
    }
    for (const auto &[stationId, identifiedCount] : identifiedCountsByStation) {
        const auto aggregate = contracts.countsByStation.find(stationId);
        if (aggregate == contracts.countsByStation.end() || identifiedCount > aggregate->second)
            result.errors.emplace_back("Identified contracts exceed aggregate pickup count at station: " + stationId);
    }
    return result;
}

ValidationResult validate(const Team &team)
{
    ValidationResult result;
    requireId(team.id, "Team", result);
    if (team.startingStationId) {
        requireId(*team.startingStationId, "Team starting station", result);
    }
    if (team.maxStationsPerRound <= 0) {
        result.errors.emplace_back("Team station claim limit must be positive");
    }
    if (!std::isfinite(team.stopoverBiasMinutes) || team.stopoverBiasMinutes < 0.0) {
        result.errors.emplace_back("Team stopover time bias must be finite and non-negative");
    }
    if (team.boxMonkeyCount < 0) {
        result.errors.emplace_back("Team box monkey count must not be negative");
    }
    if (!std::isfinite(team.cargoHandlingMinutesPerStop)
        || team.cargoHandlingMinutesPerStop < 0.0) {
        result.errors.emplace_back("Team cargo handling time must be finite and non-negative");
    }
    std::unordered_set<EntityId> shipIds;
    for (const auto &shipId : team.shipIds) {
        requireId(shipId, "Team ship", result);
        if (!shipIds.insert(shipId).second) {
            result.errors.emplace_back("A team cannot list the same ship more than once");
        }
    }
    return result;
}

ValidationResult validate(const Event &event)
{
    ValidationResult result;
    requireId(event.id, "Event", result);

    std::unordered_set<EntityId> shipIds;
    for (const auto &ship : event.ships) {
        const auto shipResult = validate(ship);
        result.errors.insert(result.errors.end(), shipResult.errors.begin(), shipResult.errors.end());
        if (!shipIds.insert(ship.id).second) {
            result.errors.emplace_back("Event ship IDs must be unique");
        }
    }

    std::unordered_set<EntityId> teamIds;
    std::unordered_set<EntityId> assignedShipIds;
    for (const auto &team : event.teams) {
        const auto teamResult = validate(team);
        result.errors.insert(result.errors.end(), teamResult.errors.begin(), teamResult.errors.end());
        if (!teamIds.insert(team.id).second) {
            result.errors.emplace_back("Event team IDs must be unique");
        }
        for (const auto &shipId : team.shipIds) {
            if (!shipIds.contains(shipId)) {
                result.errors.emplace_back("Team references a ship not configured for the event: " + shipId);
            }
            if (!assignedShipIds.insert(shipId).second) {
                result.errors.emplace_back("A ship cannot be assigned to more than one team");
            }
        }
    }
    return result;
}

ValidationResult validate(const EventRound &round, const Event &event)
{
    ValidationResult result;
    requireId(round.id, "Event round", result);
    const auto eventResult = validate(event);
    result.errors.insert(result.errors.end(), eventResult.errors.begin(), eventResult.errors.end());
    const auto contractsResult = validate(round.contractAvailability);
    result.errors.insert(result.errors.end(), contractsResult.errors.begin(), contractsResult.errors.end());

    std::unordered_set<EntityId> eventTeamIds;
    std::size_t activeClaimCapacity = 0;
    for (const auto &team : event.teams) {
        eventTeamIds.insert(team.id);
        if (!team.shipIds.empty()) {
            activeClaimCapacity += static_cast<std::size_t>(std::max(1, team.maxStationsPerRound));
        }
    }
    std::size_t workStationCount = 0;
    for (const auto &[stationId, count] : round.contractAvailability.countsByStation) {
        (void)stationId;
        if (count > 0) ++workStationCount;
    }
    const bool claimLimitRelaxed = workStationCount > activeClaimCapacity;
    std::map<EntityId, std::unordered_set<EntityId>> claimedStationsByTeam;
    for (const auto &[stationId, owners] : round.stationClaimOwners) {
        requireId(stationId, "Claimed station", result);
        if (owners.empty()) {
            result.errors.emplace_back("A station claim must have at least one owner");
        }
        std::unordered_set<EntityId> uniqueOwners;
        for (const auto &owner : owners) {
            requireId(owner, "Station claim owner", result);
            if (!eventTeamIds.contains(owner)) {
                result.errors.emplace_back("Station claim references an unknown event team: " + owner);
            }
            if (!uniqueOwners.insert(owner).second) {
                result.errors.emplace_back("A station claim cannot list a team more than once");
            }
            claimedStationsByTeam[owner].insert(stationId);
        }
        if (!event.sharedStationAccess && owners.size() > 1) {
            result.errors.emplace_back("Multiple teams cannot claim the same station when shared access is disabled");
        }
    }

    for (const auto &[teamId, state] : round.teams) {
        if (!eventTeamIds.contains(teamId)) {
            result.errors.emplace_back("Round state references an unknown event team: " + teamId);
        }
        if (state.currentStationId) {
            requireId(*state.currentStationId, "Team current station", result);
        }
        std::unordered_set<EntityId> taskStations;
        for (const auto &task : state.tasks) {
            requireId(task.stationId, "Event task station", result);
            if (task.assignedContractCount <= 0) {
                result.errors.emplace_back("Event task contract count must be positive");
            }
            if (!taskStations.insert(task.stationId).second) {
                result.errors.emplace_back("A team cannot have duplicate tasks for the same station");
            }
            const auto owners = round.stationClaimOwners.find(task.stationId);
            if (!task.completed && (owners == round.stationClaimOwners.end()
                || std::find(owners->second.begin(), owners->second.end(), teamId) == owners->second.end())) {
                result.errors.emplace_back("Every assigned station task must be claimed by its team");
            }
        }
        const auto team = std::find_if(event.teams.begin(), event.teams.end(), [&](const Team &candidate) {
            return candidate.id == teamId;
        });
        if (!claimLimitRelaxed && team != event.teams.end()
            && claimedStationsByTeam[teamId].size() > static_cast<std::size_t>(team->maxStationsPerRound)) {
            result.errors.emplace_back("A team exceeds its station claim limit for this round");
        }
    }
    return result;
}

ValidationResult validate(const Route &route)
{
    ValidationResult result;
    if (route.startingStationId) {
        requireId(*route.startingStationId, "Route starting station", result);
    }
    for (const auto &stop : route.stops) {
        requireId(stop.stationId, "Route stop station", result);
        if (stop.kind == RouteStopKind::Pickup && stop.assignedContractCount <= 0) {
            result.errors.emplace_back("Route stop contract count must be positive");
        }
    }
    return result;
}

ValidationResult validate(const RoutePlan &plan)
{
    ValidationResult result;
    std::unordered_set<EntityId> shipIds;
    for (const auto &shipRoute : plan.shipRoutes) {
        requireId(shipRoute.shipId, "Route plan ship", result);
        if (!shipIds.insert(shipRoute.shipId).second) {
            result.errors.emplace_back("Route plan ship IDs must be unique");
        }
        const auto routeResult = validate(shipRoute.route);
        result.errors.insert(result.errors.end(), routeResult.errors.begin(), routeResult.errors.end());
    }
    for (const auto &[stationId, count] : plan.unassignedContractsByStation) {
        requireId(stationId, "Unassigned contract station", result);
        if (count < 0) {
            result.errors.emplace_back("Unassigned contract counts must not be negative");
        }
    }
    return result;
}

} // namespace pyro::core
