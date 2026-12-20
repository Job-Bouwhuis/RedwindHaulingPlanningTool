#pragma once

#include "Core/Models/Models.h"

#include <QString>
#include <string>
#include <vector>

namespace pyro::core {

struct ShipPrefab {
    EntityId id;
    std::string name;
    int containerCapacity = 1;
    double travelSpeed100kKmPerSec = 0.0;
    std::string sourceUuid;
    std::string sourceClassName;
};

class ShipPrefabStore final {
public:
    explicit ShipPrefabStore(QString filePath = defaultFilePath());
    [[nodiscard]] std::vector<ShipPrefab> list(std::string *error = nullptr) const;
    [[nodiscard]] bool save(const ShipPrefab &prefab, std::string *error = nullptr) const;
    [[nodiscard]] bool remove(const EntityId &id, std::string *error = nullptr) const;
    [[nodiscard]] static QString defaultFilePath();

private:
    QString filePath_;
};

} // namespace pyro::core
