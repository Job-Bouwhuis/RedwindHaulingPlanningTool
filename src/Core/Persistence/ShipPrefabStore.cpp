#include "Core/Persistence/ShipPrefabStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

namespace pyro::core {
namespace {

QString qstr(const std::string &value) { return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size())); }
std::string str(const QString &value) { return value.toUtf8().toStdString(); }

} // namespace

ShipPrefabStore::ShipPrefabStore(QString filePath) : filePath_(std::move(filePath)) {}

QString ShipPrefabStore::defaultFilePath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .filePath(QStringLiteral("ship-prefabs.json"));
}

std::vector<ShipPrefab> ShipPrefabStore::list(std::string *error) const
{
    if (error) error->clear();
    QFile file(filePath_);
    if (!file.exists()) return {};
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = str(file.errorString());
        return {};
    }
    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        if (error) *error = "Saved ship prefab data is invalid";
        return {};
    }
    std::vector<ShipPrefab> result;
    for (const auto &value : doc.array()) {
        if (!value.isObject()) continue;
        const auto obj = value.toObject();
        const auto id = obj.value(QStringLiteral("id"));
        const auto name = obj.value(QStringLiteral("name"));
        const auto capacity = obj.value(QStringLiteral("containerCapacity"));
        const auto speed = obj.value(QStringLiteral("travelSpeed100kKmPerSec"));
        if (!id.isString() || !name.isString() || !capacity.isDouble()
            || id.toString().isEmpty() || name.toString().trimmed().isEmpty()
            || capacity.toInt() < 1) continue;
        const double speedValue = speed.isDouble() ? speed.toDouble() : 0.0;
        if (!std::isfinite(speedValue) || speedValue < 0.0) continue;
        result.push_back({str(id.toString()), str(name.toString()), capacity.toInt(), speedValue,
                          str(obj.value(QStringLiteral("sourceUuid")).toString()),
                          str(obj.value(QStringLiteral("sourceClassName")).toString())});
    }
    return result;
}

bool ShipPrefabStore::save(const ShipPrefab &prefab, std::string *error) const
{
    if (error) error->clear();
    if (prefab.id.empty() || prefab.name.empty() || prefab.containerCapacity < 1
        || !std::isfinite(prefab.travelSpeed100kKmPerSec) || prefab.travelSpeed100kKmPerSec <= 0.0) {
        if (error) *error = "Prefab needs an ID, name, positive capacity, and positive travel speed";
        return false;
    }
    std::string readError;
    auto prefabs = list(&readError);
    if (!readError.empty()) {
        if (error) *error = readError;
        return false;
    }
    const auto it = std::find_if(prefabs.begin(), prefabs.end(), [&](const auto &entry) { return entry.id == prefab.id; });
    if (it == prefabs.end()) prefabs.push_back(prefab); else *it = prefab;
    if (!QDir().mkpath(QFileInfo(filePath_).absolutePath())) {
        if (error) *error = "Could not create ship prefab directory";
        return false;
    }
    QJsonArray array;
    for (const auto &entry : prefabs) {
        array.append(QJsonObject{{QStringLiteral("id"), qstr(entry.id)},
                                 {QStringLiteral("name"), qstr(entry.name)},
                                 {QStringLiteral("containerCapacity"), entry.containerCapacity},
                                 {QStringLiteral("travelSpeed100kKmPerSec"), entry.travelSpeed100kKmPerSec},
                                 {QStringLiteral("sourceUuid"), qstr(entry.sourceUuid)},
                                 {QStringLiteral("sourceClassName"), qstr(entry.sourceClassName)}});
    }
    QSaveFile file(filePath_);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = str(file.errorString());
        return false;
    }
    const auto bytes = QJsonDocument(array).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) *error = str(file.errorString());
        return false;
    }
    return true;
}

bool ShipPrefabStore::remove(const EntityId &id, std::string *error) const
{
    if (error) error->clear();
    std::string readError;
    auto prefabs = list(&readError);
    if (!readError.empty()) { if (error) *error = readError; return false; }
    const auto oldSize = prefabs.size();
    std::erase_if(prefabs, [&](const auto &entry) { return entry.id == id; });
    if (oldSize == prefabs.size()) { if (error) *error = "Ship prefab was not found"; return false; }
    QJsonArray array;
    for (const auto &entry : prefabs) {
        array.append(QJsonObject{{QStringLiteral("id"), qstr(entry.id)},
                                 {QStringLiteral("name"), qstr(entry.name)},
                                 {QStringLiteral("containerCapacity"), entry.containerCapacity},
                                 {QStringLiteral("travelSpeed100kKmPerSec"), entry.travelSpeed100kKmPerSec},
                                 {QStringLiteral("sourceUuid"), qstr(entry.sourceUuid)},
                                 {QStringLiteral("sourceClassName"), qstr(entry.sourceClassName)}});
    }
    QSaveFile file(filePath_);
    if (!file.open(QIODevice::WriteOnly)) { if (error) *error = str(file.errorString()); return false; }
    const auto bytes = QJsonDocument(array).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size() || !file.commit()) { if (error) *error = str(file.errorString()); return false; }
    return true;
}

} // namespace pyro::core
