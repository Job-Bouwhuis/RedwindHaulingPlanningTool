#pragma once

#include "Core/Models/Models.h"
#include "Core/Routing/CasualFleetOptimizer.h"

#include <QImage>
#include <QSize>

namespace pyro::ui {

class CasualMapRenderer final {
public:
    [[nodiscard]] QImage render(
        const pyro::core::Fleet &fleet,
        const pyro::core::CasualFleetPlanResult &plan,
        QSize requestedSize = QSize{2400, 1600}) const;
};

} // namespace pyro::ui
