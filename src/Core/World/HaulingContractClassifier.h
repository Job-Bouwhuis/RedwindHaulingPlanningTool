#pragma once

#include "Core/World/SourceDataModels.h"

namespace pyro::core {

// Conservative source-data screening. Ambiguous and mixed/combat candidates
// remain visible to the UI with reasons instead of being silently treated as
// pure cargo hauling.
[[nodiscard]] HaulingContractReview reviewHaulingContract(const SourceContract &contract);

} // namespace pyro::core
