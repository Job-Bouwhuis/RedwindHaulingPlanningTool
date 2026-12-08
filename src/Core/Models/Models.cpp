#include "Core/Models/Models.h"

#include <algorithm>

namespace pyro::core {

std::int64_t ContractSet::totalCount() const noexcept
{
    std::int64_t total = 0;
    for (const auto &[stationId, count] : countsByStation) {
        (void)stationId;
        total += count;
    }
    return total;
}

bool toggleTaskCompletion(EventRound &round, const EntityId &teamId, std::size_t taskIndex) noexcept
{
    const auto team = round.teams.find(teamId);
    if (team == round.teams.end() || taskIndex >= team->second.tasks.size()) {
        return false;
    }
    auto &state = team->second;
    auto &task = state.tasks[taskIndex];
    task.completed = !task.completed;
    if (task.completed) {
        state.currentStationId = task.stationId;
    } else {
        state.currentStationId.reset();
        for (auto completed = state.tasks.rbegin(); completed != state.tasks.rend(); ++completed) {
            if (completed->completed) {
                state.currentStationId = completed->stationId;
                break;
            }
        }
    }
    const bool hasRemainingTasks = std::any_of(state.tasks.begin(), state.tasks.end(),
        [](const EventTask &candidate) { return !candidate.completed; });
    const bool hasCompletedTasks = std::any_of(state.tasks.begin(), state.tasks.end(),
        [](const EventTask &candidate) { return candidate.completed; });
    state.progress = hasRemainingTasks
        ? (hasCompletedTasks ? TeamProgressState::Working : TeamProgressState::Assigned)
        : (hasCompletedTasks ? TeamProgressState::AvailableForReassignment : TeamProgressState::Waiting);
    return true;
}

} // namespace pyro::core
