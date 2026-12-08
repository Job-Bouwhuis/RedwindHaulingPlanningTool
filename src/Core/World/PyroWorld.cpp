#include "Core/World/PyroWorld.h"

namespace pyro::core {
namespace {

// Hardcoded from the user-edited pyro-station-layout.json. These coordinates
// are for rendering only and are never used as travel-distance estimates.
const std::vector<Station> stations{
    {"checkmate", "Checkmate", 0.5809784333475916, 0.5145935574474478},
    {"patch-city", "Patch City", 0.6111845100934141, 0.6339363740059516},
    {"gaslight", "Gaslight", 0.5020230355145414, 0.8001539973278647},
    {"rat", "Rat", 0.16533399748322147, 0.6740055714796171},
    {"endgame", "Endgame", 0.9311075573266219, 0.8110289662565249},
    {"orbituary", "Orbituary", 0.290613639541387, 0.3912563793344519},
    {"megumi", "Megumi", 0.8183506361856823, 0.12372728879256778},
    {"starlight", "Starlight", 0.32506204558165547, 0.4391074563447676},
    {"rods", "Rod's", 0.8903890520134228, 0.5935295876833209},
    {"dudley", "Dudley", 0.007165827740492181, 0.7588327565715883},
    {"stanton-gateway", "Stanton Gateway", 0.910746119966443, 0.29990542660949543},
    {"nyx-gateway", "Nyx Gateway", 0.24519802153243847, 0.8175527338895103},
    {"ruin", "Ruin", 0.15437115492170023, 0.13895952763795677},
};

// Hardcoded from the user's Gm grid, rounded to the supplied 0.1 Gm
// precision. The Rod's–Ruin value uses the user's clarification of 106.6 Gm
// in both directions. Keep this table independent of visual map positions.
const std::vector<std::vector<double>> upperTriangleDistancesGm{
    {10.1, 48.3, 53.2, 59.9, 27.9, 65.4, 26.2, 32.5, 77.6, 47.8, 57.7, 76.7},
    {41.2, 56.9, 50.5, 35.4, 73.5, 33.6, 26.9, 78.7, 54.5, 56.1, 85.9},
    {54.9, 56.5, 55.8, 113.8, 54.5, 58.0, 60.6, 95.6, 32.8, 105.0},
    {101.3, 30.1, 99.3, 30.9, 83.8, 29.0, 90.2, 21.1, 56.0},
    {85.6, 108.3, 83.8, 34.5, 115.2, 86.5, 87.7, 136.4},
    {70.5, 1.8, 60.5, 58.5, 60.1, 47.6, 51.9},
    {70.4, 74.0, 128.3, 21.7, 117.1, 78.3},
    {58.7, 59.0, 59.4, 47.3, 53.6},
    {104.9, 52.3, 80.6, 106.6},
    {118.5, 27.8, 78.3},
    {103.4, 82.6},
    {85.5},
    {},
};

} // namespace

const std::vector<Station> &pyroStations()
{
    return stations;
}

const DistanceMatrix &pyroDistanceMatrix()
{
    static const DistanceMatrix matrix = [] {
        std::vector<EntityId> stationIds;
        stationIds.reserve(stations.size());
        for (const auto &station : stations) {
            stationIds.push_back(station.id);
        }

        DistanceMatrix result(std::move(stationIds));
        for (std::size_t from = 0; from < upperTriangleDistancesGm.size(); ++from) {
            for (std::size_t offset = 0; offset < upperTriangleDistancesGm[from].size(); ++offset) {
                result.setDistance(stations[from].id, stations[from + offset + 1].id,
                                   upperTriangleDistancesGm[from][offset]);
            }
        }
        return result;
    }();
    return matrix;
}

} // namespace pyro::core
