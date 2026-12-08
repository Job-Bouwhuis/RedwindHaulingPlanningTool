#pragma once

#include "Core/Models/Models.h"

#include <QString>

#include <optional>
#include <string>
#include <vector>

namespace pyro::core {

struct FleetProfileSummary {
    EntityId id;
    std::string name;
    std::size_t shipCount = 0;
};

class FleetProfileStore final {
public:
    explicit FleetProfileStore(QString directoryPath = defaultDirectoryPath());

    [[nodiscard]] bool save(const Fleet &fleet, std::string *error = nullptr) const;
    [[nodiscard]] std::optional<Fleet> load(
        const EntityId &profileId, std::string *error = nullptr) const;
    [[nodiscard]] bool remove(const EntityId &profileId, std::string *error = nullptr) const;
    [[nodiscard]] std::vector<FleetProfileSummary> list(
        std::vector<std::string> *warnings = nullptr, std::string *error = nullptr) const;

    [[nodiscard]] const QString &directoryPath() const noexcept { return directoryPath_; }
    [[nodiscard]] static QString defaultDirectoryPath();

private:
    [[nodiscard]] QString filePathForId(const EntityId &profileId) const;

    QString directoryPath_;
};

} // namespace pyro::core
