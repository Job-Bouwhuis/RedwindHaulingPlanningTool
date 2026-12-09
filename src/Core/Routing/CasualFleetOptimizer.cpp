#include "Core/Routing/CasualFleetOptimizer.h"

#include "Core/Models/Validation.h"
#include "Core/Routing/InitialRoutingEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <tuple>

namespace pyro::core {
namespace {

struct VehicleDraft {
    const Ship *ship = nullptr;
    EntityId startingStationId;
    std::vector<EntityId> stationSequence;
    std::map<EntityId, int> assignedContracts;
    std::int64_t workload = 0;
    double distanceGm = 0.0;
};

struct WorkStation {
    EntityId stationId;
    int contractCount = 0;
};

std::vector<WorkStation> orderedWorkStations(const ContractSet &contracts)
{
    std::vector<WorkStation> work;
    for (const auto &[stationId, count] : contracts.countsByStation) {
        if (count > 0) {
            work.push_back({stationId, count});
        }
    }
    std::sort(work.begin(), work.end(), [](const auto &left, const auto &right) {
        if (left.contractCount != right.contractCount) {
            return left.contractCount > right.contractCount;
        }
        return left.stationId < right.stationId;
    });
    return work;
}

void addPositiveCountsToUnassigned(const ContractSet &contracts, RoutePlan &plan)
{
    for (const auto &[stationId, count] : contracts.countsByStation) {
        if (count > 0) {
            plan.unassignedContractsByStation[stationId] = count;
        }
    }
}

void updateContractStatistics(CasualFleetPlanResult &result)
{
    result.statistics.assignedContracts = 0;
    for (const auto &shipRoute : result.routePlan.shipRoutes) {
        for (const auto &stop : shipRoute.route.stops) {
            if (stop.kind == RouteStopKind::Pickup) {
                result.statistics.assignedContracts += stop.assignedContractCount;
            }
        }
    }
    result.statistics.unassignedContracts = 0;
    for (const auto &[stationId, count] : result.routePlan.unassignedContractsByStation) {
        (void)stationId;
        result.statistics.unassignedContracts += count;
    }
    result.statistics.totalAvailableContracts = result.statistics.assignedContracts
        + result.statistics.unassignedContracts;
}

CasualFleetPlanResult optimizeCapacityAwareHauls(
    const CasualRoutingRequest &request,
    const DistanceMatrix &distances,
    CasualFleetPlanResult result)
{
    constexpr std::array<int, 7> allowedBoxSizes{1, 2, 4, 8, 16, 24, 32};
    if (std::find(allowedBoxSizes.begin(), allowedBoxSizes.end(), request.maxBoxSizeScu)
            == allowedBoxSizes.end()
        || request.estimatedBoxesPerContract <= 0) {
        result.routePlan.warnings.emplace_back("Cargo capacity settings are invalid");
        updateContractStatistics(result);
        return result;
    }
    const std::int64_t estimatedScuPerContract =
        static_cast<std::int64_t>(request.maxBoxSizeScu)
        * request.estimatedBoxesPerContract;
    const int estimatedSlotsPerContract = static_cast<int>((estimatedScuPerContract + 31) / 32);

    struct Batch {
        std::optional<EntityId> startingStationId;
        std::vector<EntityId> pickupContracts;
        EntityId dropoffStationId;
        double distanceGm = 0.0;
    };
    struct Vehicle {
        const Ship *ship = nullptr;
        std::optional<EntityId> manualStart;
        std::vector<Batch> batches;
        std::int64_t assignedContracts = 0;
    };
    struct BatchChoice {
        Batch batch;
        double marginalDistanceGm = 0.0;
        std::size_t insertionIndex = 0;
        bool newBatch = false;
    };
    struct Choice {
        std::size_t vehicleIndex = 0;
        EntityId pickupStationId;
        BatchChoice batchChoice;
        double pickupBalanceCost = 0.0;
        double distanceBalanceCost = 0.0;
        EntityId shipId;
    };

    std::vector<EntityId> destinations;
    for (const auto &[stationId, count] : request.dropoffAvailability.countsByStation) {
        if (count <= 0) {
            continue;
        }
        if (!distances.containsStationId(stationId)) {
            result.routePlan.warnings.emplace_back(
                "Dropoff station is not defined in the distance matrix: " + stationId);
            continue;
        }
        destinations.push_back(stationId);
    }

    std::vector<Vehicle> vehicles;
    for (const auto &ship : request.fleet.ships) {
        if (ship.containerCapacity < estimatedSlotsPerContract) {
            result.unusedShipIds.push_back(ship.id);
            continue;
        }
        Vehicle vehicle;
        vehicle.ship = &ship;
        const auto manualStart = request.manualStartingStationsByShip.find(ship.id);
        if (manualStart != request.manualStartingStationsByShip.end()) {
            vehicle.manualStart = manualStart->second;
        } else if (!request.chooseStartingStationsAutomatically) {
            continue;
        }
        vehicles.push_back(std::move(vehicle));
    }

    auto calculateBatch = [&](Batch batch) -> std::optional<Batch> {
        if (batch.pickupContracts.empty()) {
            return std::nullopt;
        }
        std::optional<Batch> bestBatch;
        for (const auto &destination : destinations) {
            std::vector<EntityId> sequence;
            if (batch.startingStationId) {
                sequence.push_back(*batch.startingStationId);
            }
            sequence.insert(sequence.end(), batch.pickupContracts.begin(), batch.pickupContracts.end());
            sequence.push_back(destination);
            const auto distance = distances.calculateRouteDistance(sequence);
            if (!distance.isComplete() || !distance.totalGm) {
                continue;
            }
            constexpr double TieTolerance = 1e-9;
            if (!bestBatch || *distance.totalGm < bestBatch->distanceGm - TieTolerance
                || (std::abs(*distance.totalGm - bestBatch->distanceGm) <= TieTolerance
                    && destination < bestBatch->dropoffStationId)) {
                batch.dropoffStationId = destination;
                batch.distanceGm = *distance.totalGm;
                bestBatch = batch;
            }
        }
        return bestBatch;
    };

    std::map<EntityId, int> remainingPickups;
    std::int64_t totalRouteablePickups = 0;
    for (const auto &[stationId, count] : request.contractAvailability.countsByStation) {
        if (count > 0 && distances.containsStationId(stationId)) {
            remainingPickups.emplace(stationId, count);
            totalRouteablePickups += count;
        }
    }

    auto pickupBalanceCost = [&](std::size_t candidateVehicle) {
        // Every contract uses the same configured box estimate, so balancing
        // contract counts also balances estimated boxes transferred.
        const double target = static_cast<double>(totalRouteablePickups)
            / static_cast<double>(vehicles.size());
        double cost = 0.0;
        for (std::size_t index = 0; index < vehicles.size(); ++index) {
            const double assigned = static_cast<double>(vehicles[index].assignedContracts
                + (index == candidateVehicle ? 1 : 0));
            const double difference = assigned - target;
            cost += difference * difference;
        }
        return cost;
    };

    auto distanceBalanceCost = [&](std::size_t candidateVehicle, const BatchChoice &choice) {
        std::vector<double> projected;
        projected.reserve(vehicles.size());
        for (std::size_t index = 0; index < vehicles.size(); ++index) {
            const auto &vehicle = vehicles[index];
            double distance = 0.0;
            for (std::size_t batchIndex = 0; batchIndex < vehicle.batches.size(); ++batchIndex) {
                if (index == candidateVehicle && !choice.newBatch
                    && batchIndex + 1 == vehicle.batches.size()) {
                    distance += choice.batch.distanceGm;
                } else {
                    distance += vehicle.batches[batchIndex].distanceGm;
                }
            }
            if (index == candidateVehicle && choice.newBatch) {
                distance += choice.batch.distanceGm;
            }
            projected.push_back(distance);
        }
        const double totalDistance = std::accumulate(projected.begin(), projected.end(), 0.0);
        const double meanDistance = totalDistance / static_cast<double>(projected.size());
        const double normalization = std::max(1.0, meanDistance * meanDistance);
        double cost = 0.0;
        for (const double distance : projected) {
            const double difference = distance - meanDistance;
            cost += difference * difference / normalization;
        }
        return cost;
    };

    while (!remainingPickups.empty() && !destinations.empty() && !vehicles.empty()) {
        std::optional<Choice> best;
        for (const auto &[pickupStationId, remainingCount] : remainingPickups) {
            (void)remainingCount;
            for (std::size_t vehicleIndex = 0; vehicleIndex < vehicles.size(); ++vehicleIndex) {
                const auto &vehicle = vehicles[vehicleIndex];
                const int contractsPerLoad =
                    vehicle.ship->containerCapacity / estimatedSlotsPerContract;
                const bool canExtendLastBatch = !vehicle.batches.empty()
                    && static_cast<int>(vehicle.batches.back().pickupContracts.size()) < contractsPerLoad;
                const std::size_t insertionCount = canExtendLastBatch
                    ? vehicle.batches.back().pickupContracts.size() + 1 : 1;

                for (std::size_t insertionIndex = 0; insertionIndex < insertionCount; ++insertionIndex) {
                    Batch candidateBatch;
                    double previousBatchDistance = 0.0;
                    const bool newBatch = !canExtendLastBatch;
                    if (newBatch) {
                        if (!vehicle.batches.empty()) {
                            candidateBatch.startingStationId = vehicle.batches.back().dropoffStationId;
                        } else {
                            candidateBatch.startingStationId = vehicle.manualStart;
                        }
                        candidateBatch.pickupContracts.push_back(pickupStationId);
                    } else {
                        candidateBatch = vehicle.batches.back();
                        previousBatchDistance = candidateBatch.distanceGm;
                        candidateBatch.pickupContracts.insert(
                            candidateBatch.pickupContracts.begin()
                                + static_cast<std::ptrdiff_t>(insertionIndex), pickupStationId);
                    }
                    const auto calculated = calculateBatch(std::move(candidateBatch));
                    if (!calculated) {
                        continue;
                    }
                    const double marginalDistance = calculated->distanceGm - previousBatchDistance;
                    const BatchChoice batchChoice{
                        *calculated, marginalDistance, insertionIndex, newBatch};
                    const Choice choice{vehicleIndex, pickupStationId, batchChoice,
                        pickupBalanceCost(vehicleIndex),
                        distanceBalanceCost(vehicleIndex, batchChoice), vehicle.ship->id};
                    constexpr double TieTolerance = 1e-9;
                    const bool betterPickupBalance = !best
                        || choice.pickupBalanceCost < best->pickupBalanceCost - TieTolerance;
                    const bool samePickupBalance = best
                        && std::abs(choice.pickupBalanceCost - best->pickupBalanceCost) <= TieTolerance;
                    const bool betterDistanceBalance = samePickupBalance
                        && choice.distanceBalanceCost < best->distanceBalanceCost - TieTolerance;
                    const bool sameDistanceBalance = samePickupBalance && best
                        && std::abs(choice.distanceBalanceCost - best->distanceBalanceCost) <= TieTolerance;
                    const bool betterFlightCost = sameDistanceBalance
                        && choice.batchChoice.marginalDistanceGm
                            < best->batchChoice.marginalDistanceGm - TieTolerance;
                    const bool sameFlightCost = sameDistanceBalance && best
                        && std::abs(choice.batchChoice.marginalDistanceGm
                                    - best->batchChoice.marginalDistanceGm) <= TieTolerance;
                    if (betterPickupBalance || betterDistanceBalance || betterFlightCost
                        || (sameFlightCost
                            && std::tie(choice.shipId, choice.pickupStationId,
                                        choice.batchChoice.batch.dropoffStationId,
                                        choice.batchChoice.insertionIndex)
                                < std::tie(best->shipId, best->pickupStationId,
                                           best->batchChoice.batch.dropoffStationId,
                                           best->batchChoice.insertionIndex))) {
                        best = choice;
                    }
                }
            }
        }

        if (!best) {
            break;
        }
        auto &vehicle = vehicles[best->vehicleIndex];
        if (best->batchChoice.newBatch) {
            vehicle.batches.push_back(best->batchChoice.batch);
        } else {
            vehicle.batches.back() = best->batchChoice.batch;
        }
        ++vehicle.assignedContracts;
        auto unassigned = result.routePlan.unassignedContractsByStation.find(best->pickupStationId);
        if (unassigned != result.routePlan.unassignedContractsByStation.end()
            && --unassigned->second <= 0) {
            result.routePlan.unassignedContractsByStation.erase(unassigned);
        }
        auto remaining = remainingPickups.find(best->pickupStationId);
        if (remaining != remainingPickups.end() && --remaining->second <= 0) {
            remainingPickups.erase(remaining);
        }
    }

    std::vector<EntityId> usedShipIds;
    for (const auto &vehicle : vehicles) {
        if (vehicle.batches.empty()) {
            continue;
        }
        std::vector<RouteStop> stops;
        for (const auto &batch : vehicle.batches) {
            for (std::size_t index = 0; index < batch.pickupContracts.size();) {
                const auto &stationId = batch.pickupContracts[index];
                std::size_t end = index + 1;
                while (end < batch.pickupContracts.size()
                       && batch.pickupContracts[end] == stationId) {
                    ++end;
                }
                const int count = static_cast<int>(end - index);
                stops.push_back({stationId, count, RouteStopKind::Pickup});
                index = end;
            }
            const int count = static_cast<int>(batch.pickupContracts.size());
            stops.push_back({batch.dropoffStationId, count, RouteStopKind::Dropoff});
        }

        const EntityId startStationId = vehicle.manualStart
            ? *vehicle.manualStart : vehicle.batches.front().pickupContracts.front();
        std::vector<EntityId> sequence{startStationId};
        for (const auto &stop : stops) {
            sequence.push_back(stop.stationId);
        }
        const auto routeDistance = distances.calculateRouteDistance(sequence);
        if (routeDistance.totalGm) {
            result.individualDistancesGm[vehicle.ship->id] = *routeDistance.totalGm;
        }
        result.routePlan.shipRoutes.push_back(
            {vehicle.ship->id, Route{startStationId, std::move(stops)}});
        usedShipIds.push_back(vehicle.ship->id);
    }

    for (const auto &ship : request.fleet.ships) {
        if (std::find(usedShipIds.begin(), usedShipIds.end(), ship.id) == usedShipIds.end()
            && std::find(result.unusedShipIds.begin(), result.unusedShipIds.end(), ship.id)
                == result.unusedShipIds.end()) {
            result.unusedShipIds.push_back(ship.id);
        }
    }
    if (!result.routePlan.unassignedContractsByStation.empty()) {
        if (destinations.empty()) {
            result.routePlan.warnings.emplace_back(
                "Pickup contracts remain unassigned because no dropoff destination is selected");
        } else if (vehicles.empty()) {
            result.routePlan.warnings.emplace_back(
                "Pickup contracts remain unassigned because no selected ship can carry the planned pickup load");
        } else {
            result.routePlan.warnings.emplace_back(
                "Some pickup contracts remain unassigned because a complete distance-supported route was unavailable");
        }
    }

    result.statistics.activeShipCount = usedShipIds.size();
    result.statistics.unusedShipCount = result.unusedShipIds.size();
    updateContractStatistics(result);
    if (result.routePlan.unassignedContractsByStation.empty()
        && result.routePlan.warnings.empty()) {
        double combinedDistance = 0.0;
        for (const auto &[shipId, distance] : result.individualDistancesGm) {
            (void)shipId;
            combinedDistance += distance;
        }
        result.statistics.combinedDistanceGm = combinedDistance;
    }
    return result;
}

} // namespace

CasualFleetPlanResult CasualFleetOptimizer::optimize(
    const CasualRoutingRequest &request, const DistanceMatrix &distances) const
{
    CasualFleetPlanResult result;
    addPositiveCountsToUnassigned(request.contractAvailability, result.routePlan);

    const auto contractValidation = validate(request.contractAvailability);
    if (!contractValidation.isValid()) {
        result.routePlan.warnings = contractValidation.errors;
        updateContractStatistics(result);
        return result;
    }
    for (const auto &[stationId, count] : request.contractAvailability.countsByStation) {
        result.statistics.totalAvailableContracts += count;
        if (count > 0 && !distances.containsStationId(stationId)) {
            result.routePlan.warnings.emplace_back(
                "Contract station is not defined in the distance matrix: " + stationId);
        }
    }

    const auto fleetValidation = validate(request.fleet);
    if (!fleetValidation.isValid()) {
        result.routePlan.warnings.insert(result.routePlan.warnings.end(),
                                         fleetValidation.errors.begin(), fleetValidation.errors.end());
        updateContractStatistics(result);
        return result;
    }
    for (const auto &[shipId, stationId] : request.manualStartingStationsByShip) {
        if (std::none_of(request.fleet.ships.begin(), request.fleet.ships.end(),
                         [&shipId](const Ship &ship) { return ship.id == shipId; })) {
            result.routePlan.warnings.emplace_back("Manual starting station references an unknown ship: "
                                                   + shipId);
        }
        if (!distances.containsStationId(stationId)) {
            result.routePlan.warnings.emplace_back("Manual starting station is not defined: " + stationId);
        }
    }

    const auto dropoffValidation = validate(request.dropoffAvailability);
    if (!dropoffValidation.isValid()) {
        result.routePlan.warnings.insert(result.routePlan.warnings.end(),
                                         dropoffValidation.errors.begin(), dropoffValidation.errors.end());
        updateContractStatistics(result);
        return result;
    }

    if (request.requirePickupDropoffPairs) {
        auto capacityAware = optimizeCapacityAwareHauls(request, distances, std::move(result));
        updateJumpgateSummary(capacityAware.routePlan, distances);
        return capacityAware;
    }

    const auto orderedWork = orderedWorkStations(request.contractAvailability);
    std::vector<WorkStation> routeableWork;
    for (const auto &work : orderedWork) {
        if (distances.containsStationId(work.stationId)) {
            routeableWork.push_back(work);
        }
    }

    if (request.fleet.ships.empty()) {
        if (!result.routePlan.unassignedContractsByStation.empty()) {
            result.routePlan.warnings.emplace_back("No ships are available for the requested work");
        } else {
            result.statistics.combinedDistanceGm = 0.0;
        }
        updateContractStatistics(result);
        return result;
    }

    if (routeableWork.empty()) {
        for (const auto &ship : request.fleet.ships) {
            result.unusedShipIds.push_back(ship.id);
        }
        result.statistics.unusedShipCount = result.unusedShipIds.size();
        if (result.routePlan.unassignedContractsByStation.empty()) {
            result.statistics.combinedDistanceGm = 0.0;
        }
        updateContractStatistics(result);
        return result;
    }

    const std::size_t activeShipCount = std::min(request.fleet.ships.size(), routeableWork.size());
    if (!request.chooseStartingStationsAutomatically) {
        for (std::size_t index = 0; index < activeShipCount; ++index) {
            const auto &ship = request.fleet.ships[index];
            if (request.manualStartingStationsByShip.find(ship.id)
                == request.manualStartingStationsByShip.end()) {
                result.routePlan.warnings.emplace_back(
                    "A manual starting station is required for every participating ship");
                for (const auto &unused : request.fleet.ships) {
                    result.unusedShipIds.push_back(unused.id);
                }
                result.statistics.unusedShipCount = result.unusedShipIds.size();
                updateContractStatistics(result);
                return result;
            }
        }
    }

    std::vector<VehicleDraft> vehicles;
    vehicles.reserve(activeShipCount);
    for (std::size_t index = 0; index < activeShipCount; ++index) {
        const auto &ship = request.fleet.ships[index];
        const auto manualStart = request.manualStartingStationsByShip.find(ship.id);
        if (manualStart != request.manualStartingStationsByShip.end()) {
            if (!distances.containsStationId(manualStart->second)) {
                continue;
            }
            vehicles.push_back({&ship, manualStart->second, {manualStart->second}, {}, 0, 0.0});
        } else if (request.chooseStartingStationsAutomatically) {
            const auto &seed = routeableWork[index];
            VehicleDraft vehicle{&ship, seed.stationId, {seed.stationId}, {}, 0, 0.0};
            vehicle.assignedContracts.emplace(seed.stationId, seed.contractCount);
            vehicle.workload = seed.contractCount;
            result.routePlan.unassignedContractsByStation.erase(seed.stationId);
            vehicles.push_back(std::move(vehicle));
        }
    }

    std::vector<WorkStation> remainingWork;
    for (const auto &work : routeableWork) {
        if (result.routePlan.unassignedContractsByStation.contains(work.stationId)) {
            remainingWork.push_back(work);
        }
    }

    struct InsertionChoice {
        std::size_t vehicleIndex = 0;
        std::size_t position = 0;
        double addedDistanceGm = 0.0;
        std::int64_t currentWorkload = 0;
        EntityId shipId;
    };

    for (const auto &work : remainingWork) {
        std::optional<InsertionChoice> best;
        for (std::size_t vehicleIndex = 0; vehicleIndex < vehicles.size(); ++vehicleIndex) {
            const auto &vehicle = vehicles[vehicleIndex];
            for (std::size_t position = 1; position <= vehicle.stationSequence.size(); ++position) {
                auto candidateSequence = vehicle.stationSequence;
                candidateSequence.insert(candidateSequence.begin() + static_cast<std::ptrdiff_t>(position),
                                         work.stationId);
                const auto candidateDistance = distances.calculateRouteDistance(candidateSequence);
                if (!candidateDistance.isComplete() || !candidateDistance.totalGm) {
                    continue;
                }
                const InsertionChoice choice{
                    vehicleIndex,
                    position,
                    *candidateDistance.totalGm - vehicle.distanceGm,
                    vehicle.workload,
                    vehicle.ship->id,
                };
                constexpr double TieTolerance = 1e-9;
                if (!best || choice.addedDistanceGm < best->addedDistanceGm - TieTolerance
                    || (std::abs(choice.addedDistanceGm - best->addedDistanceGm) <= TieTolerance
                        && (choice.currentWorkload < best->currentWorkload
                            || (choice.currentWorkload == best->currentWorkload
                                && (choice.shipId < best->shipId
                                    || (choice.shipId == best->shipId
                                        && choice.position < best->position)))))) {
                    best = choice;
                }
            }
        }

        if (!best) {
            continue;
        }
        auto &vehicle = vehicles[best->vehicleIndex];
        vehicle.stationSequence.insert(
            vehicle.stationSequence.begin() + static_cast<std::ptrdiff_t>(best->position), work.stationId);
        vehicle.assignedContracts.emplace(work.stationId, work.contractCount);
        vehicle.workload += work.contractCount;
        const auto newDistance = distances.calculateRouteDistance(vehicle.stationSequence);
        if (newDistance.totalGm) {
            vehicle.distanceGm = *newDistance.totalGm;
        }
        result.routePlan.unassignedContractsByStation.erase(work.stationId);
    }

    InitialRoutingEngine routeEngine;
    std::vector<EntityId> participatingShipIds;
    for (const auto &vehicle : vehicles) {
        if (vehicle.assignedContracts.empty()) {
            continue;
        }
        ContractSet assignedWork{vehicle.assignedContracts};
        const auto routeResult = routeEngine.calculateSingleShipRoute(
            {vehicle.startingStationId, assignedWork}, distances);
        result.routePlan.warnings.insert(result.routePlan.warnings.end(),
                                         routeResult.warnings.begin(), routeResult.warnings.end());
        for (const auto &[stationId, count] : routeResult.unassignedContractsByStation) {
            result.routePlan.unassignedContractsByStation[stationId] += count;
        }
        if (!routeResult.route.stops.empty()) {
            result.routePlan.shipRoutes.push_back({vehicle.ship->id, routeResult.route});
            participatingShipIds.push_back(vehicle.ship->id);
            if (routeResult.routeDistanceGm) {
                result.individualDistancesGm[vehicle.ship->id] = *routeResult.routeDistanceGm;
            }
        }
    }

    if (!result.routePlan.unassignedContractsByStation.empty()
        && result.routePlan.warnings.empty()) {
        result.routePlan.warnings.emplace_back(
            "Some contracts remain unassigned because no complete distance-supported route was found");
    }

    for (const auto &ship : request.fleet.ships) {
        if (std::find(participatingShipIds.begin(), participatingShipIds.end(), ship.id)
            == participatingShipIds.end()) {
            result.unusedShipIds.push_back(ship.id);
        }
    }

    result.statistics.activeShipCount = participatingShipIds.size();
    result.statistics.unusedShipCount = result.unusedShipIds.size();
    updateContractStatistics(result);

    if (result.routePlan.unassignedContractsByStation.empty()
        && result.individualDistancesGm.size() == result.routePlan.shipRoutes.size()) {
        double combinedDistance = 0.0;
        for (const auto &[shipId, distance] : result.individualDistancesGm) {
            (void)shipId;
            combinedDistance += distance;
        }
        result.statistics.combinedDistanceGm = combinedDistance;
    }
    updateJumpgateSummary(result.routePlan, distances);
    if (!result.routePlan.distanceComplete) {
        // A partial sum can look like a real fleet total. Hide it when any leg lacks
        // a sourced distance, including a jumpgate transition.
        result.statistics.combinedDistanceGm.reset();
    }
    return result;
}

} // namespace pyro::core
