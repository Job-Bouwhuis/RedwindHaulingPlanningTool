#include "Core/World/WorldDataService.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <memory>

namespace pyro::core {
namespace {

constexpr auto RepositoryApi = "https://api.github.com/repos/StarCitizenWiki/scunpacked-data";
constexpr auto RepositoryWeb = "https://github.com/StarCitizenWiki/scunpacked-data";
constexpr auto ParserSchemaVersion = 3;

QString normalizedSystemName(QString name)
{
    name = name.trimmed().toCaseFolded();
    if (name.endsWith(QStringLiteral(" system"))) name.chop(7);
    return name.trimmed();
}

WorldLocationKind locationKind(const QJsonObject &record, bool isJumpgateEndpoint)
{
    if (isJumpgateEndpoint) return WorldLocationKind::JumpPoint;
    const auto type = record.value(QStringLiteral("Type")).toObject();
    const QString typeName = type.value(QStringLiteral("Name")).toString().toCaseFolded();
    const QString classification = type.value(QStringLiteral("Classification")).toString().toCaseFolded();
    const QString navIcon = record.value(QStringLiteral("NavIcon")).toString().toCaseFolded();
    const QString radarTag = record.value(QStringLiteral("RadarContactType")).toObject()
        .value(QStringLiteral("TagName")).toString().toCaseFolded();
    if (typeName.contains(QStringLiteral("planet")) || classification.contains(QStringLiteral("planet")))
        return WorldLocationKind::Planet;
    if (typeName.contains(QStringLiteral("moon")) || classification.contains(QStringLiteral("moon")))
        return WorldLocationKind::Moon;
    if (typeName.contains(QStringLiteral("asteroidbelt"))
        || classification.contains(QStringLiteral("asteroid belt"))) return WorldLocationKind::AsteroidBelt;
    if (typeName.contains(QStringLiteral("landingzone"))
        || classification.contains(QStringLiteral("settlement"))
        || typeName == QStringLiteral("outpost")) return WorldLocationKind::LandingZone;
    if (radarTag == QStringLiteral("spacestation")
        || classification.contains(QStringLiteral("space station"))) return WorldLocationKind::OrbitalStation;
    if (navIcon == QStringLiteral("station")) return WorldLocationKind::SpaceStation;
    if (typeName == QStringLiteral("star")) return WorldLocationKind::Star;
    return WorldLocationKind::Other;
}

bool writeAtomically(const QString &path, const QByteArray &contents, QString *error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    if (file.write(contents) != contents.size()) {
        if (error) *error = file.errorString();
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

QJsonObject readJsonObject(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QJsonParseError error{};
    const auto document = QJsonDocument::fromJson(file.readAll(), &error);
    return error.error == QJsonParseError::NoError && document.isObject()
        ? document.object() : QJsonObject{};
}

bool isCommitHash(const QString &value)
{
    if (value.size() != 40 && value.size() != 64) return false;
    return std::all_of(value.cbegin(), value.cend(), [](QChar character) {
        const ushort code = character.unicode();
        return (code >= '0' && code <= '9') || (code >= 'a' && code <= 'f');
    });
}

const std::map<QString, std::string> &legacyPyroIdsByUuid()
{
    static const std::map<QString, std::string> ids{
        {"07463f54-4ecd-4323-8a28-fb65b8a4ebca", "checkmate"},
        {"430316d5-f330-4e6c-93b8-823a062689db", "patch-city"},
        {"beaadc7f-9f3c-4a2d-8dd6-f56d57de1c60", "gaslight"},
        {"5e241629-e58f-4c15-b938-acc2cc287cd4", "rat"},
        {"b6771617-3965-4663-bb53-5f595ab1c761", "endgame"},
        {"28e220ba-ba74-42eb-bae5-382475eba65d", "orbituary"},
        {"82a8afd8-cd0a-4f5b-b448-35fa1214684e", "megumi"},
        {"a8b1ec44-6287-4687-9a56-476663db591a", "starlight"},
        {"1711f3cc-59ef-4b08-a762-19d8691ae268", "rods"},
        {"a88ae72e-15e9-43da-8a20-c14cc851d2da", "dudley"},
        {"a1b8a311-6465-45dc-873d-e8d06d4372df", "stanton-gateway"},
        {"2cc61d92-b7bc-4533-9b97-6a32482a28f1", "nyx-gateway"},
        {"1c585a2e-73c4-4bc5-8922-e0b434b8c8ea", "ruin"},
    };
    return ids;
}

std::string appLocationId(const QString &uuid)
{
    const auto legacy = legacyPyroIdsByUuid().find(uuid);
    return legacy == legacyPyroIdsByUuid().end() ? uuid.toStdString() : legacy->second;
}

QJsonArray starmapRecords(const QJsonDocument &document)
{
    if (document.isArray()) return document.array();
    if (!document.isObject()) return {};

    // Repository snapshots have appeared as UUID-keyed objects as well as
    // arrays. Normalize both layouts to records without changing source data.
    QJsonArray records;
    const auto indexedRecords = document.object();
    for (auto it = indexedRecords.begin(); it != indexedRecords.end(); ++it) {
        if (!it.value().isObject()) continue;
        auto record = it.value().toObject();
        if (record.value(QStringLiteral("UUID")).toString().isEmpty()) {
            record.insert(QStringLiteral("UUID"), it.key());
        }
        records.append(record);
    }
    return records;
}

} // namespace

WorldDataService::WorldDataService(QObject *parent)
    : QObject(parent)
{
}

QString WorldDataService::cacheRoot() const
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .filePath(QStringLiteral("world-data"));
}

std::optional<WorldDataSnapshot> WorldDataService::cachedSnapshot() const
{
    const auto active = readJsonObject(QDir(cacheRoot()).filePath(QStringLiteral("active.json")));
    const QString snapshotName = active.value(QStringLiteral("snapshot")).toString();
    if (snapshotName.isEmpty() || snapshotName.contains('/') || snapshotName.contains("..")) {
        return std::nullopt;
    }
    const QString directory = QDir(cacheRoot()).filePath(snapshotName);
    const auto metadata = readJsonObject(QDir(directory).filePath(QStringLiteral("metadata.json")));
    if (metadata.isEmpty()
        || !QFile::exists(QDir(directory).filePath(QStringLiteral("starmap.json")))
        || !QFile::exists(QDir(directory).filePath(QStringLiteral("starmap_positions.json")))) {
        return std::nullopt;
    }
    return WorldDataSnapshot{
        metadata.value(QStringLiteral("branch")).toString(),
        metadata.value(QStringLiteral("commit")).toString(),
        metadata.value(QStringLiteral("retrievedAtUtc")).toString(),
        directory};
}

std::optional<WorldMapData> WorldDataService::cachedWorldMap(QString *error) const
{
    const auto snapshot = cachedSnapshot();
    if (!snapshot) {
        if (error) *error = tr("No valid cached upstream snapshot is available.");
        return std::nullopt;
    }

    QFile starmapFile(QDir(snapshot->directory).filePath(QStringLiteral("starmap.json")));
    QFile positionsFile(QDir(snapshot->directory).filePath(QStringLiteral("starmap_positions.json")));
    if (!starmapFile.open(QIODevice::ReadOnly) || !positionsFile.open(QIODevice::ReadOnly)) {
        if (error) *error = tr("Could not read the cached starmap files.");
        return std::nullopt;
    }
    QJsonParseError starmapError{};
    QJsonParseError positionsError{};
    const auto starmapDocument = QJsonDocument::fromJson(starmapFile.readAll(), &starmapError);
    const auto positionsDocument = QJsonDocument::fromJson(positionsFile.readAll(), &positionsError);
    if (starmapError.error != QJsonParseError::NoError
        || positionsError.error != QJsonParseError::NoError || !positionsDocument.isObject()) {
        if (error) *error = tr("The cached starmap snapshot no longer matches the expected file structure.");
        return std::nullopt;
    }

    const auto records = starmapRecords(starmapDocument);
    const auto positions = positionsDocument.object();
    const auto entities = positions.value(QStringLiteral("entities")).toArray();
    const auto connections = positions.value(QStringLiteral("connections")).toArray();
    if (records.isEmpty() || entities.isEmpty()) {
        if (error) *error = tr("The cached starmap does not contain location records.");
        return std::nullopt;
    }

    std::map<QString, QJsonObject> recordsByUuid;
    std::set<QString> positionSystemNames;
    for (const auto &value : records) {
        const auto record = value.toObject();
        const QString uuid = record.value(QStringLiteral("UUID")).toString();
        if (!uuid.isEmpty()) recordsByUuid.emplace(uuid, record);
    }
    for (const auto &value : entities) {
        const QString systemName = value.toObject().value(QStringLiteral("system")).toString();
        if (!systemName.isEmpty()) positionSystemNames.insert(normalizedSystemName(systemName));
    }

    WorldMapData world;
    const auto metadata = readJsonObject(QDir(snapshot->directory).filePath(QStringLiteral("metadata.json")));
    world.source.repositoryUrl = metadata.value(QStringLiteral("repositoryUrl")).toString().toStdString();
    world.source.branch = snapshot->branch.toStdString();
    world.source.commit = snapshot->commit.toStdString();
    world.source.retrievedAtUtc = snapshot->retrievedAtUtc.toStdString();
    world.source.parserSchemaVersion = ParserSchemaVersion;

    std::map<QString, EntityId> systemIdByName;
    for (const auto &[uuid, record] : recordsByUuid) {
        const auto type = record.value(QStringLiteral("Type")).toObject();
        const QString typeName = type.value(QStringLiteral("Name")).toString();
        const QString classification = type.value(QStringLiteral("Classification")).toString();
        const QString normalizedName = normalizedSystemName(record.value(QStringLiteral("Name")).toString());
        const bool recognizedSystemType = typeName.compare(QStringLiteral("SolarSystem"), Qt::CaseInsensitive) == 0
            || classification.compare(QStringLiteral("Solar System"), Qt::CaseInsensitive) == 0;
        if (!recognizedSystemType
            || !positionSystemNames.contains(normalizedName)) continue;

        const std::string appId = uuid.toStdString();
        const QString displayName = record.value(QStringLiteral("Name")).toString();
        world.systems.push_back({appId, appId, displayName.toStdString()});
        systemIdByName.emplace(normalizedName, appId);
    }
    if (world.systems.empty()) {
        if (error) *error = tr("No upstream systems could be matched to the positions file.");
        return std::nullopt;
    }

    std::set<QString> jumpgateEndpointUuids;
    for (const auto &value : connections) {
        const auto connection = value.toObject();
        const auto entry = connection.value(QStringLiteral("entry_uuid")).toString();
        const auto exit = connection.value(QStringLiteral("exit_uuid")).toString();
        if (!entry.isEmpty()) jumpgateEndpointUuids.insert(entry);
        if (!exit.isEmpty()) jumpgateEndpointUuids.insert(exit);
    }

    std::map<EntityId, EntityId> importedLocationSystems;
    std::map<QString, QString> systemNameForUuid;
    for (const auto &value : entities) {
        const auto entity = value.toObject();
        const auto uuid = entity.value(QStringLiteral("uuid")).toString();
        const auto name = normalizedSystemName(entity.value(QStringLiteral("system")).toString());
        if (!uuid.isEmpty() && !name.isEmpty()) systemNameForUuid[uuid] = name;
    }
    std::map<QString, QString> sourceParentByUuid;
    for (const auto &[uuid, record] : recordsByUuid) {
        const auto parent = record.value(QStringLiteral("ParentUUID")).toString();
        if (!parent.isEmpty()) sourceParentByUuid[uuid] = parent;
    }
    auto systemForUuid = [&](const QString &uuid) -> QString {
        auto positioned = systemNameForUuid.find(uuid);
        if (positioned != systemNameForUuid.end()) return positioned->second;
        QString current = uuid;
        std::set<QString> visited;
        while (!current.isEmpty() && visited.insert(current).second) {
            const auto record = recordsByUuid.find(current);
            if (record == recordsByUuid.end()) break;
            const auto name = normalizedSystemName(record->second.value(QStringLiteral("Name")).toString());
            if (systemIdByName.contains(name)) return name;
            const auto parent = sourceParentByUuid.find(current);
            if (parent == sourceParentByUuid.end()) break;
            current = parent->second;
        }
        return {};
    };
    std::set<QString> positionedUuids;
    for (const auto &value : entities) positionedUuids.insert(value.toObject().value(QStringLiteral("uuid")).toString());
    for (const auto &[uuid, record] : recordsByUuid) {
        if (systemIdByName.contains(normalizedSystemName(record.value(QStringLiteral("Name")).toString()))) continue;
        if (positionedUuids.contains(uuid)) continue;
        const QString systemName = systemForUuid(uuid);
        const auto system = systemIdByName.find(systemName);
        if (system == systemIdByName.end()) {
            world.importWarnings.emplace_back("Unpositioned starmap record has no resolvable system: " + uuid.toStdString());
            continue;
        }
        const auto appId = appLocationId(uuid);
        WorldLocation location{appId, uuid.toStdString(), record.value(QStringLiteral("Name")).toString().toStdString(),
            system->second, std::nullopt, locationKind(record, false), std::nullopt, std::nullopt, std::nullopt};
        world.locations.push_back(std::move(location));
        importedLocationSystems[appId] = system->second;
    }
    std::map<QString, EntityId> appIdsBySourceUuid;
    for (const auto &[uuid, record] : recordsByUuid) {
        (void)record;
        appIdsBySourceUuid[uuid] = appLocationId(uuid);
    }
    std::map<EntityId, std::optional<EntityId>> pendingParents;
    std::map<EntityId, const WorldSystem *> unusedSystemIndex;
    (void)unusedSystemIndex;
    for (const auto &value : entities) {
        const auto entity = value.toObject();
        const QString uuid = entity.value(QStringLiteral("uuid")).toString();
        const QString rawSystemName = normalizedSystemName(entity.value(QStringLiteral("system")).toString());
        const auto system = systemIdByName.find(rawSystemName);
        const auto starmapRecord = recordsByUuid.find(uuid);
        if (uuid.isEmpty() || system == systemIdByName.end() || starmapRecord == recordsByUuid.end()) {
            world.importWarnings.emplace_back("Skipped an entity without a matching system or starmap UUID");
            continue;
        }
        if (importedLocationSystems.contains(uuid.toStdString())) {
            world.importWarnings.emplace_back("Skipped a duplicate position UUID: " + uuid.toStdString());
            continue;
        }

        const auto parentUuid = entity.value(QStringLiteral("parent_uuid")).toString();
        const auto name = starmapRecord->second.value(QStringLiteral("Name")).toString();
        WorldLocation location;
        location.id = appLocationId(uuid);
        location.sourceUuid = uuid.toStdString();
        location.name = name.toStdString();
        location.systemId = system->second;
        location.kind = locationKind(starmapRecord->second, jumpgateEndpointUuids.contains(uuid));
        const auto x = entity.value(QStringLiteral("x"));
        const auto y = entity.value(QStringLiteral("y"));
        const auto z = entity.value(QStringLiteral("z"));
        if (x.isDouble() && y.isDouble() && z.isDouble()) {
            location.sourcePosition = SourcePosition{{x.toDouble(), y.toDouble(), z.toDouble()}, std::nullopt};
        } else {
            world.importWarnings.emplace_back("Location has no complete XYZ position: " + uuid.toStdString());
        }
        if (!parentUuid.isEmpty()) {
            const auto parentId = appIdsBySourceUuid.find(parentUuid);
            if (parentId != appIdsBySourceUuid.end()) pendingParents.emplace(location.id, parentId->second);
        }
        importedLocationSystems.emplace(location.id, location.systemId);
        world.locations.push_back(std::move(location));
    }

    std::map<EntityId, std::size_t> locationIndexById;
    for (std::size_t index = 0; index < world.locations.size(); ++index) {
        locationIndexById.emplace(world.locations[index].id, index);
    }
    for (auto &location : world.locations) {
        if (location.parentLocationId) continue;
        const auto sourceParent = sourceParentByUuid.find(QString::fromStdString(location.sourceUuid));
        if (sourceParent == sourceParentByUuid.end()) continue;
        const auto parentId = appIdsBySourceUuid.find(sourceParent->second);
        if (parentId != appIdsBySourceUuid.end()) location.parentLocationId = parentId->second;
    }
    for (const auto &[locationId, parentId] : pendingParents) {
        if (!parentId) continue;
        const auto parent = locationIndexById.find(*parentId);
        const auto child = locationIndexById.find(locationId);
        if (parent != locationIndexById.end() && child != locationIndexById.end()
            && world.locations[parent->second].systemId == world.locations[child->second].systemId) {
            world.locations[child->second].parentLocationId = *parentId;
        }
    }

    std::set<EntityId> connectionIds;
    std::size_t connectionIndex = 0;
    for (const auto &value : connections) {
        const auto connection = value.toObject();
        const QString entrySourceUuid = connection.value(QStringLiteral("entry_uuid")).toString();
        const QString exitSourceUuid = connection.value(QStringLiteral("exit_uuid")).toString();
        const EntityId entryUuid = appLocationId(entrySourceUuid);
        const EntityId exitUuid = appLocationId(exitSourceUuid);
        const auto entry = importedLocationSystems.find(entryUuid);
        const auto exit = importedLocationSystems.find(exitUuid);
        if (entry == importedLocationSystems.end() || exit == importedLocationSystems.end()
            || entry->second == exit->second) {
            world.importWarnings.emplace_back("Skipped a jump connection with unresolved endpoint UUIDs");
            ++connectionIndex;
            continue;
        }
        const QString entrySystemName = normalizedSystemName(
            connection.value(QStringLiteral("entry_system")).toString());
        const QString exitSystemName = normalizedSystemName(
            connection.value(QStringLiteral("exit_system")).toString());
        const auto declaredEntrySystem = systemIdByName.find(entrySystemName);
        const auto declaredExitSystem = systemIdByName.find(exitSystemName);
        if ((!entrySystemName.isEmpty() && (declaredEntrySystem == systemIdByName.end()
                || declaredEntrySystem->second != entry->second))
            || (!exitSystemName.isEmpty() && (declaredExitSystem == systemIdByName.end()
                || declaredExitSystem->second != exit->second))) {
            world.importWarnings.emplace_back("Skipped a jump connection whose declared systems do not match its endpoint UUIDs");
            ++connectionIndex;
            continue;
        }
        const EntityId id = "source-jumpgate:" + entryUuid + ":" + exitUuid;
        if (connectionIds.insert(id).second) {
            world.jumpgates.push_back({id, entry->second, exit->second, entryUuid, exitUuid,
                std::nullopt, true, "starmap_positions.json connections[" + std::to_string(connectionIndex) + "]"});
        }
        ++connectionIndex;
    }

    const auto validation = validateWorldMap(world);
    if (!validation.isValid()) {
        if (error) *error = tr("Imported world data failed validation: %1")
            .arg(QString::fromStdString(validation.errors.front()));
        return std::nullopt;
    }
    return world;
}

std::optional<SourceCatalogReadResult> WorldDataService::cachedSourceCatalog(QString *error) const
{
    const auto snapshot = cachedSnapshot();
    if (!snapshot) {
        if (error) *error = tr("No valid cached upstream snapshot is available.");
        return std::nullopt;
    }
    const auto activeCatalog = readJsonObject(QDir(cacheRoot()).filePath(QStringLiteral("active-catalog.json")));
    const QString catalogCommit = activeCatalog.value(QStringLiteral("commit")).toString(snapshot->commit);
    QString catalogSnapshot = QDir(cacheRoot()).filePath(QStringLiteral("snapshot-%1").arg(catalogCommit));
    if (!QFile::exists(QDir(catalogSnapshot).filePath(QStringLiteral("ships.json"))))
        catalogSnapshot = snapshot->directory;
    QFile shipsFile(QDir(catalogSnapshot).filePath(QStringLiteral("ships.json")));
    QByteArray shipsBytes;
    if (shipsFile.open(QIODevice::ReadOnly)) shipsBytes = shipsFile.readAll();
    else if (error) *error = tr("The cached snapshot does not contain ships.json yet.");

    std::vector<std::pair<QString, QByteArray>> contractFiles;
    const QString contractsPath = QDir(cacheRoot()).filePath(
        QStringLiteral("catalogs/%1/contracts").arg(catalogCommit));
    QDirIterator files(contractsPath, {QStringLiteral("*.json")}, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const QString path = files.next();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            if (error) *error = tr("Could not read cached contract file %1.").arg(path);
            continue;
        }
        contractFiles.emplace_back(QDir(contractsPath).relativeFilePath(path), file.readAll());
    }
    if (shipsBytes.isEmpty() && contractFiles.empty()) return std::nullopt;
    return SourceCatalogReader::read(shipsBytes, contractFiles);
}

void WorldDataService::checkScheduledUpdate(Completion completion)
{
    const auto cached = cachedSnapshot();
    if (!cached) {
        refresh(std::move(completion));
        return;
    }
    const auto lastUpdate = QDateTime::fromString(cached->retrievedAtUtc, Qt::ISODateWithMs);
    const auto activeCatalog = readJsonObject(QDir(cacheRoot()).filePath(QStringLiteral("active-catalog.json")));
    const QString catalogCommit = activeCatalog.value(QStringLiteral("commit")).toString();
    const QString catalogDirectory = QDir(cacheRoot()).filePath(
        QStringLiteral("catalogs/%1/contracts").arg(catalogCommit));
    const bool missingCatalog = catalogCommit.isEmpty() || catalogCommit != cached->commit
        || QDir(catalogDirectory).entryList({QStringLiteral("*.json")}, QDir::Files).isEmpty();
    const bool missingShipCatalog = !QFile::exists(
        QDir(cached->directory).filePath(QStringLiteral("ships.json")));
    if (missingShipCatalog || missingCatalog || !lastUpdate.isValid()
        || lastUpdate.addMonths(3) <= QDateTime::currentDateTimeUtc()) {
        refresh(std::move(completion));
        return;
    }
    if (completion) {
        completion({true, cached, tr("Using cached game data from %1 (revision %2).")
            .arg(cached->retrievedAtUtc, cached->commit.left(10))});
    }
}

void WorldDataService::refresh(Completion completion)
{
    fetchRepositoryMetadata(std::move(completion));
}

void WorldDataService::get(const QUrl &url, NetworkCompletion completion)
{
    static QNetworkAccessManager manager;
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RedwindContractPlanner/1.0"));
    request.setRawHeader("Accept", "application/vnd.github+json");
    auto *reply = manager.get(request);
    QTimer::singleShot(30000, reply, [reply] {
        if (reply->isRunning()) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, completion = std::move(completion)]() mutable {
        const QByteArray body = reply->readAll();
        QString error;
        if (reply->error() != QNetworkReply::NoError) error = reply->errorString();
        else if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() >= 400) {
            error = QStringLiteral("GitHub returned HTTP %1")
                .arg(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
        }
        reply->deleteLater();
        completion(body, error);
    });
}

void WorldDataService::fetchRepositoryMetadata(Completion completion)
{
    get(QUrl(QString::fromLatin1(RepositoryApi)), [this, completion = std::move(completion)]
        (QByteArray body, QString error) mutable {
        if (!error.isEmpty()) {
            const auto cached = cachedSnapshot();
            completion({false, cached, tr("Could not check GitHub for game data: %1. %2")
                .arg(error, cached ? tr("The previous cached snapshot is still available.")
                                   : tr("No cached snapshot is available yet."))});
            return;
        }
        QJsonParseError parseError{};
        const auto repository = QJsonDocument::fromJson(body, &parseError).object();
        const QString branch = repository.value(QStringLiteral("default_branch")).toString();
        if (parseError.error != QJsonParseError::NoError || branch.isEmpty()) {
            completion({false, cachedSnapshot(), tr("GitHub repository metadata was not in the expected format.")});
            return;
        }
        const QUrl commitUrl(QStringLiteral("%1/commits/%2").arg(
            QString::fromLatin1(RepositoryApi), QString::fromUtf8(QUrl::toPercentEncoding(branch))));
        get(commitUrl, [this, branch, completion = std::move(completion)]
            (QByteArray commitBody, QString commitError) mutable {
            if (!commitError.isEmpty()) {
                completion({false, cachedSnapshot(), tr("Could not read the upstream revision: %1").arg(commitError)});
                return;
            }
            QJsonParseError commitParseError{};
            const auto commitObject = QJsonDocument::fromJson(commitBody, &commitParseError).object();
            const QString commit = commitObject.value(QStringLiteral("sha")).toString();
            if (commitParseError.error != QJsonParseError::NoError || !isCommitHash(commit)) {
                completion({false, cachedSnapshot(), tr("GitHub did not provide a valid source revision.")});
                return;
            }
            fetchSnapshotFiles(branch, commit, std::move(completion));
        });
    });
}

void WorldDataService::fetchSnapshotFiles(QString branch, QString commit, Completion completion)
{
    const QString root = cacheRoot();
    QDir().mkpath(root);
    const QString stagingName = QStringLiteral("staging-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    const QString stagingDirectory = QDir(root).filePath(stagingName);
    if (!QDir().mkpath(stagingDirectory)) {
        completion({false, cachedSnapshot(), tr("Could not create a staging folder for the game data cache.")});
        return;
    }

    struct DownloadState {
        int remaining = 3;
        QString branch;
        QString commit;
        QString stagingDirectory;
        QString cacheRoot;
        QStringList errors;
        Completion completion;
    };
    auto state = std::make_shared<DownloadState>();
    state->branch = std::move(branch);
    state->commit = std::move(commit);
    state->stagingDirectory = stagingDirectory;
    state->cacheRoot = root;
    state->completion = std::move(completion);

    const auto finishFile = [this, state](const QString &fileName, QByteArray body, QString error) {
        if (error.isEmpty()) {
            QString writeError;
            if (!writeAtomically(QDir(state->stagingDirectory).filePath(fileName), body, &writeError)) {
                error = tr("Could not save %1: %2").arg(fileName, writeError);
            } else if (fileName == QStringLiteral("starmap.json")) {
                QJsonParseError jsonError{};
                const auto document = QJsonDocument::fromJson(body, &jsonError);
                const auto records = starmapRecords(document);
                const bool hasLocationRecord = std::any_of(records.cbegin(), records.cend(), [](const QJsonValue &value) {
                    const auto record = value.toObject();
                    return record.value(QStringLiteral("UUID")).isString()
                        && record.value(QStringLiteral("Name")).isString()
                        && record.value(QStringLiteral("Type")).isObject();
                });
                if (jsonError.error != QJsonParseError::NoError
                    || records.isEmpty() || !hasLocationRecord) {
                    error = tr("The upstream starmap did not pass structural validation.");
                }
            } else if (fileName == QStringLiteral("starmap_positions.json")) {
                QJsonParseError jsonError{};
                const auto document = QJsonDocument::fromJson(body, &jsonError);
                const auto positions = document.object();
                if (jsonError.error != QJsonParseError::NoError || !document.isObject()
                    || !positions.value(QStringLiteral("entities")).isArray()
                    || !positions.value(QStringLiteral("connections")).isArray()
                    || positions.value(QStringLiteral("entities")).toArray().isEmpty()) {
                    error = tr("The upstream positions file is missing its entities or connections arrays.");
                }
            } else {
                QJsonParseError jsonError{};
                const auto document = QJsonDocument::fromJson(body, &jsonError);
                if (jsonError.error != QJsonParseError::NoError
                    || starmapRecords(document).isEmpty()) {
                    error = tr("The upstream ships catalog did not contain valid records.");
                }
            }
        }
        if (!error.isEmpty()) state->errors.push_back(error);
        if (--state->remaining != 0) return;

        if (!state->errors.isEmpty()) {
            QDir(state->stagingDirectory).removeRecursively();
            const auto cached = cachedSnapshot();
            state->completion({false, cached, tr("Game data update failed: %1. %2")
                .arg(state->errors.join(QStringLiteral("; ")),
                     cached ? tr("The previous snapshot was kept.") : tr("No cache was replaced."))});
            return;
        }

        const QString retrievedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
        QJsonObject metadata{
            {QStringLiteral("repositoryUrl"), QString::fromLatin1(RepositoryWeb)},
            {QStringLiteral("branch"), state->branch},
            {QStringLiteral("commit"), state->commit},
            {QStringLiteral("retrievedAtUtc"), retrievedAt},
            {QStringLiteral("parserSchemaVersion"), ParserSchemaVersion}};
        QString writeError;
        if (!writeAtomically(QDir(state->stagingDirectory).filePath(QStringLiteral("metadata.json")),
                             QJsonDocument(metadata).toJson(QJsonDocument::Indented), &writeError)) {
            QDir(state->stagingDirectory).removeRecursively();
            state->completion({false, cachedSnapshot(), tr("Could not write snapshot metadata: %1").arg(writeError)});
            return;
        }

        const QString snapshotName = QStringLiteral("snapshot-%1").arg(state->commit);
        const QString snapshotPath = QDir(state->cacheRoot).filePath(snapshotName);
        if (QDir(snapshotPath).exists()) {
            for (const QString &fileName : {QStringLiteral("starmap.json"),
                                            QStringLiteral("starmap_positions.json"),
                                            QStringLiteral("ships.json"),
                                            QStringLiteral("metadata.json")}) {
                QFile stagedFile(QDir(state->stagingDirectory).filePath(fileName));
                if (!stagedFile.open(QIODevice::ReadOnly)
                    || !writeAtomically(QDir(snapshotPath).filePath(fileName), stagedFile.readAll(), &writeError)) {
                    QDir(state->stagingDirectory).removeRecursively();
                    state->completion({false, cachedSnapshot(), tr("Could not extend the existing source snapshot: %1")
                        .arg(writeError.isEmpty() ? stagedFile.errorString() : writeError)});
                    return;
                }
            }
            QDir(state->stagingDirectory).removeRecursively();
        } else if (!QDir(state->cacheRoot).rename(QFileInfo(state->stagingDirectory).fileName(), snapshotName)) {
            QDir(state->stagingDirectory).removeRecursively();
            state->completion({false, cachedSnapshot(), tr("Could not publish the validated game data snapshot.")});
            return;
        }
        if (!writeAtomically(QDir(state->cacheRoot).filePath(QStringLiteral("active.json")),
                QJsonDocument(QJsonObject{{QStringLiteral("snapshot"), snapshotName}})
                    .toJson(QJsonDocument::Compact), &writeError)) {
            state->completion({false, cachedSnapshot(), tr("Could not activate the new game data snapshot: %1")
                .arg(writeError)});
            return;
        }
        const auto snapshot = cachedSnapshot();
        if (!snapshot) {
            state->completion({false, std::nullopt, tr("The new game data snapshot could not be activated.")});
            return;
        }
        fetchContractCatalog(*snapshot, [state, snapshot](bool catalogSuccess, QString catalogMessage) {
            state->completion({true, snapshot,
                tr("Game data updated from GitHub (%1, revision %2). %3")
                    .arg(state->branch, state->commit.left(10), catalogMessage)
                + (catalogSuccess ? QString{} : tr(" The previous contract catalog remains available when present."))});
        });
    };

    for (const QString &fileName : {QStringLiteral("starmap.json"), QStringLiteral("starmap_positions.json"),
                                    QStringLiteral("ships.json")}) {
        const QUrl url(QStringLiteral("https://raw.githubusercontent.com/StarCitizenWiki/scunpacked-data/%1/%2")
            .arg(state->commit, fileName));
        get(url, [finishFile, fileName](QByteArray body, QString error) mutable {
            finishFile(fileName, std::move(body), std::move(error));
        });
    }
}

void WorldDataService::fetchContractCatalog(
    const WorldDataSnapshot &snapshot, std::function<void(bool, QString)> completion)
{
    const QString catalogRoot = QDir(cacheRoot()).filePath(QStringLiteral("catalogs"));
    const QString finalDirectory = QDir(catalogRoot).filePath(snapshot.commit);
    if (QDir(finalDirectory).exists()
        && QDir(QDir(finalDirectory).filePath(QStringLiteral("contracts"))).entryList(
            {QStringLiteral("*.json")}, QDir::Files).size() > 0) {
        QString writeError;
        const bool activated = writeAtomically(QDir(cacheRoot()).filePath(QStringLiteral("active-catalog.json")),
            QJsonDocument(QJsonObject{{QStringLiteral("commit"), snapshot.commit}}).toJson(QJsonDocument::Compact),
            &writeError);
        completion(activated, activated ? tr("Contract catalog cache is available.")
            : tr("Contract catalog cache could not be activated: %1").arg(writeError));
        return;
    }
    const QUrl treeUrl(QStringLiteral("%1/git/trees/%2?recursive=1")
        .arg(QString::fromLatin1(RepositoryApi), snapshot.commit));
    get(treeUrl, [this, snapshot, catalogRoot, finalDirectory, completion = std::move(completion)]
        (QByteArray body, QString error) mutable {
        if (!error.isEmpty()) {
            completion(false, tr("Could not list source contract records: %1").arg(error));
            return;
        }
        QJsonParseError parseError{};
        const auto tree = QJsonDocument::fromJson(body, &parseError).object();
        const auto entries = tree.value(QStringLiteral("tree")).toArray();
        if (parseError.error != QJsonParseError::NoError || entries.isEmpty()
            || tree.value(QStringLiteral("truncated")).toBool()) {
            completion(false, tr("GitHub returned an incomplete source tree; contract data was not replaced."));
            return;
        }
        QStringList contractPaths;
        for (const auto &entryValue : entries) {
            const auto entry = entryValue.toObject();
            const QString path = entry.value(QStringLiteral("path")).toString();
            if (entry.value(QStringLiteral("type")).toString() == QStringLiteral("blob")
                && path.startsWith(QStringLiteral("contracts/")) && path.endsWith(QStringLiteral(".json")))
                contractPaths.push_back(path);
        }
        if (contractPaths.isEmpty()) {
            completion(false, tr("The source tree contains no per-record contract JSON files."));
            return;
        }
        const QString stagingName = QStringLiteral("catalog-staging-%1")
            .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
        const QString stagingDirectory = QDir(catalogRoot).filePath(stagingName);
        const QString contractDirectory = QDir(stagingDirectory).filePath(QStringLiteral("contracts"));
        if (!QDir().mkpath(contractDirectory)) {
            completion(false, tr("Could not create the contract catalog cache folder."));
            return;
        }
        struct CatalogDownloadState {
            QStringList paths;
            int next = 0;
            int active = 0;
            int downloaded = 0;
            QStringList errors;
            QString stagingDirectory;
            QString contractDirectory;
            QString finalDirectory;
            std::function<void(bool, QString)> completion;
        };
        auto state = std::make_shared<CatalogDownloadState>();
        state->paths = std::move(contractPaths);
        state->stagingDirectory = stagingDirectory;
        state->contractDirectory = contractDirectory;
        state->finalDirectory = finalDirectory;
        state->completion = std::move(completion);
        auto pump = std::make_shared<std::function<void()>>();
        *pump = [this, state, pump, snapshot] {
            if (state->next == state->paths.size() && state->active == 0) {
                if (!state->errors.isEmpty() || state->downloaded != state->paths.size()) {
                    QDir(state->stagingDirectory).removeRecursively();
                    state->completion(false, tr("Downloaded %1 of %2 contract records; first issue: %3")
                        .arg(state->downloaded).arg(state->paths.size())
                        .arg(state->errors.isEmpty() ? tr("unknown error") : state->errors.front()));
                } else {
                    QString metadataError;
                    const QJsonObject metadata{
                        {QStringLiteral("repositoryUrl"), QString::fromLatin1(RepositoryWeb)},
                        {QStringLiteral("commit"), snapshot.commit},
                        {QStringLiteral("recordCount"), state->downloaded},
                        {QStringLiteral("retrievedAtUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}};
                    if (!writeAtomically(QDir(state->stagingDirectory).filePath(QStringLiteral("metadata.json")),
                                         QJsonDocument(metadata).toJson(QJsonDocument::Indented), &metadataError)) {
                        QDir(state->stagingDirectory).removeRecursively();
                        state->completion(false, tr("Could not record contract catalog metadata: %1").arg(metadataError));
                        *pump = {};
                        return;
                    }
                    QDir(QFileInfo(state->finalDirectory).absolutePath()).mkpath(QStringLiteral("."));
                    if (QDir(state->finalDirectory).exists()) QDir(state->finalDirectory).removeRecursively();
                    const QString name = QFileInfo(state->stagingDirectory).fileName();
                    const bool published = QDir(QFileInfo(state->finalDirectory).absolutePath()).rename(
                        name, QFileInfo(state->finalDirectory).fileName());
                    if (!published) {
                        QDir(state->stagingDirectory).removeRecursively();
                        state->completion(false, tr("Could not publish the downloaded contract catalog."));
                    } else {
                        QString activeError;
                        const bool activated = writeAtomically(QDir(cacheRoot()).filePath(QStringLiteral("active-catalog.json")),
                            QJsonDocument(QJsonObject{{QStringLiteral("commit"), snapshot.commit}})
                                .toJson(QJsonDocument::Compact), &activeError);
                        state->completion(activated, activated
                            ? tr("Cached %1 source contract records.").arg(state->downloaded)
                            : tr("Contract catalog was downloaded but could not be activated: %1").arg(activeError));
                    }
                }
                *pump = {};
                return;
            }
            constexpr int MaxConcurrentDownloads = 8;
            while (state->active < MaxConcurrentDownloads && state->next < state->paths.size()) {
                const QString path = state->paths[state->next++];
                ++state->active;
                const QUrl url(QStringLiteral("https://raw.githubusercontent.com/StarCitizenWiki/scunpacked-data/%1/%2")
                    .arg(snapshot.commit, path));
                get(url, [state, pump, path](QByteArray bytes, QString error) {
                    if (error.isEmpty()) {
                        QJsonParseError parseError{};
                        const auto document = QJsonDocument::fromJson(bytes, &parseError);
                        if (parseError.error != QJsonParseError::NoError || !document.isObject())
                            error = QStringLiteral("invalid JSON: %1").arg(path);
                    }
                    if (error.isEmpty()) {
                        QString writeError;
                        const QString fileName = QFileInfo(path).fileName();
                        if (writeAtomically(QDir(state->contractDirectory).filePath(fileName), bytes, &writeError))
                            ++state->downloaded;
                        else error = QStringLiteral("%1: %2").arg(path, writeError);
                    }
                    if (!error.isEmpty()) state->errors.push_back(error);
                    --state->active;
                    (*pump)();
                });
            }
        };
        (*pump)();
    });
}

} // namespace pyro::core
