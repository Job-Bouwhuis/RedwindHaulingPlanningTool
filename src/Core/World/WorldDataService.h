#pragma once

#include <QObject>
#include <QByteArray>
#include <QString>
#include <QUrl>

#include "Core/World/WorldModel.h"
#include "Core/World/SourceCatalogReader.h"

#include <functional>
#include <optional>

namespace pyro::core {

struct WorldDataSnapshot {
    QString branch;
    QString commit;
    QString retrievedAtUtc;
    QString directory;
};

struct WorldDataUpdateResult {
    bool success = false;
    std::optional<WorldDataSnapshot> snapshot;
    QString message;
};

// Fetches the upstream starmap files into immutable snapshots. A small active
// pointer is replaced atomically only after both files and metadata validate.
class WorldDataService final : public QObject {
public:
    using Completion = std::function<void(WorldDataUpdateResult)>;

    explicit WorldDataService(QObject *parent = nullptr);

    [[nodiscard]] std::optional<WorldDataSnapshot> cachedSnapshot() const;
    [[nodiscard]] std::optional<WorldMapData> cachedWorldMap(QString *error = nullptr) const;
    [[nodiscard]] std::optional<SourceCatalogReadResult> cachedSourceCatalog(QString *error = nullptr) const;
    void checkScheduledUpdate(Completion completion);
    void refresh(Completion completion);

private:
    using NetworkCompletion = std::function<void(QByteArray, QString)>;

    void get(const QUrl &url, NetworkCompletion completion);
    void fetchRepositoryMetadata(Completion completion);
    void fetchSnapshotFiles(QString branch, QString commit, Completion completion);
    void fetchContractCatalog(const WorldDataSnapshot &snapshot,
                              std::function<void(bool, QString)> completion);
    [[nodiscard]] QString cacheRoot() const;
};

} // namespace pyro::core
