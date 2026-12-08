#pragma once

#include "Core/Models/Models.h"

#include <string>
#include <vector>

namespace pyro::core {

struct ValidationResult {
    std::vector<std::string> errors;

    [[nodiscard]] bool isValid() const noexcept { return errors.empty(); }
};

[[nodiscard]] ValidationResult validate(const Station &station);
[[nodiscard]] ValidationResult validate(const Ship &ship);
[[nodiscard]] ValidationResult validate(const Fleet &fleet);
[[nodiscard]] ValidationResult validate(const Contract &contract);
[[nodiscard]] ValidationResult validate(const ContractSet &contracts);
[[nodiscard]] ValidationResult validate(const Team &team);
[[nodiscard]] ValidationResult validate(const Event &event);
[[nodiscard]] ValidationResult validate(const EventRound &round, const Event &event);
[[nodiscard]] ValidationResult validate(const Route &route);
[[nodiscard]] ValidationResult validate(const RoutePlan &plan);

} // namespace pyro::core
