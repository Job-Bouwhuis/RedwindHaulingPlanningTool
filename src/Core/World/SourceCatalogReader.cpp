#include "Core/World/SourceCatalogReader.h"

#include "Core/World/HaulingContractClassifier.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

#include <algorithm>

namespace pyro::core {
namespace {

QString stringField(const QJsonObject &object, std::initializer_list<const char *> keys)
{
    for (const auto *key : keys) {
        const auto value = object.value(QLatin1String(key));
        if (value.isString() && !value.toString().trimmed().isEmpty()) return value.toString().trimmed();
    }
    return {};
}

std::optional<double> numberField(const QJsonObject &object, std::initializer_list<const char *> keys)
{
    for (const auto *key : keys) {
        const auto value = object.value(QLatin1String(key));
        if (value.isDouble()) return value.toDouble();
        if (value.isString()) {
            bool ok = false;
            const double parsed = value.toString().toDouble(&ok);
            if (ok) return parsed;
        }
    }
    return std::nullopt;
}

std::optional<int> intField(const QJsonObject &object, std::initializer_list<const char *> keys)
{
    const auto value = numberField(object, keys);
    if (!value) return std::nullopt;
    return static_cast<int>(*value);
}

SourceContractLocationChoice readLocation(const QJsonObject &object)
{
    return {stringField(object, {"UUID", "uuid"}).toStdString(),
            stringField(object, {"Name", "DisplayName", "name"}).toStdString(),
            [&]() -> std::optional<EntityId> {
                const auto uuid = stringField(object, {"StarmapUUID", "StarmapUuid", "starmap_uuid"});
                return uuid.isEmpty() ? std::nullopt : std::optional<EntityId>{uuid.toStdString()};
            }()};
}

QJsonArray recordsFromDocument(const QJsonDocument &document)
{
    if (document.isArray()) return document.array();
    QJsonArray records;
    if (!document.isObject()) return records;
    const auto object = document.object();
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (!it.value().isObject()) continue;
        auto record = it.value().toObject();
        if (!record.contains(QStringLiteral("UUID"))) record.insert(QStringLiteral("UUID"), it.key());
        records.append(record);
    }
    return records;
}

std::optional<SourceContract> parseContract(const QJsonObject &object)
{
    SourceContract contract;
    contract.sourceUuid = stringField(object, {"UUID", "uuid"}).toStdString();
    if (contract.sourceUuid.empty()) return std::nullopt;
    contract.debugName = stringField(object, {"DebugName", "debug_name"}).toStdString();
    contract.entryType = stringField(object, {"entry_type", "EntryType"}).toStdString();
    contract.generatorClass = [&]() -> std::optional<std::string> {
        const auto value = stringField(object, {"GeneratorClass", "generator_class"});
        return value.isEmpty() ? std::nullopt : std::optional<std::string>{value.toStdString()};
    }();
    for (const auto &[keys, target] : std::initializer_list<std::pair<std::initializer_list<const char *>, std::optional<std::string> *>>{
             {{"Title", "title"}, &contract.title},
             {{"DisplayTitle", "display_title"}, &contract.displayTitle},
             {{"Description", "DisplayDescription", "description"}, &contract.description}}) {
        const auto value = stringField(object, keys);
        if (!value.isEmpty()) *target = value.toStdString();
    }
    const auto mission = object.value(QStringLiteral("MissionType")).toObject();
    if (!mission.isEmpty()) {
        SourceMissionType missionType;
        const auto uuid = stringField(mission, {"UUID", "uuid"});
        if (!uuid.isEmpty()) missionType.sourceUuid = uuid.toStdString();
        missionType.name = stringField(mission, {"Name", "name"}).toStdString();
        contract.missionType = std::move(missionType);
    }

    const auto pools = object.value(QStringLiteral("LocationPools")).toObject();
    for (auto pool = pools.begin(); pool != pools.end(); ++pool) {
        const auto poolObject = pool.value().toObject();
        SourceContractLocationPool parsedPool;
        parsedPool.key = pool.key().toStdString();
        parsedPool.purpose = stringField(poolObject, {"Purpose", "purpose"}).toStdString();
        const auto choices = poolObject.value(QStringLiteral("ResolvedLocations")).toArray();
        for (const auto &choice : choices) if (choice.isObject())
            parsedPool.resolvedLocations.push_back(readLocation(choice.toObject()));
        contract.locationPools.push_back(std::move(parsedPool));
    }
    for (const auto &choice : object.value(QStringLiteral("RequiredLocations")).toArray())
        if (choice.isObject()) contract.requiredLocations.push_back(readLocation(choice.toObject()));

    contract.combatFieldPresent = object.contains(QStringLiteral("Combat"))
        || object.contains(QStringLiteral("CombatSummary"));
    const auto combat = object.value(QStringLiteral("Combat")).toArray();
    contract.combatEntryCount = static_cast<std::size_t>(combat.size());
    for (const auto &orderValue : object.value(QStringLiteral("HaulingOrders")).toArray()) {
        if (!orderValue.isObject()) continue;
        const auto orderObject = orderValue.toObject();
        SourceHaulingOrder order;
        order.kind = stringField(orderObject, {"Kind", "Type", "kind"}).toStdString();
        order.commoditySourceUuid = stringField(orderObject, {"UUID", "CommodityUUID"}).toStdString();
        order.commodityName = stringField(orderObject, {"Name", "CommodityName"}).toStdString();
        order.minimumScu = numberField(orderObject, {"MinScu", "MinimumSCU"});
        order.maximumScu = numberField(orderObject, {"MaxScu", "MaximumSCU"});
        order.minimumAmount = numberField(orderObject, {"MinAmount", "MinimumAmount"});
        order.maximumAmount = numberField(orderObject, {"MaxAmount", "MaximumAmount"});
        order.maximumContainerSize = intField(orderObject, {"MaxContainerSize", "MaximumContainerSize"});
        const auto poolName = stringField(orderObject, {"DropoffPool"});
        if (!poolName.isEmpty()) order.dropoffPool = poolName.toStdString();
        contract.haulingOrders.push_back(std::move(order));
    }
    for (const auto &objective : object.value(QStringLiteral("ObjectiveTokens")).toArray())
        if (objective.isString()) contract.objectiveHandlerTypes.push_back(objective.toString().toStdString());
    return contract;
}

} // namespace

SourceCatalogReadResult SourceCatalogReader::read(
    const QByteArray &shipsJson,
    const std::vector<std::pair<QString, QByteArray>> &contractFiles)
{
    SourceCatalogReadResult result;
    QJsonParseError shipError{};
    const auto shipDocument = QJsonDocument::fromJson(shipsJson, &shipError);
    if (shipError.error != QJsonParseError::NoError) {
        result.diagnostics.push_back(QStringLiteral("ships.json: %1").arg(shipError.errorString()));
    } else {
        for (const auto &value : recordsFromDocument(shipDocument)) {
            const auto object = value.toObject();
            SourceShip ship;
            ship.sourceUuid = stringField(object, {"UUID", "uuid"}).toStdString();
            ship.className = stringField(object, {"ClassName", "class_name"}).toStdString();
            ship.name = stringField(object, {"Name", "name"}).toStdString();
            const auto manufacturer = stringField(object, {"Manufacturer", "manufacturer"});
            if (!manufacturer.isEmpty()) ship.manufacturer = manufacturer.toStdString();
            const auto capacity = numberField(object, {"CargoCapacitySCU", "CargoCapacityScu", "cargo_capacity_scu"});
            if (capacity && *capacity >= 0.0) ship.cargoCapacityScu = static_cast<std::int64_t>(*capacity);
            if (ship.sourceUuid.empty() || ship.className.empty() || ship.name.empty()) {
                result.diagnostics.push_back(QStringLiteral("ships.json: skipped a record missing UUID, ClassName, or Name"));
                continue;
            }
            result.ships.push_back(std::move(ship));
        }
    }

    for (const auto &[path, bytes] : contractFiles) {
        QJsonParseError contractError{};
        const auto document = QJsonDocument::fromJson(bytes, &contractError);
        if (contractError.error != QJsonParseError::NoError || !document.isObject()) {
            result.diagnostics.push_back(QStringLiteral("%1: invalid JSON contract record").arg(path));
            continue;
        }
        auto contract = parseContract(document.object());
        if (!contract) {
            result.diagnostics.push_back(QStringLiteral("%1: contract has no UUID").arg(path));
            continue;
        }
        result.contractReviews.push_back(reviewHaulingContract(*contract));
        result.contracts.push_back(std::move(*contract));
    }
    std::sort(result.contracts.begin(), result.contracts.end(), [](const auto &left, const auto &right) {
        return left.sourceUuid < right.sourceUuid;
    });
    std::sort(result.contractReviews.begin(), result.contractReviews.end(), [](const auto &left, const auto &right) {
        return left.sourceUuid < right.sourceUuid;
    });
    return result;
}

} // namespace pyro::core
