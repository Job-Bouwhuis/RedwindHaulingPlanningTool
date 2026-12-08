#pragma once

#include "Core/Models/Models.h"
#include "Core/World/DistanceMatrix.h"

#include <vector>

namespace pyro::core {

[[nodiscard]] const std::vector<Station> &pyroStations();
[[nodiscard]] const DistanceMatrix &pyroDistanceMatrix();

} // namespace pyro::core
