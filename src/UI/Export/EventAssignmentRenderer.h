#pragma once

#include "Core/Models/Models.h"
#include "Core/Routing/EventOptimizer.h"

#include <QImage>

namespace pyro::ui {

class EventAssignmentRenderer final {
public:
    // Renders one isolated route map per team into one shareable image.
    [[nodiscard]] QImage render(const pyro::core::Event &event,
                                const pyro::core::EventOptimizationResult &plan) const;
};

} // namespace pyro::ui
