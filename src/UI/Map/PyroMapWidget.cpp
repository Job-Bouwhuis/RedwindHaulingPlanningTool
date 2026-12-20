#include "UI/Map/PyroMapWidget.h"
#include "UI/Map/PlanetaryBodyView.h"

#include "Core/World/DistanceMatrix.h"
#include "Core/World/PyroWorld.h"
#include "UI/Map/RouteColorPalette.h"

#include <QDir>
#include <QFileDialog>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QResizeEvent>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

const pyro::core::Station *findStation(const pyro::core::EntityId &id)
{
    const auto &stations = pyro::core::pyroStations();
    for (const auto &station : stations) {
        if (station.id == id) {
            return &station;
        }
    }
    return nullptr;
}

void drawArrowHead(QPainter &painter, const QPointF &start, const QPointF &end, const QColor &color)
{
    const QLineF line(start, end);
    if (line.length() < 20.0) return;
    const QPointF direction = (end - start) / line.length();
    const QPointF normal{-direction.y(), direction.x()};
    const QPointF tip = line.pointAt(0.58);
    const double length = std::min(24.0, std::max(14.0, line.length() * 0.28));
    const double halfWidth = length * 0.52;
    const QPointF base = tip - direction * length;
    const QPolygonF arrow{tip, base + normal * halfWidth, base - normal * halfWidth};
    painter.setBrush(color.lighter(155));
    painter.setPen(QPen(QColor{2, 8, 14, 240}, 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPolygon(arrow);
}

std::optional<QPointF> sourcePoint(const pyro::core::WorldLocation &location)
{
    if (!location.sourcePosition || location.sourcePosition->components.size() < 3) {
        return std::nullopt;
    }
    return QPointF(location.sourcePosition->components[0], location.sourcePosition->components[1]);
}

bool isStationKind(pyro::core::WorldLocationKind kind)
{
    using pyro::core::WorldLocationKind;
    return kind == WorldLocationKind::OrbitalStation || kind == WorldLocationKind::SpaceStation;
}

bool isSystemMapLocation(pyro::core::WorldLocationKind kind)
{
    using pyro::core::WorldLocationKind;
    return kind == WorldLocationKind::Star || kind == WorldLocationKind::Planet
        || kind == WorldLocationKind::Moon || kind == WorldLocationKind::AsteroidBelt
        || kind == WorldLocationKind::OrbitalStation || kind == WorldLocationKind::SpaceStation;
}

QString normalizedLocationName(QString name)
{
    name = name.trimmed().toCaseFolded();
    name.remove(QLatin1Char('\''));
    name.remove(QLatin1Char(' '));
    return name;
}

std::optional<pyro::core::EntityId> legacyPyroStationId(const pyro::core::WorldLocation &location)
{
    const QString importedName = normalizedLocationName(QString::fromStdString(location.name));
    static const std::map<pyro::core::EntityId, QStringList> sourceAliases{
        {"rat", {QStringLiteral("Rat's Nest")}},
        {"megumi", {QStringLiteral("Megumi Refueling")}},
        {"starlight", {QStringLiteral("Starlight Service Station")}},
        {"rods", {QStringLiteral("Rod's Fuel 'N Supplies")}},
        {"dudley", {QStringLiteral("Dudley & Daughters")}},
        {"ruin", {QStringLiteral("Ruin Station")}},
    };
    for (const auto &station : pyro::core::pyroStations()) {
        if (normalizedLocationName(QString::fromStdString(station.name)) == importedName) {
            return station.id;
        }
        const auto aliases = sourceAliases.find(station.id);
        if (aliases != sourceAliases.end()
            && std::any_of(aliases->second.cbegin(), aliases->second.cend(),
                [&importedName](const QString &alias) {
                    return normalizedLocationName(alias) == importedName;
                })) return station.id;
    }
    return std::nullopt;
}

} // namespace

PyroMapWidget::PyroMapWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(640, 420);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::OpenHandCursor);
    for (const auto &station : pyro::core::pyroStations()) {
        stationPositions_.emplace(station.id, QPointF(station.mapX, station.mapY));
    }

    stationCountEditor_ = new QFrame(this);
    stationCountEditor_->setObjectName(QStringLiteral("stationCountEditor"));
    stationCountEditor_->setFixedWidth(340);
    stationCountEditor_->setStyleSheet(QStringLiteral(
        "QFrame#stationCountEditor { background: #102536; border: 1px solid #65c9e8; border-radius: 8px; }"
        "QLabel { color: #e7f2f7; border: none; }"
        "QSpinBox { background: #f3f7fa; color: #142431; border: 1px solid #6f8998; border-radius: 3px; padding: 2px; }"
        "QPushButton { color: #e7f2f7; background: #244356; border: 1px solid #46677a; border-radius: 4px; padding: 2px 6px; font-size: 15px; font-weight: 700; }"));
    auto *editorLayout = new QVBoxLayout(stationCountEditor_);
    editorLayout->setContentsMargins(10, 8, 10, 9);
    editorLayout->setSpacing(6);
    auto *titleRow = new QHBoxLayout;
    stationCountEditorTitle_ = new QLabel(stationCountEditor_);
    stationCountEditorTitle_->setStyleSheet(QStringLiteral("font-weight: 700;"));
    auto *closeEditor = new QPushButton(tr("×"), stationCountEditor_);
    closeEditor->setFixedSize(24, 22);
    titleRow->addWidget(stationCountEditorTitle_, 1);
    titleRow->addWidget(closeEditor);
    editorLayout->addLayout(titleRow);

    auto *pickupRow = new QHBoxLayout;
    pickupRow->addWidget(new QLabel(tr("Pickups"), stationCountEditor_));
    auto *pickupDown = new QPushButton(QStringLiteral("−"), stationCountEditor_);
    pickupDown->setFixedSize(44, 38);
    pickupDown->setAccessibleName(tr("Decrease pickup count"));
    pickupRow->addWidget(pickupDown);
    stationPickupCount_ = new QSpinBox(stationCountEditor_);
    stationPickupCount_->setRange(0, std::numeric_limits<int>::max());
    stationPickupCount_->setMinimumHeight(36);
    pickupRow->addWidget(stationPickupCount_);
    auto *pickupUp = new QPushButton(QStringLiteral("+"), stationCountEditor_);
    pickupUp->setFixedSize(44, 38);
    pickupUp->setAccessibleName(tr("Increase pickup count"));
    pickupRow->addWidget(pickupUp);
    editorLayout->addLayout(pickupRow);

    auto *dropoffRow = new QHBoxLayout;
    dropoffRow->addWidget(new QLabel(tr("Dropoffs"), stationCountEditor_));
    auto *dropoffDown = new QPushButton(QStringLiteral("−"), stationCountEditor_);
    dropoffDown->setFixedSize(44, 38);
    dropoffDown->setAccessibleName(tr("Decrease dropoff count"));
    dropoffRow->addWidget(dropoffDown);
    stationDropoffCount_ = new QSpinBox(stationCountEditor_);
    stationDropoffCount_->setRange(0, std::numeric_limits<int>::max());
    stationDropoffCount_->setMinimumHeight(36);
    dropoffRow->addWidget(stationDropoffCount_);
    auto *dropoffUp = new QPushButton(QStringLiteral("+"), stationCountEditor_);
    dropoffUp->setFixedSize(44, 38);
    dropoffUp->setAccessibleName(tr("Increase dropoff count"));
    dropoffRow->addWidget(dropoffUp);
    editorLayout->addLayout(dropoffRow);
    auto *contractPickupButton = new QPushButton(tr("Use for contract pickup"), stationCountEditor_);
    auto *contractDropoffButton = new QPushButton(tr("Use for contract dropoff"), stationCountEditor_);
    auto *contractHint = new QLabel(tr("Applies to the selected contract helper row."), stationCountEditor_);
    editorLayout->addWidget(contractHint);
    editorLayout->addWidget(contractPickupButton);
    editorLayout->addWidget(contractDropoffButton);
    stationCountEditor_->hide();

    connect(closeEditor, &QPushButton::clicked, stationCountEditor_, &QWidget::hide);
    connect(pickupDown, &QPushButton::clicked, stationPickupCount_, [this] { stationPickupCount_->setValue(std::max(0, stationPickupCount_->value() - 1)); });
    connect(pickupUp, &QPushButton::clicked, stationPickupCount_, [this] { stationPickupCount_->stepUp(); });
    connect(dropoffDown, &QPushButton::clicked, stationDropoffCount_, [this] { stationDropoffCount_->setValue(std::max(0, stationDropoffCount_->value() - 1)); });
    connect(dropoffUp, &QPushButton::clicked, stationDropoffCount_, [this] { stationDropoffCount_->stepUp(); });
    connect(contractPickupButton, &QPushButton::clicked, this, [this] {
        if (stationCountEditorStationId_)
            emit contractEndpointAssignmentRequested(QString::fromStdString(*stationCountEditorStationId_), false);
    });
    connect(contractDropoffButton, &QPushButton::clicked, this, [this] {
        if (stationCountEditorStationId_)
            emit contractEndpointAssignmentRequested(QString::fromStdString(*stationCountEditorStationId_), true);
    });
    connect(stationPickupCount_, &QSpinBox::valueChanged, this, [this](int value) {
        if (stationCountEditorStationId_) {
            emit stationCountsChanged(QString::fromStdString(*stationCountEditorStationId_),
                                      value, stationDropoffCount_->value());
        }
    });
    connect(stationDropoffCount_, &QSpinBox::valueChanged, this, [this](int value) {
        if (stationCountEditorStationId_) {
            emit stationCountsChanged(QString::fromStdString(*stationCountEditorStationId_),
                                      stationPickupCount_->value(), value);
        }
    });
}

void PyroMapWidget::setRoutePlan(const pyro::core::RoutePlan &plan)
{
    routePlan_ = plan;
    update();
}

void PyroMapWidget::setWorldMapData(std::shared_ptr<const pyro::core::WorldMapData> worldMap)
{
    worldMap_ = std::move(worldMap);
    const auto exists = [this](const pyro::core::EntityId &id) {
        return worldMap_ && std::any_of(worldMap_->systems.begin(), worldMap_->systems.end(),
            [&id](const auto &system) { return system.id == id; });
    };
    if (!currentSystemId_ || !exists(*currentSystemId_)) {
        currentSystemId_.reset();
        if (worldMap_) {
            const auto pyroSystem = std::find_if(worldMap_->systems.begin(), worldMap_->systems.end(),
                [](const auto &system) {
                    QString name = QString::fromStdString(system.name).trimmed().toCaseFolded();
                    if (name.endsWith(QStringLiteral(" system"))) name.chop(7);
                    return name == QStringLiteral("pyro");
                });
            const auto selected = pyroSystem == worldMap_->systems.end()
                ? worldMap_->systems.begin() : pyroSystem;
            if (selected != worldMap_->systems.end()) currentSystemId_ = selected->id;
        }
    }
    rebuildSourceBounds();
    update();
}

void PyroMapWidget::setCurrentSystemId(const QString &systemId)
{
    if (!worldMap_) return;
    const auto found = std::find_if(worldMap_->systems.begin(), worldMap_->systems.end(),
        [&systemId](const auto &system) {
            return QString::fromStdString(system.id) == systemId;
        });
    if (found == worldMap_->systems.end()) return;
    currentSystemId_ = found->id;
    rebuildSourceBounds();
    selectedStationId_.reset();
    stationCountEditor_->hide();
    update();
}

QString PyroMapWidget::currentSystemId() const
{
    return currentSystemId_ ? QString::fromStdString(*currentSystemId_) : QString{};
}

void PyroMapWidget::setRoutePlanLabel(const QString &label)
{
    routePlanLabel_ = label;
    update();
}

void PyroMapWidget::clearRoutePlan()
{
    routePlan_.reset();
    update();
}

void PyroMapWidget::setWorkCounts(const pyro::core::ContractSet &pickups,
                                 const pyro::core::ContractSet &dropoffs)
{
    pickupCounts_ = pickups;
    dropoffCounts_ = dropoffs;
    syncStationCountEditor();
    update();
}

void PyroMapWidget::selectStation(const QString &stationId)
{
    const auto id = stationId.toStdString();
    if (findStation(id) == nullptr) {
        return;
    }
    selectedStationId_ = id;
    if (const auto *station = findStation(id)) {
        showStationCountEditor(*station);
    }
    update();
}

void PyroMapWidget::setHighlightedShipId(const QString &shipId)
{
    if (shipId.isEmpty()) {
        highlightedShipId_.reset();
    } else {
        highlightedShipId_ = shipId.toStdString();
    }
    update();
}

void PyroMapWidget::setStationEditingEnabled(bool enabled)
{
    stationEditingEnabled_ = enabled;
    setCursor(enabled ? Qt::CrossCursor : Qt::OpenHandCursor);
    update();
}

void PyroMapWidget::saveStationPositions()
{
    const QString defaultPath = QDir::home().filePath(QStringLiteral("pyro-station-layout.json"));
    const QString filePath = QFileDialog::getSaveFileName(
        this, tr("Save station layout"), defaultPath, tr("JSON files (*.json)"));
    if (filePath.isEmpty()) {
        return;
    }

    QJsonArray stations;
    for (const auto &station : pyro::core::pyroStations()) {
        const auto position = stationPositions_.find(station.id);
        const QPointF mapPosition = position == stationPositions_.end()
            ? QPointF(station.mapX, station.mapY) : position->second;
        stations.append(QJsonObject{
            {QStringLiteral("id"), QString::fromStdString(station.id)},
            {QStringLiteral("name"), QString::fromStdString(station.name)},
            {QStringLiteral("mapX"), mapPosition.x()},
            {QStringLiteral("mapY"), mapPosition.y()},
        });
    }

    const QJsonObject layout{
        {QStringLiteral("layoutFormatVersion"), 1},
        {QStringLiteral("coordinateSpace"), QStringLiteral("normalized map coordinates from 0.0 to 1.0")},
        {QStringLiteral("note"), QStringLiteral("Visual placement only. Do not use coordinates to calculate travel distances.")},
        {QStringLiteral("stations"), stations},
    };
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        emit stationLayoutStatus(tr("Could not write %1: %2").arg(filePath, file.errorString()));
        return;
    }
    const QByteArray contents = QJsonDocument(layout).toJson(QJsonDocument::Indented);
    if (file.write(contents) != contents.size() || !file.commit()) {
        file.cancelWriting();
        emit stationLayoutStatus(tr("Could not save station layout to %1").arg(filePath));
        return;
    }
    emit stationLayoutStatus(tr("Saved station layout to %1").arg(filePath));
}

void PyroMapWidget::fitToMap()
{
    zoom_ = 1.0;
    panOffset_ = {};
    positionStationCountEditor();
    update();
}

void PyroMapWidget::showStationCountEditor(const pyro::core::Station &station)
{
    stationCountEditorStationId_ = station.id;
    stationCountEditorTitle_->setText(QString::fromStdString(station.name));
    syncStationCountEditor();
    stationCountEditor_->adjustSize();
    positionStationCountEditor();
    stationCountEditor_->show();
    stationCountEditor_->raise();
}

void PyroMapWidget::positionStationCountEditor()
{
    if (!stationCountEditor_ || !stationCountEditorStationId_) {
        return;
    }
    const auto *station = findStation(*stationCountEditorStationId_);
    if (station == nullptr) {
        return;
    }
    stationCountEditor_->adjustSize();
    const QPointF screenPosition = toScreen(*station);
    const int margin = 10;
    const int gap = 18;
    int x = static_cast<int>(screenPosition.x()) + gap;
    if (x + stationCountEditor_->width() > width() - margin) {
        x = static_cast<int>(screenPosition.x()) - stationCountEditor_->width() - gap;
    }
    x = std::clamp(x, margin, std::max(margin, width() - stationCountEditor_->width() - margin));
    int y = static_cast<int>(screenPosition.y()) - stationCountEditor_->height() / 2;
    y = std::clamp(y, margin, std::max(margin, height() - stationCountEditor_->height() - margin));
    stationCountEditor_->move(x, y);
}

void PyroMapWidget::syncStationCountEditor()
{
    if (!stationCountEditorStationId_ || !stationPickupCount_ || !stationDropoffCount_) {
        return;
    }
    const auto pickup = pickupCounts_.countsByStation.find(*stationCountEditorStationId_);
    const auto dropoff = dropoffCounts_.countsByStation.find(*stationCountEditorStationId_);
    const QSignalBlocker pickupBlocker(stationPickupCount_);
    const QSignalBlocker dropoffBlocker(stationDropoffCount_);
    stationPickupCount_->setValue(pickup == pickupCounts_.countsByStation.end() ? 0 : pickup->second);
    stationDropoffCount_->setValue(dropoff == dropoffCounts_.countsByStation.end() ? 0 : dropoff->second);
}

QPointF PyroMapWidget::toScreen(const pyro::core::Station &station) const
{
    if (showingSourceSystem() && worldMap_ && currentSystemId_) {
        const auto location = std::find_if(worldMap_->locations.begin(), worldMap_->locations.end(),
            [this, &station](const auto &candidate) {
                return candidate.systemId == *currentSystemId_
                    && legacyPyroStationId(candidate) == std::optional<pyro::core::EntityId>{station.id};
            });
        if (location != worldMap_->locations.end() && sourcePoint(*location)) return toScreen(*location);
    }
    constexpr double WorldWidth = 1000.0;
    constexpr double WorldHeight = 720.0;
    const double scale = std::min((width() - 72.0) / WorldWidth,
                                  (height() - 72.0) / WorldHeight) * zoom_;
    const QPointF center = rect().center() + panOffset_;
    const auto position = stationPositions_.find(station.id);
    const QPointF mapPosition = position == stationPositions_.end()
        ? QPointF(station.mapX, station.mapY) : position->second;
    return center + QPointF((mapPosition.x() - 0.5) * WorldWidth * scale,
                            (mapPosition.y() - 0.5) * WorldHeight * scale);
}

QPointF PyroMapWidget::toScreen(const pyro::core::WorldLocation &location) const
{
    if (!location.sourcePosition || location.sourcePosition->components.size() < 3 || !hasSourcePositions_) {
        return rect().center() + panOffset_;
    }
    const QPointF locationPoint = mapPoint(location);
    const double spanX = std::max(1.0, sourcePositionBounds_.width());
    const double spanY = std::max(1.0, sourcePositionBounds_.height());
    const double scale = std::min((width() - 96.0) / spanX, (height() - 96.0) / spanY) * zoom_;
    const QPointF sourceCenter = sourcePositionBounds_.center();
    const QPointF delta = locationPoint - sourceCenter;
    return rect().center() + panOffset_ + QPointF(delta.x() * scale, delta.y() * scale);
}

QPointF PyroMapWidget::mapPoint(const pyro::core::WorldLocation &location) const
{
    const auto &position = location.sourcePosition->components;
    std::array<double, 3> point{position[0], position[1], position[2]};
    if (!rotateSourceSystem_) return {point[0], point[1]};

    // A 180-degree spatial rotation about the Ruin-to-Endgame axis preserves
    // both anchors while turning the Pyro map to the user's familiar view.
    std::array<double, 3> relative{};
    double projection = 0.0;
    for (std::size_t axis = 0; axis < relative.size(); ++axis) {
        relative[axis] = point[axis] - sourceRotationAxisOrigin_[axis];
        projection += relative[axis] * sourceRotationAxisDirection_[axis];
    }
    for (std::size_t axis = 0; axis < point.size(); ++axis) {
        point[axis] = sourceRotationAxisOrigin_[axis]
            + 2.0 * projection * sourceRotationAxisDirection_[axis] - relative[axis];
    }
    return {point[0], point[1]};
}

void PyroMapWidget::rebuildSourceBounds()
{
    sourcePositionBounds_ = {};
    hasSourcePositions_ = false;
    rotateSourceSystem_ = false;
    if (!worldMap_ || !currentSystemId_) return;

    const auto currentSystem = std::find_if(worldMap_->systems.begin(), worldMap_->systems.end(),
        [this](const auto &system) { return system.id == *currentSystemId_; });
    if (currentSystem != worldMap_->systems.end()) {
        QString systemName = QString::fromStdString(currentSystem->name).trimmed().toCaseFolded();
        if (systemName.endsWith(QStringLiteral(" system"))) systemName.chop(7);
        if (systemName == QStringLiteral("pyro")) {
            const pyro::core::WorldLocation *ruin = nullptr;
            const pyro::core::WorldLocation *endgame = nullptr;
            for (const auto &location : worldMap_->locations) {
                if (location.systemId != *currentSystemId_ || !sourcePoint(location)) continue;
                const auto stationId = legacyPyroStationId(location);
                if (stationId == std::optional<pyro::core::EntityId>{"ruin"}) ruin = &location;
                if (stationId == std::optional<pyro::core::EntityId>{"endgame"}) endgame = &location;
            }
            if (ruin && endgame) {
                const auto &ruinPosition = ruin->sourcePosition->components;
                const auto &endgamePosition = endgame->sourcePosition->components;
                double lengthSquared = 0.0;
                for (std::size_t axis = 0; axis < sourceRotationAxisOrigin_.size(); ++axis) {
                    sourceRotationAxisOrigin_[axis] = ruinPosition[axis];
                    sourceRotationAxisDirection_[axis] = endgamePosition[axis] - ruinPosition[axis];
                    lengthSquared += sourceRotationAxisDirection_[axis] * sourceRotationAxisDirection_[axis];
                }
                if (lengthSquared > 0.0) {
                    const double inverseLength = 1.0 / std::sqrt(lengthSquared);
                    for (auto &component : sourceRotationAxisDirection_) component *= inverseLength;
                    rotateSourceSystem_ = true;
                }
            }
        }
    }

    bool hasPoint = false;
    double minX = 0.0, maxX = 0.0, minY = 0.0, maxY = 0.0;
    for (const auto &location : worldMap_->locations) {
        if (location.systemId != *currentSystemId_ || !isSystemMapLocation(location.kind)
            || !sourcePoint(location)) continue;
        const auto point = mapPoint(location);
        if (!hasPoint) {
            minX = maxX = point.x();
            minY = maxY = point.y();
            hasPoint = true;
        } else {
            minX = std::min(minX, point.x()); maxX = std::max(maxX, point.x());
            minY = std::min(minY, point.y()); maxY = std::max(maxY, point.y());
        }
    }
    if (hasPoint) {
        sourcePositionBounds_ = QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
        hasSourcePositions_ = true;
    }
}

bool PyroMapWidget::showingSourceSystem() const
{
    return worldMap_ && currentSystemId_ && hasSourcePositions_;
}

QPointF PyroMapWidget::toMapPosition(const QPointF &screenPosition) const
{
    constexpr double WorldWidth = 1000.0;
    constexpr double WorldHeight = 720.0;
    const double scale = std::min((width() - 72.0) / WorldWidth,
                                  (height() - 72.0) / WorldHeight) * zoom_;
    if (scale <= 0.0) {
        return {};
    }
    const QPointF center = rect().center() + panOffset_;
    const QPointF relative = screenPosition - center;
    return QPointF(relative.x() / (WorldWidth * scale) + 0.5,
                   relative.y() / (WorldHeight * scale) + 0.5);
}

const pyro::core::Station *PyroMapWidget::stationAt(const QPointF &position) const
{
    constexpr double HitRadius = 16.0;
    const auto &stations = pyro::core::pyroStations();
    bool sourcePyro = false;
    if (showingSourceSystem() && worldMap_ && currentSystemId_) {
        const auto system = std::find_if(worldMap_->systems.begin(), worldMap_->systems.end(),
            [this](const auto &candidate) { return candidate.id == *currentSystemId_; });
        if (system == worldMap_->systems.end()) return nullptr;
        QString name = QString::fromStdString(system->name).trimmed().toCaseFolded();
        if (name.endsWith(QStringLiteral(" system"))) name.chop(7);
        if (name != QStringLiteral("pyro")) return nullptr;
        sourcePyro = true;
    }
    for (auto station = stations.rbegin(); station != stations.rend(); ++station) {
        if (sourcePyro) {
            const auto mapped = std::find_if(worldMap_->locations.begin(), worldMap_->locations.end(),
                [&](const auto &location) {
                    return location.systemId == *currentSystemId_
                        && legacyPyroStationId(location) == std::optional<pyro::core::EntityId>{station->id};
                });
            if (mapped == worldMap_->locations.end()) continue;
        }
        if (QLineF(toScreen(*station), position).length() <= HitRadius) {
            return &*station;
        }
    }
    return nullptr;
}

const pyro::core::WorldLocation *PyroMapWidget::contractLocationAt(const QPointF &position) const
{
    if (!showingSourceSystem() || !worldMap_ || !currentSystemId_) return nullptr;
    constexpr double HitRadius = 17.0;
    const pyro::core::WorldLocation *nearest = nullptr;
    double nearestDistance = HitRadius;
    for (const auto &location : worldMap_->locations) {
        if (location.systemId != *currentSystemId_ || !sourcePoint(location)) continue;
        const auto kind = location.kind;
        if (!isStationKind(kind)) continue;
        const double distance = QLineF(toScreen(location), position).length();
        if (distance < nearestDistance) {
            nearest = &location;
            nearestDistance = distance;
        }
    }
    return nearest;
}

void PyroMapWidget::showContractLocationEditor(
    const pyro::core::WorldLocation &location, const QPointF &position)
{
    if (!contractLocationEditor_) {
        contractLocationEditor_ = new QFrame(this);
        contractLocationEditor_->setObjectName(QStringLiteral("contractLocationEditor"));
        contractLocationEditor_->setFixedWidth(280);
        contractLocationEditor_->setStyleSheet(QStringLiteral(
            "QFrame#contractLocationEditor { background: #102536; border: 1px solid #65c9e8; border-radius: 8px; }"
            "QLabel { color: #e7f2f7; border: none; }"
            "QPushButton { color: #e7f2f7; background: #244356; border: 1px solid #46677a; border-radius: 4px; padding: 5px 8px; font-size: 13px; font-weight: 700; }"));
        auto *layout = new QVBoxLayout(contractLocationEditor_);
        layout->setContentsMargins(10, 8, 10, 9);
        contractLocationEditorTitle_ = new QLabel(contractLocationEditor_);
        contractLocationEditorTitle_->setWordWrap(true);
        layout->addWidget(contractLocationEditorTitle_);
        layout->addWidget(new QLabel(tr("Applies to the selected contract helper row."),
                                     contractLocationEditor_));
        auto *pickup = new QPushButton(tr("Use for contract pickup"), contractLocationEditor_);
        auto *dropoff = new QPushButton(tr("Use for contract dropoff"), contractLocationEditor_);
        layout->addWidget(pickup);
        layout->addWidget(dropoff);
        connect(pickup, &QPushButton::clicked, this, [this] {
            if (contractLocationEditorId_)
                emit contractEndpointAssignmentRequested(
                    QString::fromStdString(*contractLocationEditorId_), false);
        });
        connect(dropoff, &QPushButton::clicked, this, [this] {
            if (contractLocationEditorId_)
                emit contractEndpointAssignmentRequested(
                    QString::fromStdString(*contractLocationEditorId_), true);
        });
    }
    stationCountEditor_->hide();
    contractLocationEditorId_ = location.id;
    QString displayName = QString::fromStdString(location.name);
    if (worldMap_) {
        const auto system = std::find_if(worldMap_->systems.begin(), worldMap_->systems.end(),
            [&](const auto &candidate) { return candidate.id == location.systemId; });
        if (system != worldMap_->systems.end())
            displayName += QStringLiteral(" — ") + QString::fromStdString(system->name);
    }
    contractLocationEditorTitle_->setText(displayName);
    contractLocationEditor_->adjustSize();
    const int x = std::clamp(static_cast<int>(position.x()) + 12, 8,
        std::max(8, width() - contractLocationEditor_->width() - 8));
    const int y = std::clamp(static_cast<int>(position.y()) + 12, 8,
        std::max(8, height() - contractLocationEditor_->height() - 8));
    contractLocationEditor_->move(x, y);
    contractLocationEditor_->show();
    contractLocationEditor_->raise();
}

void PyroMapWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    QLinearGradient background(rect().topLeft(), rect().bottomRight());
    background.setColorAt(0.0, QColor{"#081521"});
    background.setColorAt(0.55, QColor{"#0c2030"});
    background.setColorAt(1.0, QColor{"#101827"});
    painter.fillRect(rect(), background);

    const QPointF center = rect().center() + panOffset_;
    painter.save();
    painter.translate(center);
    painter.scale(zoom_, zoom_);
    if (!showingSourceSystem()) {
        painter.setPen(QPen(QColor{255, 255, 255, 15}, 1.0));
        for (int ring = 0; ring < 4; ++ring) {
            const double diameter = 180.0 + ring * 155.0;
            painter.drawEllipse(QRectF(-diameter * 1.1, -diameter * 0.58,
                                       diameter * 2.2, diameter * 1.16));
        }
    }

    painter.setPen(Qt::NoPen);
    for (int star = 0; star < 85; ++star) {
        const int x = (star * 173 + 47) % std::max(1, width());
        const int y = (star * 97 + 31) % std::max(1, height());
        const int alpha = 32 + (star * 19) % 70;
        painter.setBrush(QColor{185, 218, 243, alpha});
        painter.drawEllipse(QPointF(x - center.x(), y - center.y()),
                           star % 9 == 0 ? 1.5 : 0.8,
                           star % 9 == 0 ? 1.5 : 0.8);
    }
    painter.restore();

    painter.setPen(QColor{"#8fa6b8"});
    painter.setFont(QFont(font().family(), 9, QFont::DemiBold));
    QString systemName = QStringLiteral("PYRO SYSTEM");
    if (worldMap_ && currentSystemId_) {
        const auto system = std::find_if(worldMap_->systems.begin(), worldMap_->systems.end(),
            [this](const auto &candidate) { return candidate.id == *currentSystemId_; });
        if (system != worldMap_->systems.end()) systemName = QString::fromStdString(system->name).toUpper();
    }
    painter.drawText(rect().adjusted(18, 12, -18, -12),
                     Qt::AlignLeft | Qt::AlignTop,
                     stationEditingEnabled_
                         ? tr("POSITION EDITOR ENABLED  ·  DRAG STATIONS, THEN SAVE LAYOUT")
                         : (routePlan_ ? tr("%1  ·  %2").arg(routePlanLabel_, systemName)
                                        : tr("%1  ·  POSITIONS ARE DISPLAY-ONLY").arg(systemName)));

    if (showingSourceSystem()) {
        drawSourceSystem(painter);
    } else {
        drawRoutePlan(painter);
        drawStations(painter);
    }
}

void PyroMapWidget::drawSourceSystem(QPainter &painter) const
{
    if (!worldMap_ || !currentSystemId_ || !hasSourcePositions_) return;
    std::map<pyro::core::EntityId, const pyro::core::WorldLocation *> locationsById;
    std::vector<const pyro::core::WorldLocation *> locations;
    const pyro::core::WorldLocation *star = nullptr;
    for (const auto &location : worldMap_->locations) {
        if (location.systemId != *currentSystemId_ || !isSystemMapLocation(location.kind)
            || !sourcePoint(location)) continue;
        locations.push_back(&location);
        locationsById.emplace(location.id, &location);
        if (location.kind == pyro::core::WorldLocationKind::Star && star == nullptr) star = &location;
    }
    if (locations.empty()) return;

    const QPointF fallbackCenter = rect().center() + panOffset_;
    const QPointF starPoint = star ? toScreen(*star) : fallbackCenter;
    const QPointF starSource = star && sourcePoint(*star)
        ? mapPoint(*star) : mapPoint(*locations.front());
    const double spanX = std::max(1.0, sourcePositionBounds_.width());
    const double spanY = std::max(1.0, sourcePositionBounds_.height());
    const double worldExtent = std::max(spanX, spanY);
    const double displayScale = std::min((width() - 96.0) / spanX,
                                         (height() - 96.0) / spanY) * zoom_;

    struct OrbitRing {
        pyro::core::EntityId centerId;
        QPointF center;
        double radius = 0.0;
        bool station = false;
    };
    std::vector<OrbitRing> rings;
    const auto parentCenterFor = [&](const pyro::core::WorldLocation &location) {
        const auto parent = location.parentLocationId
            ? locationsById.find(*location.parentLocationId) : locationsById.end();
        if (parent != locationsById.end()
            && (parent->second->kind == pyro::core::WorldLocationKind::Planet
                || parent->second->kind == pyro::core::WorldLocationKind::Moon
                || parent->second->kind == pyro::core::WorldLocationKind::Star)) {
            return parent->second;
        }
        return star;
    };
    constexpr double MoonDetailZoomThreshold = 20.0;
    constexpr double MoonParentFocusRadiusRatio = 0.14;
    const auto moonDetailActive = [&](const pyro::core::WorldLocation &moon) {
        if (moon.kind != pyro::core::WorldLocationKind::Moon
            || zoom_ < MoonDetailZoomThreshold || !moon.parentLocationId) return false;
        const auto parent = locationsById.find(*moon.parentLocationId);
        if (parent == locationsById.end()
            || (parent->second->kind != pyro::core::WorldLocationKind::Planet
                && parent->second->kind != pyro::core::WorldLocationKind::Moon)) return false;
        const double focusRadius = std::min(width(), height()) * MoonParentFocusRadiusRatio;
        return QLineF(toScreen(*parent->second), rect().center()).length() <= focusRadius;
    };
    for (const auto *location : locations) {
        if (location->kind != pyro::core::WorldLocationKind::Planet
            && location->kind != pyro::core::WorldLocationKind::Moon) continue;
        if (location->kind == pyro::core::WorldLocationKind::Moon && !moonDetailActive(*location)) continue;
        const auto *center = parentCenterFor(*location);
        const QPointF centerPosition = center && sourcePoint(*center) ? mapPoint(*center) : starSource;
        const double radius = QLineF(centerPosition, mapPoint(*location)).length();
        if (radius > worldExtent * 0.001) {
            rings.push_back({center ? center->id : QStringLiteral("system-center").toStdString(),
                center ? toScreen(*center) : starPoint, radius, false});
        }
    }

    constexpr double StationOrbitRingSeparationRatio = 0.035;
    std::set<std::pair<pyro::core::EntityId, long long>> emittedStationRings;
    for (const auto *location : locations) {
        if (!isStationKind(location->kind)) continue;
        const auto *center = parentCenterFor(*location);
        const QPointF centerPosition = center && sourcePoint(*center) ? mapPoint(*center) : starSource;
        const double radius = QLineF(centerPosition, mapPoint(*location)).length();
        const pyro::core::EntityId centerId = center ? center->id
            : QStringLiteral("system-center").toStdString();
        const bool nearExisting = std::any_of(rings.begin(), rings.end(),
            [&](const OrbitRing &ring) {
                return ring.centerId == centerId
                    && std::abs(ring.radius - radius) <= worldExtent * StationOrbitRingSeparationRatio;
            });
        const auto radiusKey = static_cast<long long>(std::llround(radius / std::max(1.0, worldExtent * 0.01)));
        if (!nearExisting && emittedStationRings.emplace(centerId, radiusKey).second) {
            rings.push_back({centerId, center ? toScreen(*center) : starPoint, radius, true});
        }
    }

    painter.save();
    for (const auto &ring : rings) {
        const double radiusPx = ring.radius * displayScale;
        if (radiusPx < 10.0 || radiusPx > std::max(width(), height()) * 2.0) continue;
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(ring.station ? QColor{176, 202, 217, 22} : QColor{177, 210, 230, 42},
                            ring.station ? 1.0 : 1.2, Qt::SolidLine));
        painter.drawEllipse(ring.center, radiusPx, radiusPx);
    }
    painter.restore();

    // Keep active Pyro route lines below the imported markers and labels.
    drawRoutePlan(painter);

    std::stable_sort(locations.begin(), locations.end(), [](const auto *left, const auto *right) {
        const auto rank = [](pyro::core::WorldLocationKind kind) {
            if (isStationKind(kind) || kind == pyro::core::WorldLocationKind::Planet) return 0;
            if (kind == pyro::core::WorldLocationKind::Star) return 1;
            if (kind == pyro::core::WorldLocationKind::Moon) return 2;
            if (kind == pyro::core::WorldLocationKind::JumpPoint) return 3;
            return 4;
        };
        return rank(left->kind) < rank(right->kind);
    });
    std::vector<QRectF> occupiedLabels;
    for (const auto *location : locations) {
        using pyro::core::WorldLocationKind;
        if (location->kind == WorldLocationKind::Moon && !moonDetailActive(*location)) continue;
        const bool celestial = location->kind == WorldLocationKind::Star
            || location->kind == WorldLocationKind::Planet
            || location->kind == WorldLocationKind::Moon
            || location->kind == WorldLocationKind::AsteroidBelt;
        const bool station = isStationKind(location->kind);
        const bool endpoint = false;
        if (!celestial && !station && !endpoint) continue;

        const QPointF position = toScreen(*location);
        const double radius = location->kind == WorldLocationKind::Star ? 10.0
            : location->kind == WorldLocationKind::Planet ? 7.0
            : location->kind == WorldLocationKind::Moon ? 5.0
            : station ? 5.0 : endpoint ? 5.5 : 3.0;
        const QColor dotColor = location->kind == WorldLocationKind::Star ? QColor{"#ffd582"}
            : endpoint ? QColor{"#ffbd68"}
            : station ? QColor{"#75dafa"} : QColor{"#9ec9e0"};
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor{94, 210, 255, 35});
        painter.drawEllipse(position, radius + 7.0, radius + 7.0);
        painter.setBrush(dotColor);
        painter.drawEllipse(position, radius, radius);

        const QString label = QString::fromStdString(location->name);
        const QFont labelFont(font().family(), celestial || station ? 9 : 8,
                              location->kind == WorldLocationKind::Star
                                  ? QFont::Bold : QFont::Medium);
        painter.setFont(labelFont);
        const QFontMetricsF metrics(labelFont);
        const double labelWidth = std::min(280.0, metrics.horizontalAdvance(label) + 2.0);
        const double labelHeight = metrics.height() + 2.0;
        const double baseOffset = radius + 7.0;
        const std::array<QPointF, 8> directions{
            QPointF{1.0, -0.5}, QPointF{1.0, 0.5}, QPointF{-1.0, -0.5}, QPointF{-1.0, 0.5},
            QPointF{0.0, -1.0}, QPointF{0.0, 1.0}, QPointF{1.0, 0.0}, QPointF{-1.0, 0.0}};
        QRectF labelRect;
        bool placed = false;
        for (int ring = 0; ring < 10 && !placed; ++ring) {
            const double offset = baseOffset + ring * (labelHeight + 4.0);
            for (const auto &direction : directions) {
                double x = position.x() + direction.x() * offset;
                double y = position.y() + direction.y() * offset - labelHeight / 2.0;
                if (direction.x() < -0.1) x -= labelWidth;
                if (std::abs(direction.x()) < 0.1) x -= labelWidth / 2.0;
                x = std::clamp(x, rect().left() + 4.0,
                               std::max(rect().left() + 4.0, rect().right() - labelWidth - 4.0));
                y = std::clamp(y, rect().top() + 4.0,
                               std::max(rect().top() + 4.0, rect().bottom() - labelHeight - 4.0));
                const QRectF candidate(x, y, labelWidth, labelHeight);
                const bool collides = std::any_of(occupiedLabels.cbegin(), occupiedLabels.cend(),
                    [&candidate](const QRectF &occupied) {
                        return candidate.adjusted(-2.0, -1.0, 2.0, 1.0).intersects(occupied);
                    });
                if (!collides) {
                    labelRect = candidate;
                    placed = true;
                    break;
                }
            }
        }
        if (placed) {
            occupiedLabels.push_back(labelRect.adjusted(-2.0, -1.0, 2.0, 1.0));
            painter.setPen(QColor{"#e0e9ef"});
            painter.drawText(labelRect, Qt::AlignCenter, label);
        }
    }
}

void PyroMapWidget::drawRoutePlan(QPainter &painter) const
{
    if (!routePlan_) return;

    const auto sourceLocationForId = [&](const pyro::core::EntityId &id)
        -> const pyro::core::WorldLocation * {
        if (!worldMap_) return nullptr;
        const auto exact = std::find_if(worldMap_->locations.begin(), worldMap_->locations.end(),
            [&](const auto &location) { return location.id == id; });
        if (exact != worldMap_->locations.end()) return &*exact;
        const auto alias = std::find_if(worldMap_->locations.begin(), worldMap_->locations.end(),
            [&](const auto &location) { return legacyPyroStationId(location) == id; });
        return alias == worldMap_->locations.end() ? nullptr : &*alias;
    };
    const auto sourceRoutePoint = [&](const pyro::core::EntityId &id)
        -> std::optional<QPointF> {
        const auto *location = sourceLocationForId(id);
        if (location == nullptr) return std::nullopt;
        if (location->kind == pyro::core::WorldLocationKind::LandingZone
            || location->kind == pyro::core::WorldLocationKind::SurfaceLocation) {
            if (!worldMap_) return std::nullopt;
            auto parentId = location->parentLocationId;
            const pyro::core::WorldLocation *body = nullptr;
            while (parentId) {
                const auto parent = std::find_if(worldMap_->locations.begin(), worldMap_->locations.end(),
                    [&](const auto &candidate) { return candidate.id == *parentId; });
                if (parent == worldMap_->locations.end()) break;
                if (parent->kind == pyro::core::WorldLocationKind::Planet
                    || parent->kind == pyro::core::WorldLocationKind::Moon) {
                    body = &*parent;
                    break;
                }
                parentId = parent->parentLocationId;
            }
            if (body == nullptr) return std::nullopt;
            location = body;
        }
        if (!currentSystemId_ || location->systemId != *currentSystemId_ || !sourcePoint(*location))
            return std::nullopt;
        return toScreen(*location);
    };
    const auto routePoint = [&](const pyro::core::EntityId &id) -> std::optional<QPointF> {
        if (showingSourceSystem()) return sourceRoutePoint(id);
        const auto *station = findStation(id);
        return station ? std::optional<QPointF>{toScreen(*station)} : std::nullopt;
    };

    const auto &distances = pyro::core::pyroDistanceMatrix();
    for (std::size_t routeIndex = 0; routeIndex < routePlan_->shipRoutes.size(); ++routeIndex) {
        const auto &shipRoute = routePlan_->shipRoutes[routeIndex];
        const bool highlighted = !highlightedShipId_ || *highlightedShipId_ == shipRoute.shipId;
        std::vector<pyro::core::EntityId> routeIds;
        if (shipRoute.route.startingStationId) routeIds.push_back(*shipRoute.route.startingStationId);
        for (const auto &stop : shipRoute.route.stops) routeIds.push_back(stop.stationId);

        const QColor color = pyro::ui::routeColor(routeIndex);
        for (std::size_t leg = 1; leg < routeIds.size(); ++leg) {
            const auto startPoint = routePoint(routeIds[leg - 1]);
            const auto endPoint = routePoint(routeIds[leg]);
            if (!startPoint || !endPoint) {
                continue;
            }

            const QPointF start = *startPoint;
            const QPointF end = *endPoint;
            QLineF line(start, end);
            if (line.length() < 1.0) {
                continue;
            }

            QColor legColor = color;
            if (!highlighted) {
                legColor.setAlpha(58);
            }
            painter.setPen(QPen(legColor, highlighted ? 2.8 : 1.4, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(line);
            drawArrowHead(painter, start, end, legColor);

            const auto distance = distances.distanceBetween(routeIds[leg - 1], routeIds[leg]);
            if (showingSourceSystem() && !distance) continue;
            const QString label = distance
                ? QString::fromStdString(pyro::core::formatDistanceGm(*distance))
                : tr("n/a");
            const QPointF middle = line.pointAt(0.5) + QPointF(0.0, -10.0);
            const QRectF labelRect(middle.x() - 30.0, middle.y() - 11.0, 60.0, 20.0);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor{5, 14, 23, 220});
            painter.drawRoundedRect(labelRect, 5.0, 5.0);
            painter.setPen(legColor.lighter(115));
            painter.setFont(QFont(font().family(), 8, QFont::DemiBold));
            painter.drawText(labelRect, Qt::AlignCenter, label);
        }

        if (showingSourceSystem()) {
            for (const auto &stop : shipRoute.route.stops) {
                const auto *location = sourceLocationForId(stop.stationId);
                if (location == nullptr
                    || (location->kind != pyro::core::WorldLocationKind::LandingZone
                        && location->kind != pyro::core::WorldLocationKind::SurfaceLocation)) continue;
                const auto point = sourceRoutePoint(stop.stationId);
                if (!point) continue;
                const auto label = QString::fromStdString(location->name);
                const QRectF labelRect(point->x() + 10.0, point->y() - 23.0,
                                       std::min(220.0, static_cast<double>(label.size()) * 8.0 + 14.0), 20.0);
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor{5, 14, 23, 230});
                painter.drawRoundedRect(labelRect, 4.0, 4.0);
                painter.setPen(color.lighter(125));
                painter.setFont(QFont(font().family(), 8, QFont::DemiBold));
                painter.drawText(labelRect, Qt::AlignCenter, label);
            }
        }
    }
}

void PyroMapWidget::drawStations(QPainter &painter) const
{
    for (const auto &station : pyro::core::pyroStations()) {
        const QPointF position = toScreen(station);
        const bool selected = selectedStationId_ && *selectedStationId_ == station.id;
        const bool hovered = hoveredStationId_ && *hoveredStationId_ == station.id;
        const double radius = selected ? 8.5 : (hovered ? 7.5 : 6.0);

        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor{94, 210, 255, selected || hovered ? 55 : 28});
        painter.drawEllipse(position, radius + 8.0, radius + 8.0);
        painter.setBrush(selected ? QColor{"#fff1a8"} : QColor{"#75dafa"});
        painter.drawEllipse(position, radius, radius);
        painter.setPen(QPen(QColor{"#07131d"}, 1.6));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(position, radius, radius);

        const QRectF labelRect(position.x() + 11.0, position.y() - 11.0, 190.0, 22.0);
        painter.setPen(QColor{"#e0e9ef"});
        painter.setFont(QFont(font().family(), 9, selected ? QFont::Bold : QFont::Medium));
        painter.drawText(labelRect, Qt::AlignLeft | Qt::AlignVCenter,
                         QString::fromStdString(station.name));

        const auto pickup = pickupCounts_.countsByStation.find(station.id);
        const auto dropoff = dropoffCounts_.countsByStation.find(station.id);
        const int pickupCount = pickup == pickupCounts_.countsByStation.end() ? 0 : pickup->second;
        const int dropoffCount = dropoff == dropoffCounts_.countsByStation.end() ? 0 : dropoff->second;
        if (pickupCount > 0 || dropoffCount > 0) {
            const QString countLabel = tr("P %1  ·  D %2").arg(pickupCount).arg(dropoffCount);
            const QRectF countRect(position.x() + 11.0, position.y() + 7.0,
                                   88.0, 17.0);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor{5, 14, 23, 220});
            painter.drawRoundedRect(countRect, 4.0, 4.0);
            painter.setPen(QColor{"#b9dbe8"});
            painter.setFont(QFont(font().family(), 7, QFont::DemiBold));
            painter.drawText(countRect, Qt::AlignCenter, countLabel);
        }
    }
}

void PyroMapWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    if (stationCountEditor_->isVisible()) {
        const QRectF popupBounds(stationCountEditor_->geometry());
        const qreal horizontalMargin = popupBounds.width() * 0.1;
        const qreal verticalMargin = popupBounds.height() * 0.1;
        const QRectF dismissalBounds = popupBounds.adjusted(
            -horizontalMargin, -verticalMargin, horizontalMargin, verticalMargin);
        if (!dismissalBounds.contains(event->position())) {
            stationCountEditor_->hide();
        }
    }
    if (contractLocationEditor_ && contractLocationEditor_->isVisible()) {
        const QRectF popupBounds(contractLocationEditor_->geometry());
        const QRectF dismissalBounds = popupBounds.adjusted(
            -popupBounds.width() * 0.1, -popupBounds.height() * 0.1,
             popupBounds.width() * 0.1,  popupBounds.height() * 0.1);
        if (!dismissalBounds.contains(event->position())) contractLocationEditor_->hide();
    }

    if (const auto *station = stationAt(event->position())) {
        if (stationEditingEnabled_) {
            draggingStationId_ = station->id;
            selectedStationId_ = station->id;
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        selectedStationId_ = station->id;
        hoveredStationId_ = station->id;
        emit stationSelected(QString::fromStdString(station->id),
                             QString::fromStdString(station->name));
        showStationCountEditor(*station);
        QToolTip::showText(event->globalPosition().toPoint(),
                           tr("%1\nTravel distances are shown per route leg.")
                               .arg(QString::fromStdString(station->name)), this);
        update();
        positionStationCountEditor();
        event->accept();
        return;
    }

    if (const auto *location = contractLocationAt(event->position())) {
        selectedStationId_.reset();
        hoveredStationId_.reset();
        showContractLocationEditor(*location, event->position());
        event->accept();
        return;
    }

    dragging_ = true;
    lastMousePosition_ = event->position();
    setCursor(Qt::ClosedHandCursor);
    event->accept();
}

void PyroMapWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && showingSourceSystem() && worldMap_) {
        const pyro::core::WorldLocation *nearestBody = nullptr;
        double nearestDistance = 18.0;
        for (const auto &location : worldMap_->locations) {
            if (location.systemId != *currentSystemId_
                || (location.kind != pyro::core::WorldLocationKind::Planet
                    && location.kind != pyro::core::WorldLocationKind::Moon)
                || !sourcePoint(location)) continue;
            const double distance = QLineF(toScreen(location), event->position()).length();
            if (distance < nearestDistance) {
                nearestDistance = distance;
                nearestBody = &location;
            }
        }
        if (nearestBody != nullptr) {
            PlanetaryBodyView view(*worldMap_, *nearestBody,
                [this](const QString &locationId, bool dropoff) {
                    emit contractEndpointAssignmentRequested(locationId, dropoff);
                }, this);
            view.exec();
            event->accept();
            return;
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void PyroMapWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (draggingStationId_) {
        QPointF mapPosition = toMapPosition(event->position());
        mapPosition.setX(std::clamp(mapPosition.x(), 0.0, 1.0));
        mapPosition.setY(std::clamp(mapPosition.y(), 0.0, 1.0));
        stationPositions_[*draggingStationId_] = mapPosition;
        if (const auto *station = findStation(*draggingStationId_)) {
            emit stationPositionChanged(QString::fromStdString(station->name),
                                        mapPosition.x(), mapPosition.y());
        }
        update();
        event->accept();
        return;
    }
    if (dragging_) {
        panOffset_ += event->position() - lastMousePosition_;
        lastMousePosition_ = event->position();
        positionStationCountEditor();
        update();
        event->accept();
        return;
    }

    const auto *station = stationAt(event->position());
    const std::optional<pyro::core::EntityId> hovered = station
        ? std::optional<pyro::core::EntityId>{station->id} : std::nullopt;
    if (hovered != hoveredStationId_) {
        hoveredStationId_ = hovered;
        setCursor(station ? Qt::PointingHandCursor : Qt::OpenHandCursor);
        if (station) {
            QToolTip::showText(event->globalPosition().toPoint(),
                               tr("%1\nClick to select").arg(QString::fromStdString(station->name)), this);
        } else {
            QToolTip::hideText();
        }
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void PyroMapWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && draggingStationId_) {
        draggingStationId_.reset();
        setCursor(stationEditingEnabled_ ? Qt::CrossCursor : Qt::OpenHandCursor);
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && dragging_) {
        dragging_ = false;
        setCursor(stationAt(event->position()) ? Qt::PointingHandCursor : Qt::OpenHandCursor);
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void PyroMapWidget::wheelEvent(QWheelEvent *event)
{
    const double zoomStep = event->angleDelta().y() > 0 ? 1.15 : (1.0 / 1.15);
    const double newZoom = std::clamp(zoom_ * zoomStep, 0.45, 50.0);
    const double zoomRatio = newZoom / zoom_;
    const QPointF cursorFromCenter = event->position() - rect().center();
    panOffset_ = panOffset_ * zoomRatio + cursorFromCenter * (1.0 - zoomRatio);
    zoom_ = newZoom;
    positionStationCountEditor();
    update();
    event->accept();
}

void PyroMapWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    positionStationCountEditor();
}

void PyroMapWidget::leaveEvent(QEvent *event)
{
    if (!dragging_ && !draggingStationId_ && hoveredStationId_) {
        hoveredStationId_.reset();
        QToolTip::hideText();
        update();
    }
    QWidget::leaveEvent(event);
}
