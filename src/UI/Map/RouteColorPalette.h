#pragma once

#include <QColor>

#include <cstddef>

namespace pyro::ui {

inline QColor routeColor(std::size_t index)
{
    // The golden-angle hue step keeps adjacent team routes visually distinct
    // without recycling the small fixed palette after eight teams.
    const int hue = static_cast<int>(index * 137.508) % 360;
    return QColor::fromHsv(hue, 190, 245);
}

} // namespace pyro::ui
