#include "UI/Map/PyroMapWidget.h"

#include "Core/World/DistanceMatrix.h"
#include "Core/World/PyroWorld.h"
#include "UI/Map/RouteColorPalette.h"

#include <QDir>
#include <QFileDialog>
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
#include <QToolTip>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QResizeEvent>

#include <algorithm>
#include <cmath>
#include <limits>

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
    stationCountEditor_->hide();

    connect(closeEditor, &QPushButton::clicked, stationCountEditor_, &QWidget::hide);
    connect(pickupDown, &QPushButton::clicked, stationPickupCount_, [this] { stationPickupCount_->setValue(std::max(0, stationPickupCount_->value() - 1)); });
    connect(pickupUp, &QPushButton::clicked, stationPickupCount_, [this] { stationPickupCount_->stepUp(); });
    connect(dropoffDown, &QPushButton::clicked, stationDropoffCount_, [this] { stationDropoffCount_->setValue(std::max(0, stationDropoffCount_->value() - 1)); });
    connect(dropoffUp, &QPushButton::clicked, stationDropoffCount_, [this] { stationDropoffCount_->stepUp(); });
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
    for (auto station = stations.rbegin(); station != stations.rend(); ++station) {
        if (QLineF(toScreen(*station), position).length() <= HitRadius) {
            return &*station;
        }
    }
    return nullptr;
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
    painter.setPen(QPen(QColor{255, 255, 255, 15}, 1.0));
    for (int ring = 0; ring < 4; ++ring) {
        const double diameter = 180.0 + ring * 155.0;
        painter.drawEllipse(QRectF(-diameter * 1.1, -diameter * 0.58,
                                   diameter * 2.2, diameter * 1.16));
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
    painter.drawText(rect().adjusted(18, 12, -18, -12),
                     Qt::AlignLeft | Qt::AlignTop,
                     stationEditingEnabled_
                         ? tr("POSITION EDITOR ENABLED  ·  DRAG STATIONS, THEN SAVE LAYOUT")
                         : (routePlan_ ? tr("%1  ·  DISTANCES USE STORED Gm VALUES").arg(routePlanLabel_)
                                        : tr("PYRO SYSTEM  ·  COORDINATES ARE FOR DISPLAY ONLY")));

    drawRoutePlan(painter);
    drawStations(painter);
}

void PyroMapWidget::drawRoutePlan(QPainter &painter) const
{
    if (!routePlan_) {
        return;
    }

    const auto &distances = pyro::core::pyroDistanceMatrix();
    for (std::size_t routeIndex = 0; routeIndex < routePlan_->shipRoutes.size(); ++routeIndex) {
        const auto &shipRoute = routePlan_->shipRoutes[routeIndex];
        const bool highlighted = !highlightedShipId_ || *highlightedShipId_ == shipRoute.shipId;
        std::vector<const pyro::core::Station *> routeStations;
        if (shipRoute.route.startingStationId) {
            routeStations.push_back(findStation(*shipRoute.route.startingStationId));
        }
        for (const auto &stop : shipRoute.route.stops) {
            routeStations.push_back(findStation(stop.stationId));
        }

        const QColor color = pyro::ui::routeColor(routeIndex);
        for (std::size_t leg = 1; leg < routeStations.size(); ++leg) {
            const auto *from = routeStations[leg - 1];
            const auto *to = routeStations[leg];
            if (from == nullptr || to == nullptr) {
                continue;
            }

            const QPointF start = toScreen(*from);
            const QPointF end = toScreen(*to);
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

            const auto distance = distances.distanceBetween(from->id, to->id);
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

    dragging_ = true;
    lastMousePosition_ = event->position();
    setCursor(Qt::ClosedHandCursor);
    event->accept();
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
    zoom_ = std::clamp(zoom_ * zoomStep, 0.45, 5.0);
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
