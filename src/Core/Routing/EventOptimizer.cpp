#include "Core/Routing/EventOptimizer.h"

#include "Core/Models/Validation.h"
#include "Core/World/WorldModel.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <set>
#include <tuple>

namespace pyro::core {
namespace {

std::map<EntityId, int> calculateUnclaimed(const EventRound &round)
{
    std::map<EntityId, int> remaining = round.contractAvailability.countsByStation;
    for (const auto &[teamId, state] : round.teams) {
        (void)teamId;
        for (const auto &task : state.tasks) {
            auto station = remaining.find(task.stationId);
            if (station == remaining.end()) {
                continue;
            }
            station->second = std::max(0, station->second - task.assignedContractCount);
        }
    }
    for (auto station = remaining.begin(); station != remaining.end();) {
        if (station->second == 0) {
            station = remaining.erase(station);
        } else {
            ++station;
        }
    }
    return remaining;
}

std::vector<EntityId> activeTaskStations(const TeamRoundState &state)
{
    std::vector<EntityId> stations;
    for (const auto &task : state.tasks) {
        if (!task.completed) {
            stations.push_back(task.stationId);
        }
    }
    return stations;
}

std::optional<double> routeDistance(const std::optional<EntityId> &start,
                                    const std::vector<EntityId> &stops,
                                    const DistanceMatrix &distances,
                                    const ContractSet &dropoffs)
{
    if (stops.empty()) return 0.0;
    std::vector<EntityId> destinations;
    for (const auto &[stationId, count] : dropoffs.countsByStation) {
        if (count > 0 && distances.containsStationId(stationId)) destinations.push_back(stationId);
    }
    std::optional<double> best;
    auto calculate = [&](const std::optional<EntityId> &destination) {
        std::vector<EntityId> sequence;
        if (start) sequence.push_back(*start);
        sequence.insert(sequence.end(), stops.begin(), stops.end());
        if (destination) sequence.push_back(*destination);
        const auto result = distances.calculateRouteDistance(sequence);
        if (result.totalGm && (!best || *result.totalGm < *best)) best = result.totalGm;
    };
    if (destinations.empty()) calculate(std::nullopt);
    else for (const auto &destination : destinations) calculate(destination);
    return best;
}

std::size_t routeJumpgateCount(const std::optional<EntityId> &start,
                               const std::vector<EntityId> &stops,
                               const DistanceMatrix &distances,
                               const ContractSet &dropoffs)
{
    std::vector<EntityId> destinations;
    for (const auto &[stationId, count] : dropoffs.countsByStation) {
        if (count > 0 && distances.containsStationId(stationId)) destinations.push_back(stationId);
    }
    std::size_t bestCount = 0;
    std::optional<double> bestDistance;
    auto calculate = [&](const std::optional<EntityId> &destination) {
        std::vector<EntityId> sequence;
        if (start) sequence.push_back(*start);
        sequence.insert(sequence.end(), stops.begin(), stops.end());
        if (destination) sequence.push_back(*destination);
        const auto route = distances.calculateRouteDistance(sequence);
        if (route.totalGm && (!bestDistance || *route.totalGm < *bestDistance)) {
            bestDistance = route.totalGm;
            bestCount = route.jumpgateCount;
        }
    };
    if (destinations.empty()) calculate(std::nullopt);
    else for (const auto &destination : destinations) calculate(destination);
    return bestCount;
}

std::vector<EntityId> improveRouteOrder(std::vector<EntityId> stops,
                                        const std::optional<EntityId> &start,
                                        const DistanceMatrix &distances,
                                        const ContractSet &dropoffs)
{
    constexpr double Tolerance = 1e-9;
    bool improved = true;
    while (improved && stops.size() > 1) {
        improved = false;
        const auto oldCost = routeDistance(start, stops, distances, dropoffs);
        if (!oldCost) return stops;

        for (std::size_t first = 0; first < stops.size() && !improved; ++first) {
            for (std::size_t last = first + 1; last < stops.size(); ++last) {
                auto candidate = stops;
                std::reverse(candidate.begin() + static_cast<std::ptrdiff_t>(first),
                             candidate.begin() + static_cast<std::ptrdiff_t>(last + 1));
                const auto cost = routeDistance(start, candidate, distances, dropoffs);
                if (cost && *cost + Tolerance < *oldCost) {
                    stops = std::move(candidate);
                    improved = true;
                    break;
                }
            }
        }
        if (improved) continue;

        for (std::size_t from = 0; from < stops.size() && !improved; ++from) {
            auto candidate = stops;
            const auto station = candidate[from];
            candidate.erase(candidate.begin() + static_cast<std::ptrdiff_t>(from));
            for (std::size_t to = 0; to <= candidate.size(); ++to) {
                auto inserted = candidate;
                inserted.insert(inserted.begin() + static_cast<std::ptrdiff_t>(to), station);
                const auto cost = routeDistance(start, inserted, distances, dropoffs);
                if (cost && *cost + Tolerance < *oldCost) {
                    stops = std::move(inserted);
                    improved = true;
                    break;
                }
            }
        }
    }
    return stops;
}

std::vector<EventTask> tasksInOrder(const std::vector<EventTask> &tasks,
                                    const std::vector<EntityId> &order)
{
    std::map<EntityId, EventTask> byStation;
    for (const auto &task : tasks) byStation[task.stationId] = task;
    std::vector<EventTask> result;
    result.reserve(tasks.size());
    for (const auto &task : tasks) {
        if (task.completed) result.push_back(task);
    }
    for (const auto &stationId : order) {
        const auto task = byStation.find(stationId);
        if (task != byStation.end() && !task->second.completed) result.push_back(task->second);
    }
    return result;
}

std::vector<EntityId> stationOrder(const std::vector<EventTask> &tasks)
{
    std::vector<EntityId> stations;
    for (const auto &task : tasks) {
        if (!task.completed) stations.push_back(task.stationId);
    }
    return stations;
}

std::optional<EntityId> teamStart(const Team &team, const TeamRoundState &state)
{
    return state.currentStationId ? state.currentStationId : team.startingStationId;
}

const Ship *shipForTeam(const Event &event, const Team &team)
{
    if (team.shipIds.empty()) return nullptr;
    const auto ship = std::find_if(event.ships.begin(), event.ships.end(), [&](const Ship &candidate) {
        return candidate.id == team.shipIds.front();
    });
    return ship == event.ships.end() ? nullptr : &*ship;
}

double estimatedExtraMinutesPerStop(const Team &team)
{
    constexpr double MinutesRemovedPerBoxMonkey = 1.0;
    constexpr double PilotContributionMinutes = 0.5;
    const int boxMonkeys = std::max(0, team.boxMonkeyCount);
    const double pilotContribution = boxMonkeys < 3 ? PilotContributionMinutes : 0.0;
    const double cargoHandlingMinutes = std::max(0.0,
        team.cargoHandlingMinutesPerStop
            - boxMonkeys * MinutesRemovedPerBoxMonkey - pilotContribution);
    return cargoHandlingMinutes + team.stopoverBiasMinutes;
}

std::optional<double> estimatedReturnMinutes(const Event &event,
                                             const Team &team,
                                             const TeamRoundState &state,
                                             const std::vector<EventTask> &tasks,
                                             const DistanceMatrix &distances,
                                             const ContractSet &dropoffs)
{
    const auto activeStops = stationOrder(tasks);
    if (activeStops.empty()) return 0.0;
    const auto *ship = shipForTeam(event, team);
    if (ship == nullptr || ship->travelSpeed100kKmPerSec <= 0.0) return std::nullopt;
    const auto distance = routeDistance(teamStart(team, state), activeStops, distances, dropoffs);
    if (!distance) return std::nullopt;
    const bool hasDropoff = std::any_of(dropoffs.countsByStation.begin(), dropoffs.countsByStation.end(),
        [&](const auto &entry) { return entry.second > 0 && distances.containsStationId(entry.first); });
    const double flightMinutes = *distance / (4.5 * ship->travelSpeed100kKmPerSec);
    const double stopCount = static_cast<double>(activeStops.size() + (hasDropoff ? 1 : 0));
    const auto jumpgates = routeJumpgateCount(teamStart(team, state), activeStops, distances, dropoffs);
    return flightMinutes + estimatedExtraMinutesPerStop(team) * stopCount
        + static_cast<double>(jumpgates) * JumpgateEntryTimeMinutes;
}

std::pair<double, double> assignmentBalanceCost(
    const Event &event,
    const std::vector<const Team *> &activeTeams,
    const std::map<EntityId, std::vector<EventTask>> &assignments,
    const EventRound &round,
    const DistanceMatrix &distances,
    const ContractSet &dropoffs,
    const EventCargoEstimate &cargoEstimate,
    bool useEstimatedMinutes,
    bool includeIdleTeams)
{
    std::vector<double> routeCosts;
    routeCosts.reserve(activeTeams.size());
    double total = 0.0;
    double totalEstimatedScu = 0.0;
    double totalCapacityScu = 0.0;
    struct CargoLoad {
        double estimatedScu = 0.0;
        double capacityScu = 0.0;
    };
    std::vector<CargoLoad> cargoLoads;
    cargoLoads.reserve(activeTeams.size());
    for (const auto *team : activeTeams) {
        const auto tasksPosition = assignments.find(team->id);
        const bool hasTasks = tasksPosition != assignments.end()
            && !stationOrder(tasksPosition->second).empty();
        const auto statePosition = round.teams.find(team->id);
        const TeamRoundState emptyState;
        const auto &state = statePosition == round.teams.end() ? emptyState : statePosition->second;

        const auto *ship = shipForTeam(event, *team);
        const double capacityScu = ship == nullptr
            ? 0.0 : static_cast<double>(ship->totalCapacityScu());
        double estimatedScu = 0.0;
        if (hasTasks && cargoEstimate.maxBoxSizeScu > 0 && cargoEstimate.boxesPerContract > 0) {
            for (const auto &task : tasksPosition->second) {
                if (task.completed) continue;
                estimatedScu += static_cast<double>(task.assignedContractCount)
                    * cargoEstimate.boxesPerContract * cargoEstimate.maxBoxSizeScu;
            }
        }
        cargoLoads.push_back({estimatedScu, capacityScu});
        totalEstimatedScu += estimatedScu;
        totalCapacityScu += capacityScu;

        if (!hasTasks) {
            if (includeIdleTeams) routeCosts.push_back(0.0);
            continue;
        }
        double cost = std::numeric_limits<double>::infinity();
        if (useEstimatedMinutes) {
            const auto estimated = estimatedReturnMinutes(event, *team, state,
                tasksPosition->second, distances, dropoffs);
            if (estimated) cost = *estimated;
        } else {
            const auto distance = routeDistance(teamStart(*team, state),
                stationOrder(tasksPosition->second), distances, dropoffs);
            if (distance) cost = *distance;
        }
        if (!std::isfinite(cost)) {
            return {std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
        }
        routeCosts.push_back(cost);
        total += cost;
    }
    if (routeCosts.empty()) return {0.0, 0.0};
    const double mean = total / static_cast<double>(routeCosts.size());
    double variance = 0.0;
    for (const double cost : routeCosts) {
        const double difference = cost - mean;
        variance += difference * difference;
    }
    const double normalizedTimeVariance = mean > 1e-9
        ? variance / (static_cast<double>(routeCosts.size()) * mean * mean) : variance;

    // Give each team a share of the estimated work proportional to its ship's
    // SCU capacity. This steers high-volume pickup locations toward larger
    // ships while retaining the existing return-time balancing objective.
    double capacityShareError = 0.0;
    double largerShipMismatch = 0.0;
    double overCapacityPenalty = 0.0;
    if (totalEstimatedScu > 0.0 && totalCapacityScu > 0.0) {
        for (const auto &load : cargoLoads) {
            if (load.capacityScu <= 0.0) continue;
            const double assignedShare = load.estimatedScu / totalEstimatedScu;
            const double capacityShare = load.capacityScu / totalCapacityScu;
            const double shareDifference = assignedShare - capacityShare;
            capacityShareError += shareDifference * shareDifference;
            const double overload = std::max(0.0, load.estimatedScu / load.capacityScu - 1.0);
            overCapacityPenalty += overload * overload;
        }
        std::size_t comparablePairs = 0;
        for (std::size_t first = 0; first < cargoLoads.size(); ++first) {
            for (std::size_t second = first + 1; second < cargoLoads.size(); ++second) {
                const auto &left = cargoLoads[first];
                const auto &right = cargoLoads[second];
                if (std::abs(left.capacityScu - right.capacityScu) <= 1e-9) continue;
                ++comparablePairs;
                const bool leftIsLarger = left.capacityScu > right.capacityScu;
                const double largerLoad = leftIsLarger ? left.estimatedScu : right.estimatedScu;
                const double smallerLoad = leftIsLarger ? right.estimatedScu : left.estimatedScu;
                const double inversion = std::max(0.0, smallerLoad - largerLoad) / totalEstimatedScu;
                largerShipMismatch += inversion * inversion;
            }
        }
        if (comparablePairs > 0) {
            largerShipMismatch /= static_cast<double>(comparablePairs);
        }
    }
    constexpr double CapacityShareWeight = 0.75;
    constexpr double LargerShipWorkloadWeight = 1.5;
    constexpr double OverCapacityWeight = 6.0;
    const double combinedBalanceCost = normalizedTimeVariance
        + CapacityShareWeight * capacityShareError
        + LargerShipWorkloadWeight * largerShipMismatch
        + OverCapacityWeight * overCapacityPenalty;
    return {combinedBalanceCost, total};
}

void optimizeFleetAssignments(const Event &event,
                              EventRound &round,
                              const DistanceMatrix &distances,
                              const EventCargoEstimate &cargoEstimate,
                              bool relaxClaimLimits)
{
    std::map<EntityId, std::vector<EventTask>> assignments;
    std::vector<const Team *> activeTeams;
    std::size_t totalAssignedStations = 0;
    for (const auto &team : event.teams) {
        auto &tasks = assignments[team.id];
        const auto state = round.teams.find(team.id);
        if (state != round.teams.end()) tasks = state->second.tasks;
        if (!team.shipIds.empty()) activeTeams.push_back(&team);
        totalAssignedStations += stationOrder(tasks).size();
    }

    auto improveTeam = [&](const Team &team, const std::vector<EventTask> &tasks) {
        const auto state = round.teams.find(team.id);
        const TeamRoundState emptyState;
        const auto &teamState = state == round.teams.end() ? emptyState : state->second;
        const auto ordered = improveRouteOrder(stationOrder(tasks), teamStart(team, teamState),
                                               distances, round.dropoffAvailability);
        return tasksInOrder(tasks, ordered);
    };
    for (const auto *team : activeTeams) assignments[team->id] = improveTeam(*team, assignments[team->id]);

    const bool allSpeedsSpecified = std::all_of(activeTeams.begin(), activeTeams.end(), [&](const Team *team) {
        const auto *ship = shipForTeam(event, *team);
        return ship != nullptr && ship->travelSpeed100kKmPerSec > 0.0;
    });
    const bool includeIdleTeams = totalAssignedStations >= activeTeams.size();

    struct Improvement {
        bool found = false;
        const Team *firstTeam = nullptr;
        const Team *secondTeam = nullptr;
        std::vector<EventTask> firstTasks;
        std::vector<EventTask> secondTasks;
        EntityId firstStation;
        EntityId secondStation;
        double newBalanceCost = std::numeric_limits<double>::infinity();
        double newTotalCost = std::numeric_limits<double>::infinity();
    };

    constexpr double Tolerance = 1e-8;
    bool changed = true;
    while (changed) {
        changed = false;
        Improvement best;
        auto consider = [&](const Team &firstTeam, const Team &secondTeam,
                            std::vector<EventTask> firstTasks,
                            std::vector<EventTask> secondTasks,
                            const EntityId &firstStation,
                            const EntityId &secondStation) {
            auto candidateAssignments = assignments;
            candidateAssignments[firstTeam.id] = firstTasks;
            candidateAssignments[secondTeam.id] = secondTasks;
            const auto candidateCost = assignmentBalanceCost(event, activeTeams, candidateAssignments,
                round, distances, round.dropoffAvailability, cargoEstimate,
                allSpeedsSpecified, includeIdleTeams);
            const auto oldCost = assignmentBalanceCost(event, activeTeams, assignments,
                round, distances, round.dropoffAvailability, cargoEstimate,
                allSpeedsSpecified, includeIdleTeams);
            const bool improves = candidateCost.first + Tolerance < oldCost.first
                || (std::abs(candidateCost.first - oldCost.first) <= Tolerance
                    && candidateCost.second + Tolerance < oldCost.second);
            if (!improves) return;
            bool choose = !best.found
                || candidateCost.first < best.newBalanceCost - Tolerance
                || (std::abs(candidateCost.first - best.newBalanceCost) <= Tolerance
                    && candidateCost.second < best.newTotalCost - Tolerance);
            if (best.found && std::abs(candidateCost.first - best.newBalanceCost) <= Tolerance
                && std::abs(candidateCost.second - best.newTotalCost) <= Tolerance) {
                choose = std::tie(firstTeam.id, secondTeam.id, firstStation, secondStation)
                    < std::tie(best.firstTeam->id, best.secondTeam->id,
                               best.firstStation, best.secondStation);
            }
            if (choose) {
                best = {true, &firstTeam, &secondTeam, std::move(firstTasks),
                        std::move(secondTasks), firstStation, secondStation,
                        candidateCost.first, candidateCost.second};
            }
        };

        const std::size_t minimumStationsPerActiveTeam = totalAssignedStations >= activeTeams.size() ? 1 : 0;
        for (const auto *source : activeTeams) {
            const auto sourceTasks = assignments[source->id];
            const auto sourceStations = stationOrder(sourceTasks);
            if (sourceStations.size() <= minimumStationsPerActiveTeam) continue;
            for (const auto *target : activeTeams) {
                if (source->id == target->id) continue;
                const auto targetTasks = assignments[target->id];
                if (!relaxClaimLimits
                    && targetTasks.size() >= static_cast<std::size_t>(std::max(1, target->maxStationsPerRound))) {
                    continue;
                }
                for (std::size_t stationIndex = 0; stationIndex < sourceTasks.size(); ++stationIndex) {
                    if (sourceTasks[stationIndex].completed) continue;
                    const auto movedTask = sourceTasks[stationIndex];
                    auto reducedSource = sourceTasks;
                    reducedSource.erase(reducedSource.begin() + static_cast<std::ptrdiff_t>(stationIndex));
                    for (std::size_t insertion = 0; insertion <= targetTasks.size(); ++insertion) {
                        auto expandedTarget = targetTasks;
                        expandedTarget.insert(expandedTarget.begin() + static_cast<std::ptrdiff_t>(insertion), movedTask);
                        auto orderedSource = improveTeam(*source, reducedSource);
                        auto orderedTarget = improveTeam(*target, expandedTarget);
                        consider(*source, *target, std::move(orderedSource), std::move(orderedTarget),
                                 movedTask.stationId, {});
                    }
                }
            }
        }

        for (std::size_t firstIndex = 0; firstIndex < activeTeams.size(); ++firstIndex) {
            const auto *firstTeam = activeTeams[firstIndex];
            const auto firstTasks = assignments[firstTeam->id];
            for (std::size_t secondIndex = firstIndex + 1; secondIndex < activeTeams.size(); ++secondIndex) {
                const auto *secondTeam = activeTeams[secondIndex];
                const auto secondTasks = assignments[secondTeam->id];
                for (std::size_t firstStop = 0; firstStop < firstTasks.size(); ++firstStop) {
                    if (firstTasks[firstStop].completed) continue;
                    for (std::size_t secondStop = 0; secondStop < secondTasks.size(); ++secondStop) {
                        if (secondTasks[secondStop].completed) continue;
                        auto swappedFirst = firstTasks;
                        auto swappedSecond = secondTasks;
                        std::swap(swappedFirst[firstStop], swappedSecond[secondStop]);
                        const auto stationA = firstTasks[firstStop].stationId;
                        const auto stationB = secondTasks[secondStop].stationId;
                        consider(*firstTeam, *secondTeam,
                                 improveTeam(*firstTeam, swappedFirst),
                                 improveTeam(*secondTeam, swappedSecond), stationA, stationB);
                    }
                }
            }
        }

        if (best.found) {
            auto replaceOwner = [&](const EntityId &stationId, const EntityId &from, const EntityId &to) {
                auto ownerPosition = round.stationClaimOwners.find(stationId);
                if (ownerPosition != round.stationClaimOwners.end()) {
                    auto &owners = ownerPosition->second;
                    owners.erase(std::remove(owners.begin(), owners.end(), from), owners.end());
                    if (owners.empty()) round.stationClaimOwners.erase(ownerPosition);
                }
                auto &owners = round.stationClaimOwners[stationId];
                if (std::find(owners.begin(), owners.end(), to) == owners.end()) owners.push_back(to);
            };
            if (best.secondStation.empty()) {
                replaceOwner(best.firstStation, best.firstTeam->id, best.secondTeam->id);
            } else {
                replaceOwner(best.firstStation, best.firstTeam->id, best.secondTeam->id);
                replaceOwner(best.secondStation, best.secondTeam->id, best.firstTeam->id);
            }
            assignments[best.firstTeam->id] = std::move(best.firstTasks);
            assignments[best.secondTeam->id] = std::move(best.secondTasks);
            changed = true;
        }
    }

    for (const auto *team : activeTeams) {
        round.teams[team->id].tasks = assignments[team->id];
    }
}

std::optional<double> currentRouteDistance(const Team &team,
                                           const TeamRoundState &state,
                                           const DistanceMatrix &distances,
                                           const ContractSet &dropoffs)
{
    auto start = state.currentStationId ? state.currentStationId : team.startingStationId;
    return routeDistance(start, activeTaskStations(state), distances, dropoffs);
}

} // namespace

EventOptimizationResult EventOptimizer::assignInitial(
    const Event &event, const EventRound &input, const DistanceMatrix &distances,
    EventCargoEstimate cargoEstimate) const
{
    EventOptimizationResult result;
    result.round = input;

    const auto eventValidation = validate(event);
    const auto roundValidation = validate(input, event);
    result.warnings.insert(result.warnings.end(),
                           eventValidation.errors.begin(), eventValidation.errors.end());
    result.warnings.insert(result.warnings.end(),
                           roundValidation.errors.begin(), roundValidation.errors.end());
    if (!result.warnings.empty()) {
        return refresh(event, input, distances, std::move(result.warnings));
    }

    for (const auto &team : event.teams) {
        result.round.teams.try_emplace(team.id);
    }
    auto remaining = calculateUnclaimed(result.round);
    std::map<EntityId, std::vector<const Contract *>> contractsByPickup;
    std::set<EntityId> alreadyAssignedIds;
    for (const auto &contract : result.round.contractAvailability.identifiedContracts)
        contractsByPickup[contract.stationId].push_back(&contract);
    for (const auto &[teamId, state] : result.round.teams) {
        (void)teamId;
        for (const auto &task : state.tasks)
            alreadyAssignedIds.insert(task.contractIds.begin(), task.contractIds.end());
    }
    std::size_t totalClaimCapacity = 0;
    for (const auto &team : event.teams) {
        if (!team.shipIds.empty()) {
            totalClaimCapacity += static_cast<std::size_t>(std::max(1, team.maxStationsPerRound));
        }
    }
    const bool mustRelaxClaimLimit = remaining.size() > totalClaimCapacity;

    struct Choice {
        EntityId teamId;
        EntityId stationId;
        std::size_t insertionIndex = 0;
        double marginalDistanceGm = 0.0;
        std::int64_t workload = 0;
        std::size_t existingStationCount = 0;
    };

    while (!remaining.empty()) {
        std::optional<Choice> best;
        for (const auto &[stationId, contractCount] : remaining) {
            (void)contractCount;
            if (!distances.containsStationId(stationId)) {
                continue;
            }
            const auto owners = result.round.stationClaimOwners.find(stationId);
            for (const auto &team : event.teams) {
                if (team.shipIds.empty()) {
                    continue;
                }
                auto &state = result.round.teams[team.id];
                if (std::any_of(state.tasks.begin(), state.tasks.end(), [&](const EventTask &task) {
                        return task.stationId == stationId;
                    })) {
                    continue;
                }
                std::set<EntityId> activeDropoffs;
                for (const auto &task : state.tasks) {
                    for (const auto &id : task.contractIds) {
                        const auto found = std::find_if(result.round.contractAvailability.identifiedContracts.begin(),
                            result.round.contractAvailability.identifiedContracts.end(),
                            [&](const Contract &contract) { return contract.id == id; });
                        if (found != result.round.contractAvailability.identifiedContracts.end()
                            && !found->dropoffStationId.empty()) activeDropoffs.insert(found->dropoffStationId);
                    }
                }
                const auto stationContracts = contractsByPickup.find(stationId);
                if (stationContracts != contractsByPickup.end()) {
                    for (const auto *contract : stationContracts->second) {
                        if (alreadyAssignedIds.contains(contract->id) || contract->dropoffStationId.empty()) continue;
                        activeDropoffs.insert(contract->dropoffStationId);
                        if (activeDropoffs.size() > 2) break;
                    }
                }
                if (activeDropoffs.size() > 2) continue;
                if (!event.sharedStationAccess && owners != result.round.stationClaimOwners.end()
                    && std::any_of(owners->second.begin(), owners->second.end(),
                                   [&](const EntityId &owner) { return owner != team.id; })) {
                    continue;
                }
                std::size_t teamClaimCount = 0;
                for (const auto &[claimedStation, claimedOwners] : result.round.stationClaimOwners) {
                    (void)claimedStation;
                    if (std::find(claimedOwners.begin(), claimedOwners.end(), team.id)
                        != claimedOwners.end()) {
                        ++teamClaimCount;
                    }
                }
                const std::size_t claimLimit = mustRelaxClaimLimit
                    ? remaining.size()
                    : static_cast<std::size_t>(std::max(1, team.maxStationsPerRound));
                if (teamClaimCount >= claimLimit) {
                    continue;
                }

                const auto oldStops = activeTaskStations(state);
                const auto oldDistance = currentRouteDistance(
                    team, state, distances, result.round.dropoffAvailability);
                if (!oldDistance && !oldStops.empty()) {
                    continue;
                }
                const auto start = state.currentStationId
                    ? state.currentStationId : team.startingStationId;
                for (std::size_t insertionIndex = 0; insertionIndex <= oldStops.size(); ++insertionIndex) {
                    auto newStops = oldStops;
                    newStops.insert(newStops.begin() + static_cast<std::ptrdiff_t>(insertionIndex), stationId);
                    const auto newDistance = routeDistance(
                        start, newStops, distances, result.round.dropoffAvailability);
                    if (!newDistance) {
                        continue;
                    }
                    const double marginal = *newDistance - oldDistance.value_or(0.0);
                    std::int64_t workload = 0;
                    for (const auto &task : state.tasks) {
                        if (!task.completed) {
                            workload += task.assignedContractCount;
                        }
                    }
                    const Choice choice{team.id, stationId, insertionIndex,
                                        marginal, workload, teamClaimCount};
                    constexpr double TieTolerance = 1e-9;
                    bool isBetter = !best;
                    if (best) {
                        if (choice.existingStationCount != best->existingStationCount) {
                            isBetter = choice.existingStationCount < best->existingStationCount;
                        } else if (choice.marginalDistanceGm
                                   < best->marginalDistanceGm - TieTolerance) {
                            isBetter = true;
                        } else if (std::abs(choice.marginalDistanceGm
                                            - best->marginalDistanceGm) <= TieTolerance) {
                            isBetter = std::tie(choice.workload, choice.teamId, choice.stationId,
                                                choice.insertionIndex)
                                < std::tie(best->workload, best->teamId, best->stationId,
                                           best->insertionIndex);
                        }
                    }
                    if (isBetter) {
                        best = choice;
                    }
                }
            }
        }

        if (!best) {
            break;
        }
        auto &state = result.round.teams[best->teamId];
        const auto count = remaining.at(best->stationId);
        auto insertionIndex = best->insertionIndex;
        std::size_t activeIndex = 0;
        auto taskPosition = state.tasks.end();
        for (auto position = state.tasks.begin(); position != state.tasks.end(); ++position) {
            if (position->completed) {
                continue;
            }
            if (activeIndex == insertionIndex) {
                taskPosition = position;
                break;
            }
            ++activeIndex;
        }
        std::vector<EntityId> selectedIds;
        const auto stationContracts = contractsByPickup.find(best->stationId);
        if (stationContracts != contractsByPickup.end()) {
            for (const auto *contract : stationContracts->second) {
                if (alreadyAssignedIds.contains(contract->id)) continue;
                selectedIds.push_back(contract->id);
                alreadyAssignedIds.insert(contract->id);
                if (static_cast<int>(selectedIds.size()) >= count) break;
            }
        }
        state.tasks.insert(taskPosition, EventTask{best->stationId, count, false, std::move(selectedIds)});
        if (state.progress == TeamProgressState::Waiting) {
            state.progress = TeamProgressState::Assigned;
        }
        auto &owners = result.round.stationClaimOwners[best->stationId];
        if (std::find(owners.begin(), owners.end(), best->teamId) == owners.end()) {
            owners.push_back(best->teamId);
        }
        remaining.erase(best->stationId);
    }

    optimizeFleetAssignments(event, result.round, distances, cargoEstimate, mustRelaxClaimLimit);
    result.unclaimedContractsByStation = calculateUnclaimed(result.round);
    if (!result.unclaimedContractsByStation.empty()) {
        result.warnings.emplace_back(
            "Some contracts remain unassigned because of team claim limits, missing starts, or unavailable distances");
    }
    return refresh(event, result.round, distances, std::move(result.warnings));
}

EventOptimizationResult EventOptimizer::reassignAvailableTeam(
    const Event &event,
    const EventRound &input,
    const EntityId &teamId,
    const DistanceMatrix &distances) const
{
    EventOptimizationResult result;
    result.round = input;
    const auto team = std::find_if(event.teams.begin(), event.teams.end(), [&](const Team &candidate) {
        return candidate.id == teamId;
    });
    if (team == event.teams.end()) {
        result.warnings.emplace_back("Cannot reassign an unknown team");
        return refresh(event, input, distances, std::move(result.warnings));
    }
    auto statePosition = result.round.teams.find(teamId);
    if (statePosition == result.round.teams.end()) {
        result.warnings.emplace_back("The team has no round state to reassign");
        return refresh(event, input, distances, std::move(result.warnings));
    }
    auto &state = statePosition->second;
    if (std::any_of(state.tasks.begin(), state.tasks.end(),
                    [](const EventTask &task) { return !task.completed; })) {
        result.warnings.emplace_back("A team can only be reassigned after its current tasks are complete");
        return refresh(event, result.round, distances, std::move(result.warnings));
    }

    for (auto owner = result.round.stationClaimOwners.begin();
         owner != result.round.stationClaimOwners.end();) {
        auto &owners = owner->second;
        owners.erase(std::remove(owners.begin(), owners.end(), teamId), owners.end());
        if (owners.empty()) {
            owner = result.round.stationClaimOwners.erase(owner);
        } else {
            ++owner;
        }
    }

    const auto unclaimed = calculateUnclaimed(result.round);
    std::optional<EntityId> current = state.currentStationId
        ? state.currentStationId : team->startingStationId;
    std::optional<EntityId> bestStation;
    double bestDistance = std::numeric_limits<double>::infinity();
    for (const auto &[stationId, count] : unclaimed) {
        if (count <= 0 || !distances.containsStationId(stationId)
            || (std::find_if(state.tasks.begin(), state.tasks.end(), [&](const EventTask &task) {
                    return task.stationId == stationId;
                }) != state.tasks.end())) {
            continue;
        }
        const auto owners = result.round.stationClaimOwners.find(stationId);
        if (!event.sharedStationAccess && owners != result.round.stationClaimOwners.end()
            && std::any_of(owners->second.begin(), owners->second.end(),
                           [&](const EntityId &owner) { return owner != teamId; })) {
            continue;
        }
        const double distance = current
            ? distances.distanceBetween(*current, stationId).value_or(
                  std::numeric_limits<double>::infinity())
            : 0.0;
        constexpr double TieTolerance = 1e-9;
        if (!bestStation || distance < bestDistance - TieTolerance
            || (std::abs(distance - bestDistance) <= TieTolerance && stationId < *bestStation)) {
            bestStation = stationId;
            bestDistance = distance;
        }
    }

    if (!bestStation) {
        state.progress = TeamProgressState::Completed;
        result.warnings.emplace_back("No unclaimed work is available for this team");
        return refresh(event, result.round, distances, std::move(result.warnings));
    }

    const int count = unclaimed.at(*bestStation);
    state.tasks.push_back({*bestStation, count, false, {}});
    if (!state.currentStationId && current) {
        state.currentStationId = current;
    }
    state.progress = TeamProgressState::Assigned;
    result.round.stationClaimOwners[*bestStation].push_back(teamId);
    return refresh(event, result.round, distances, {});
}

EventOptimizationResult EventOptimizer::refresh(
    const Event &event,
    const EventRound &round,
    const DistanceMatrix &distances,
    std::vector<std::string> warnings) const
{
    EventOptimizationResult result;
    result.round = round;
    result.warnings = std::move(warnings);
    result.unclaimedContractsByStation = calculateUnclaimed(round);
    result.routePlan.unassignedContractsByStation = result.unclaimedContractsByStation;
    result.routePlan.warnings = result.warnings;

    std::map<EntityId, std::vector<const Contract *>> contractsByPickup;
    std::set<EntityId> usedContractIds;
    for (const auto &[teamId, state] : round.teams) {
        (void)teamId;
        for (const auto &task : state.tasks)
            usedContractIds.insert(task.contractIds.begin(), task.contractIds.end());
    }
    for (const auto &contract : round.contractAvailability.identifiedContracts)
        contractsByPickup[contract.stationId].push_back(&contract);
    std::map<EntityId, std::size_t> nextContractByPickup;
    std::map<EntityId, const Contract *> contractsById;
    for (const auto &contract : round.contractAvailability.identifiedContracts)
        contractsById[contract.id] = &contract;

    for (const auto &team : event.teams) {
        if (team.shipIds.empty()) {
            continue;
        }
        const auto statePosition = round.teams.find(team.id);
        if (statePosition == round.teams.end()) {
            continue;
        }
        auto &state = result.round.teams[team.id];
        std::vector<RouteStop> stops;
        std::map<EntityId, int> identifiedAssignedAtPickup;
        for (auto &task : state.tasks) {
            auto &next = nextContractByPickup[task.stationId];
            const auto contracts = contractsByPickup.find(task.stationId);
            while (contracts != contractsByPickup.end()
                   && next < contracts->second.size()
                   && static_cast<int>(task.contractIds.size()) < task.assignedContractCount) {
                const auto *contract = contracts->second[next++];
                if (!usedContractIds.contains(contract->id)) {
                    task.contractIds.push_back(contract->id);
                    usedContractIds.insert(contract->id);
                }
            }
            if (!task.completed) {
                identifiedAssignedAtPickup[task.stationId] += static_cast<int>(task.contractIds.size());
                stops.push_back({task.stationId, task.assignedContractCount,
                                 RouteStopKind::Pickup, task.contractIds});
            }
        }
        if (stops.empty() && state.tasks.empty()) {
            continue;
        }
        std::map<EntityId, std::vector<EntityId>> explicitDropoffs;
        for (const auto &task : state.tasks) {
            for (const auto &contractId : task.contractIds) {
                const auto contract = contractsById.find(contractId);
                if (contract != contractsById.end() && !contract->second->dropoffStationId.empty())
                    explicitDropoffs[contract->second->dropoffStationId].push_back(contractId);
            }
        }
        for (const auto &[stationId, ids] : explicitDropoffs)
            stops.push_back({stationId, static_cast<int>(ids.size()), RouteStopKind::Dropoff, ids});

        const int identifiedCount = std::accumulate(identifiedAssignedAtPickup.begin(),
            identifiedAssignedAtPickup.end(), 0, [](int total, const auto &entry) { return total + entry.second; });
        int anonymousCount = 0;
        for (const auto &task : state.tasks)
            if (!task.completed) anonymousCount += std::max(0, task.assignedContractCount);
        anonymousCount = std::max(0, anonymousCount - identifiedCount);

        std::optional<EntityId> bestDropoff;
        double bestDropoffDistance = std::numeric_limits<double>::infinity();
        if (anonymousCount > 0 && !explicitDropoffs.empty()) {
            // Anonymous cargo shares one of the already selected destinations so the
            // route never carries a third distinct destination at the same time.
            for (const auto &[stationId, ids] : explicitDropoffs) {
                (void)ids;
                std::vector<EntityId> sequence;
                if (state.currentStationId) sequence.push_back(*state.currentStationId);
                else if (team.startingStationId) sequence.push_back(*team.startingStationId);
                for (const auto &stop : stops) sequence.push_back(stop.stationId);
                sequence.push_back(stationId);
                const auto distance = distances.calculateRouteDistance(sequence);
                if (distance.totalGm && *distance.totalGm < bestDropoffDistance) {
                    bestDropoff = stationId;
                    bestDropoffDistance = *distance.totalGm;
                }
            }
        }
        if (anonymousCount > 0 && explicitDropoffs.empty()) for (const auto &[stationId, count] : round.dropoffAvailability.countsByStation) {
            if (count <= 0 || !distances.containsStationId(stationId)
                || explicitDropoffs.contains(stationId)) continue;
            std::vector<EntityId> sequence;
            if (state.currentStationId) sequence.push_back(*state.currentStationId);
            else if (team.startingStationId) sequence.push_back(*team.startingStationId);
            for (const auto &stop : stops) sequence.push_back(stop.stationId);
            sequence.push_back(stationId);
            const auto distance = distances.calculateRouteDistance(sequence);
            if (distance.totalGm && *distance.totalGm < bestDropoffDistance) {
                bestDropoff = stationId;
                bestDropoffDistance = *distance.totalGm;
            }
        }
        if (bestDropoff) stops.push_back({*bestDropoff, anonymousCount, RouteStopKind::Dropoff, {}});
        if (stops.empty()) {
            continue;
        }
        std::optional<EntityId> start = state.currentStationId
            ? state.currentStationId : team.startingStationId;
        if (!start) {
            start = stops.front().stationId;
        }
        const auto distance = distances.calculateRouteDistance([&] {
            std::vector<EntityId> sequence{*start};
            for (const auto &stop : stops) {
                sequence.push_back(stop.stationId);
            }
            return sequence;
        }());
        if (distance.totalGm) {
            result.teamDistancesGm[team.id] = *distance.totalGm;
            if (const auto *ship = shipForTeam(event, team);
                ship != nullptr && ship->travelSpeed100kKmPerSec > 0.0) {
                const double flightMinutes = *distance.totalGm
                    / (4.5 * ship->travelSpeed100kKmPerSec);
                result.teamEstimatedReturnMinutes[team.id] = flightMinutes
                    + estimatedExtraMinutesPerStop(team) * static_cast<double>(stops.size())
                    + static_cast<double>(distance.jumpgateCount) * JumpgateEntryTimeMinutes;
            }
        }
        // The first team vessel represents this team's shared route on the map.
        result.routePlan.shipRoutes.push_back({team.shipIds.front(), Route{start, std::move(stops)}});
    }
    updateJumpgateSummary(result.routePlan, distances);
    result.warnings = result.routePlan.warnings;
    return result;
}

} // namespace pyro::core
