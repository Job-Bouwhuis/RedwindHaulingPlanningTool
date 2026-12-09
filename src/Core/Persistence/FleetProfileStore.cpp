#include "Core/Persistence/FleetProfileStore.h"

#include "Core/Models/Validation.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>

#include <cmath>
#include <limits>
#include <utility>

namespace pyro::core {
namespace {

constexpr int CurrentProfileVersion = 1;

QString fromUtf8(const std::string &value)
{
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

std::string toUtf8(const QString &value)
{
    return value.toUtf8().toStdString();
}

void setError(std::string *error, const QString &message)
{
    if (error != nullptr) {
        *error = toUtf8(message);
    }
}

QString encodedId(const EntityId &id)
{
    const QByteArray bytes(id.data(), static_cast<qsizetype>(id.size()));
    return QString::fromLatin1(bytes.toHex());
}

std::optional<EntityId> decodedId(const QString &hex)
{
    const QByteArray bytes = QByteArray::fromHex(hex.toLatin1());
    if (bytes.isEmpty() || QString::fromLatin1(bytes.toHex()) != hex) {
        return std::nullopt;
    }
    return bytes.toStdString();
}

QJsonObject toJson(const Fleet &fleet)
{
    QJsonArray ships;
    for (const auto &ship : fleet.ships) {
        ships.append(QJsonObject{
            {QStringLiteral("id"), fromUtf8(ship.id)},
            {QStringLiteral("name"), fromUtf8(ship.name)},
            {QStringLiteral("containerCapacity"), ship.containerCapacity},
            {QStringLiteral("prefabId"), fromUtf8(ship.prefabId)},
            {QStringLiteral("travelSpeed100kKmPerSec"), ship.travelSpeed100kKmPerSec},
        });
    }

    QJsonObject object{
        {QStringLiteral("profileVersion"), CurrentProfileVersion},
        {QStringLiteral("id"), fromUtf8(fleet.id)},
        {QStringLiteral("name"), fromUtf8(fleet.name)},
        {QStringLiteral("ships"), ships},
    };
    if (fleet.quickAddShipTemplate) {
        const auto &ship = *fleet.quickAddShipTemplate;
        object.insert(QStringLiteral("quickAddShipTemplate"), QJsonObject{
            {QStringLiteral("id"), fromUtf8(ship.id)},
            {QStringLiteral("name"), fromUtf8(ship.name)},
            {QStringLiteral("containerCapacity"), ship.containerCapacity},
            {QStringLiteral("prefabId"), fromUtf8(ship.prefabId)},
            {QStringLiteral("travelSpeed100kKmPerSec"), ship.travelSpeed100kKmPerSec},
        });
    }
    return object;
}

bool readRequiredString(
    const QJsonObject &object, const QString &key, std::string &value, QString &error)
{
    const auto jsonValue = object.value(key);
    if (!jsonValue.isString()) {
        error = QStringLiteral("Field '%1' must be a string").arg(key);
        return false;
    }
    value = toUtf8(jsonValue.toString());
    return true;
}

std::optional<Fleet> fromJson(const QByteArray &contents, QString &error)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(contents, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        error = QStringLiteral("Invalid fleet profile JSON: %1").arg(parseError.errorString());
        return std::nullopt;
    }
    if (!document.isObject()) {
        error = QStringLiteral("Fleet profile JSON must contain an object");
        return std::nullopt;
    }

    const QJsonObject object = document.object();
    const auto version = object.value(QStringLiteral("profileVersion"));
    if (!version.isDouble() || version.toDouble() != CurrentProfileVersion) {
        error = QStringLiteral("Unsupported or missing fleet profile version");
        return std::nullopt;
    }

    Fleet fleet;
    if (!readRequiredString(object, QStringLiteral("id"), fleet.id, error)
        || !readRequiredString(object, QStringLiteral("name"), fleet.name, error)) {
        return std::nullopt;
    }

    const auto shipsValue = object.value(QStringLiteral("ships"));
    if (!shipsValue.isArray()) {
        error = QStringLiteral("Field 'ships' must be an array");
        return std::nullopt;
    }

    const QJsonArray ships = shipsValue.toArray();
    fleet.ships.reserve(static_cast<std::size_t>(ships.size()));
    for (qsizetype index = 0; index < ships.size(); ++index) {
        if (!ships.at(index).isObject()) {
            error = QStringLiteral("Ship entry %1 must be an object").arg(index);
            return std::nullopt;
        }

        const QJsonObject shipObject = ships.at(index).toObject();
        Ship ship;
        if (!readRequiredString(shipObject, QStringLiteral("id"), ship.id, error)
            || !readRequiredString(shipObject, QStringLiteral("name"), ship.name, error)) {
            return std::nullopt;
        }

        const auto capacityValue = shipObject.value(QStringLiteral("containerCapacity"));
        if (!capacityValue.isDouble()) {
            error = QStringLiteral("Ship containerCapacity must be an integer");
            return std::nullopt;
        }
        const double capacity = capacityValue.toDouble();
        if (!std::isfinite(capacity) || std::floor(capacity) != capacity
            || capacity < static_cast<double>(std::numeric_limits<int>::min())
            || capacity > static_cast<double>(std::numeric_limits<int>::max())) {
            error = QStringLiteral("Ship containerCapacity is outside the supported integer range");
            return std::nullopt;
        }
        ship.containerCapacity = static_cast<int>(capacity);
        ship.prefabId = toUtf8(shipObject.value(QStringLiteral("prefabId")).toString());
        const auto speedValue = shipObject.value(QStringLiteral("travelSpeed100kKmPerSec"));
        ship.travelSpeed100kKmPerSec = speedValue.isDouble() ? speedValue.toDouble() : 0.0;
        fleet.ships.push_back(std::move(ship));
    }

    const auto quickAddValue = object.value(QStringLiteral("quickAddShipTemplate"));
    if (!quickAddValue.isUndefined() && !quickAddValue.isNull()) {
        if (!quickAddValue.isObject()) {
            error = QStringLiteral("Field 'quickAddShipTemplate' must be an object");
            return std::nullopt;
        }
        const QJsonObject shipObject = quickAddValue.toObject();
        Ship ship;
        if (!readRequiredString(shipObject, QStringLiteral("id"), ship.id, error)
            || !readRequiredString(shipObject, QStringLiteral("name"), ship.name, error)) {
            return std::nullopt;
        }
        const auto capacityValue = shipObject.value(QStringLiteral("containerCapacity"));
        if (!capacityValue.isDouble()) {
            error = QStringLiteral("Quick Add ship containerCapacity must be an integer");
            return std::nullopt;
        }
        const double capacity = capacityValue.toDouble();
        if (!std::isfinite(capacity) || std::floor(capacity) != capacity
            || capacity < static_cast<double>(std::numeric_limits<int>::min())
            || capacity > static_cast<double>(std::numeric_limits<int>::max())) {
            error = QStringLiteral("Quick Add ship containerCapacity is outside the supported integer range");
            return std::nullopt;
        }
        ship.containerCapacity = static_cast<int>(capacity);
        ship.prefabId = toUtf8(shipObject.value(QStringLiteral("prefabId")).toString());
        const auto speedValue = shipObject.value(QStringLiteral("travelSpeed100kKmPerSec"));
        ship.travelSpeed100kKmPerSec = speedValue.isDouble() ? speedValue.toDouble() : 0.0;
        fleet.quickAddShipTemplate = std::move(ship);
    }

    const auto validation = validate(fleet);
    if (!validation.isValid()) {
        error = QStringLiteral("Invalid fleet profile: %1")
                    .arg(fromUtf8(validation.errors.front()));
        return std::nullopt;
    }
    return fleet;
}

} // namespace

FleetProfileStore::FleetProfileStore(QString directoryPath)
    : directoryPath_(std::move(directoryPath))
{
}

bool FleetProfileStore::save(const Fleet &fleet, std::string *error) const
{
    if (error != nullptr) {
        error->clear();
    }
    const auto validation = validate(fleet);
    if (!validation.isValid()) {
        setError(error, QStringLiteral("Cannot save invalid fleet profile: %1")
                             .arg(fromUtf8(validation.errors.front())));
        return false;
    }

    if (!QDir().mkpath(directoryPath_)) {
        setError(error, QStringLiteral("Could not create fleet profile directory"));
        return false;
    }

    QSaveFile file(filePathForId(fleet.id));
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("Could not open fleet profile for writing: %1").arg(file.errorString()));
        return false;
    }
    const QByteArray contents = QJsonDocument(toJson(fleet)).toJson(QJsonDocument::Indented);
    if (file.write(contents) != contents.size()) {
        setError(error, QStringLiteral("Could not write complete fleet profile: %1").arg(file.errorString()));
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        setError(error, QStringLiteral("Could not commit fleet profile: %1").arg(file.errorString()));
        return false;
    }
    return true;
}

std::optional<Fleet> FleetProfileStore::load(const EntityId &profileId, std::string *error) const
{
    if (error != nullptr) {
        error->clear();
    }
    if (profileId.empty()) {
        setError(error, QStringLiteral("Fleet profile ID must not be empty"));
        return std::nullopt;
    }

    QFile file(filePathForId(profileId));
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("Could not open fleet profile: %1").arg(file.errorString()));
        return std::nullopt;
    }
    QString parseError;
    auto fleet = fromJson(file.readAll(), parseError);
    if (!fleet) {
        setError(error, parseError);
        return std::nullopt;
    }
    if (fleet->id != profileId) {
        setError(error, QStringLiteral("Fleet profile ID does not match its file name"));
        return std::nullopt;
    }
    return fleet;
}

bool FleetProfileStore::remove(const EntityId &profileId, std::string *error) const
{
    if (error != nullptr) {
        error->clear();
    }
    if (profileId.empty()) {
        setError(error, QStringLiteral("Fleet profile ID must not be empty"));
        return false;
    }
    QFile file(filePathForId(profileId));
    if (!file.exists()) {
        setError(error, QStringLiteral("Fleet profile does not exist"));
        return false;
    }
    if (!file.remove()) {
        setError(error, QStringLiteral("Could not delete fleet profile: %1").arg(file.errorString()));
        return false;
    }
    return true;
}

std::vector<FleetProfileSummary> FleetProfileStore::list(
    std::vector<std::string> *warnings, std::string *error) const
{
    if (warnings != nullptr) {
        warnings->clear();
    }
    if (error != nullptr) {
        error->clear();
    }

    QDir directory(directoryPath_);
    if (!directory.exists()) {
        return {};
    }

    std::vector<FleetProfileSummary> profiles;
    const auto fileNames = directory.entryList(
        {QStringLiteral("profile-*.json")}, QDir::Files, QDir::Name);
    for (const auto &fileName : fileNames) {
        const QString encoded = fileName.mid(8, fileName.size() - 13);
        const auto profileId = decodedId(encoded);
        if (!profileId) {
            if (warnings != nullptr) {
                warnings->emplace_back("Skipped a fleet profile with an invalid file name");
            }
            continue;
        }

        std::string loadError;
        const auto fleet = load(*profileId, &loadError);
        if (!fleet) {
            if (warnings != nullptr) {
                warnings->push_back(std::move(loadError));
            }
            continue;
        }
        profiles.push_back({fleet->id, fleet->name, fleet->ships.size()});
    }
    return profiles;
}

QString FleetProfileStore::defaultDirectoryPath()
{
    const QString currentPath = QDir(
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
        .filePath(QStringLiteral("fleet-profiles"));
    if (QDir(currentPath).exists()) {
        return currentPath;
    }

    // Keep using existing profile data after the product name change.
    const QString legacyPath = QDir(
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath(QStringLiteral("Redwind Hauling/Pyro Logistics Planner/fleet-profiles"));
    return QDir(legacyPath).exists() ? legacyPath : currentPath;
}

QString FleetProfileStore::filePathForId(const EntityId &profileId) const
{
    return QDir(directoryPath_).filePath(
        QStringLiteral("profile-%1.json").arg(encodedId(profileId)));
}

} // namespace pyro::core
