#pragma once

#include "Core/World/SourceDataModels.h"

#include <QByteArray>
#include <QStringList>

#include <utility>

namespace pyro::core {

struct SourceCatalogReadResult {
    std::vector<SourceShip> ships;
    std::vector<SourceContract> contracts;
    std::vector<HaulingContractReview> contractReviews;
    QStringList diagnostics;
};

class SourceCatalogReader final {
public:
    [[nodiscard]] static SourceCatalogReadResult read(
        const QByteArray &shipsJson,
        const std::vector<std::pair<QString, QByteArray>> &contractFiles);
};

} // namespace pyro::core
