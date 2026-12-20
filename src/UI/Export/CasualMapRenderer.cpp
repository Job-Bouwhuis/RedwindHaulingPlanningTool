#include "UI/Export/CasualMapRenderer.h"

#include "Core/World/DistanceMatrix.h"
#include "Core/World/PyroWorld.h"
#include "UI/Map/RouteColorPalette.h"

#include <QLinearGradient>
#include <QLineF>
#include <QPainter>
#include <QPolygonF>
#include <QStringList>

#include <algorithm>

namespace pyro::ui {
namespace {

const pyro::core::Station *findStation(const pyro::core::EntityId &id)
{
    for (const auto &station : pyro::core::pyroStations()) {
        if (station.id == id) {
            return &station;
        }
    }
    return nullptr;
}

const pyro::core::Ship *findShip(const pyro::core::Fleet &fleet,
                                 const pyro::core::EntityId &id)
{
    const auto ship = std::find_if(fleet.ships.begin(), fleet.ships.end(),
        [&id](const auto &candidate) { return candidate.id == id; });
    return ship == fleet.ships.end() ? nullptr : &*ship;
}

QPointF mapPoint(const pyro::core::Station &station, const QRectF &mapBounds)
{
    constexpr double WorldWidth = 1000.0;
    constexpr double WorldHeight = 720.0;
    const double scale = std::min((mapBounds.width() - 72.0) / WorldWidth,
                                  (mapBounds.height() - 72.0) / WorldHeight);
    return mapBounds.center() + QPointF((station.mapX - 0.5) * WorldWidth * scale,
                                        (station.mapY - 0.5) * WorldHeight * scale);
}

void drawArrow(QPainter &painter, const QPointF &start, const QPointF &end, const QColor &color)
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

QImage CasualMapRenderer::render(const pyro::core::Fleet &fleet,
                                 const pyro::core::CasualFleetPlanResult &plan,
                                 QSize requestedSize) const
{
    int requiredHeight = 430
        + static_cast<int>(plan.routePlan.unassignedContractsByStation.size()) * 36;
    for (const auto &route : plan.routePlan.shipRoutes) {
        requiredHeight += 110 + static_cast<int>(route.route.stops.size()) * 28;
    }
    const int width = std::max(1600, requestedSize.width());
    const int height = std::max({1000, requestedSize.height(), requiredHeight});
    QImage image(QSize{width, height}, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor{"#081521"});

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QLinearGradient background(0, 0, width, height);
    background.setColorAt(0.0, QColor{"#081521"});
    background.setColorAt(0.55, QColor{"#0c2030"});
    background.setColorAt(1.0, QColor{"#101827"});
    painter.fillRect(image.rect(), background);

    painter.setPen(QColor{"#e8f0f5"});
    painter.setFont(QFont(QStringLiteral("sans-serif"), 34, QFont::Bold));
    painter.drawText(QRectF(70, 38, width - 140, 55), Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("PYRO SYSTEM — CASUAL ROUTE PLAN"));
    const QRectF mapBounds(55, 150, width * 0.70, height - 220);
    const QRectF legendBounds(width * 0.75, 145, width * 0.22, height - 195);
    painter.setPen(QPen(QColor{113, 172, 202, 35}, 2));
    painter.setBrush(QColor{5, 15, 23, 80});
    painter.drawRoundedRect(mapBounds, 24, 24);

    const QPointF mapCenter = mapBounds.center();
    painter.setPen(QPen(QColor{255, 255, 255, 15}, 1.0));
    painter.setBrush(Qt::NoBrush);
    for (int ring = 0; ring < 5; ++ring) {
        const double diameter = 180.0 + ring * 155.0;
        painter.drawEllipse(QRectF(mapCenter.x() - diameter * 1.1,
                                   mapCenter.y() - diameter * 0.58,
                                   diameter * 2.2, diameter * 1.16));
    }
    for (int star = 0; star < 85; ++star) {
        const int x = static_cast<int>(mapBounds.left()) + (star * 173 + 47) % std::max(1, static_cast<int>(mapBounds.width()));
        const int y = static_cast<int>(mapBounds.top()) + (star * 97 + 31) % std::max(1, static_cast<int>(mapBounds.height()));
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor{185, 218, 243, 32 + (star * 19) % 70});
        const double radius = star % 9 == 0 ? 1.5 : 0.8;
        painter.drawEllipse(QPointF(x, y), radius, radius);
    }

    const auto &distances = pyro::core::pyroDistanceMatrix();
    for (std::size_t routeIndex = 0; routeIndex < plan.routePlan.shipRoutes.size(); ++routeIndex) {
        const auto &shipRoute = plan.routePlan.shipRoutes[routeIndex];
        const QColor color = routeColor(routeIndex);
        std::vector<const pyro::core::Station *> routeStations;
        if (shipRoute.route.startingStationId) {
            routeStations.push_back(findStation(*shipRoute.route.startingStationId));
        }
        for (const auto &stop : shipRoute.route.stops) {
            routeStations.push_back(findStation(stop.stationId));
        }

        for (std::size_t legIndex = 1; legIndex < routeStations.size(); ++legIndex) {
            const auto *from = routeStations[legIndex - 1];
            const auto *to = routeStations[legIndex];
            if (from == nullptr || to == nullptr) {
                continue;
            }
            const QPointF start = mapPoint(*from, mapBounds);
            const QPointF end = mapPoint(*to, mapBounds);
            painter.setPen(QPen(color, 2.8, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(start, end);
            drawArrow(painter, start, end, color);

            const auto distance = distances.distanceBetween(from->id, to->id);
            const QString label = distance
                ? QString::fromStdString(pyro::core::formatDistanceGm(*distance))
                : QStringLiteral("n/a");
            const QPointF middle = QLineF(start, end).pointAt(0.5) + QPointF{0, -10};
            const QRectF labelRect(middle.x() - 30, middle.y() - 11, 60, 20);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor{4, 12, 20, 230});
            painter.drawRoundedRect(labelRect, 5, 5);
            painter.setPen(color.lighter(120));
            painter.setFont(QFont(QStringLiteral("sans-serif"), 8, QFont::DemiBold));
            painter.drawText(labelRect, Qt::AlignCenter, label);
        }
    }

    for (const auto &station : pyro::core::pyroStations()) {
        const QPointF point = mapPoint(station, mapBounds);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor{94, 210, 255, 28});
        painter.drawEllipse(point, 14, 14);
        painter.setBrush(QColor{"#75dafa"});
        painter.drawEllipse(point, 6, 6);
        painter.setPen(QPen(QColor{"#07131d"}, 1.6));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(point, 6, 6);

        bool isStart = false;
        for (const auto &shipRoute : plan.routePlan.shipRoutes) {
            if (shipRoute.route.startingStationId
                && *shipRoute.route.startingStationId == station.id) {
                isStart = true;
                break;
            }
        }
        if (isStart) {
            painter.setPen(QPen(QColor{"#ffd36a"}, 2.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(point, 15, 15);
        }

        painter.setPen(QColor{"#e2edf4"});
        painter.setFont(QFont(QStringLiteral("sans-serif"), 9, QFont::Medium));
        painter.drawText(QRectF(point.x() + 11, point.y() - 11, 190, 22),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QString::fromStdString(station.name));
    }

    painter.setPen(QPen(QColor{255, 211, 106}, 4));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(QPointF(mapBounds.left() + 36, mapBounds.bottom() - 40), 12, 12);
    painter.setPen(QColor{"#b9c9d4"});
    painter.setFont(QFont(QStringLiteral("sans-serif"), 13));
    painter.drawText(QRectF(mapBounds.left() + 56, mapBounds.bottom() - 58, 280, 36),
                     Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Ship starting location"));

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor{5, 15, 23, 165});
    painter.drawRoundedRect(legendBounds, 20, 20);
    painter.setPen(QColor{"#e8f0f5"});
    painter.setFont(QFont(QStringLiteral("sans-serif"), 23, QFont::Bold));
    painter.drawText(QRectF(legendBounds.left() + 28, legendBounds.top() + 22,
                            legendBounds.width() - 56, 38),
                     Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("FLEET PLAN"));

    painter.setFont(QFont(QStringLiteral("sans-serif"), 16));
    painter.setPen(QColor{"#b9c9d4"});
    const QString combinedDistance = plan.statistics.combinedDistanceGm
        ? QString::fromStdString(pyro::core::formatDistanceGm(*plan.statistics.combinedDistanceGm))
        : QStringLiteral("Unavailable — missing distance data");
    painter.drawText(QRectF(legendBounds.left() + 28, legendBounds.top() + 70,
                            legendBounds.width() - 56, 95),
        Qt::AlignLeft | Qt::AlignTop,
        QStringLiteral("Contracts assigned: %1 / %2\nCombined fleet distance: %3")
            .arg(plan.statistics.assignedContracts)
            .arg(plan.statistics.totalAvailableContracts)
            .arg(combinedDistance));

    qreal y = legendBounds.top() + 180;
    for (std::size_t routeIndex = 0; routeIndex < plan.routePlan.shipRoutes.size(); ++routeIndex) {
        const auto &shipRoute = plan.routePlan.shipRoutes[routeIndex];
        const auto *ship = findShip(fleet, shipRoute.shipId);
        const QString shipName = ship == nullptr || ship->name.empty()
            ? QString::fromStdString(shipRoute.shipId) : QString::fromStdString(ship->name);
        const QColor color = routeColor(routeIndex);
        painter.setPen(QPen(color, 5));
        painter.drawLine(QPointF(legendBounds.left() + 30, y + 14),
                         QPointF(legendBounds.left() + 68, y + 14));
        painter.setPen(QColor{"#f0f5f8"});
        painter.setFont(QFont(QStringLiteral("sans-serif"), 17, QFont::Bold));
        painter.drawText(QRectF(legendBounds.left() + 84, y, legendBounds.width() - 110, 30),
                         Qt::AlignLeft | Qt::AlignVCenter, shipName);
        y += 34;

        const auto individualDistance = plan.individualDistancesGm.find(shipRoute.shipId);
        const QString distanceText = individualDistance == plan.individualDistancesGm.end()
            ? QStringLiteral("Distance unavailable")
            : QString::fromStdString(pyro::core::formatDistanceGm(individualDistance->second));
        const auto *startStation = shipRoute.route.startingStationId
            ? findStation(*shipRoute.route.startingStationId) : nullptr;
        const QString startName = shipRoute.route.startingStationId
            ? (startStation ? QString::fromStdString(startStation->name)
                            : QString::fromStdString(*shipRoute.route.startingStationId))
            : QStringLiteral("not set");
        painter.setFont(QFont(QStringLiteral("sans-serif"), 14));
        painter.setPen(QColor{"#b9c9d4"});
        painter.drawText(QRectF(legendBounds.left() + 84, y, legendBounds.width() - 110, 28),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Start: %1 · %2").arg(startName, distanceText));
        y += 30;

        for (std::size_t stopIndex = 0; stopIndex < shipRoute.route.stops.size(); ++stopIndex) {
            const auto &stop = shipRoute.route.stops[stopIndex];
            const auto *station = findStation(stop.stationId);
            const QString name = station ? QString::fromStdString(station->name)
                                         : QString::fromStdString(stop.stationId);
            QString description = stop.kind == pyro::core::RouteStopKind::Pickup
                ? QStringLiteral("Pick up %1 contracts at %2")
                      .arg(stop.assignedContractCount).arg(name)
                : QStringLiteral("Drop off %1 pickup contracts at %2")
                      .arg(stop.assignedContractCount).arg(name);
            if (!stop.contractIds.empty()) {
                QStringList ids;
                for (const auto &id : stop.contractIds) ids.push_back(QString::fromStdString(id));
                description += QStringLiteral(" · %1").arg(ids.join(QStringLiteral(", ")));
            }
            painter.drawText(QRectF(legendBounds.left() + 96, y, legendBounds.width() - 122, 25),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             QStringLiteral("%1. %2").arg(stopIndex + 1).arg(description));
            y += 26;
        }
        y += 20;
    }

    if (!plan.routePlan.unassignedContractsByStation.empty()) {
        painter.setPen(QColor{"#ffc76e"});
        painter.setFont(QFont(QStringLiteral("sans-serif"), 16, QFont::Bold));
        painter.drawText(QRectF(legendBounds.left() + 28, y, legendBounds.width() - 56, 30),
                         Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("UNASSIGNED WORK"));
        y += 34;
        painter.setFont(QFont(QStringLiteral("sans-serif"), 14));
        for (const auto &[stationId, count] : plan.routePlan.unassignedContractsByStation) {
            const auto *station = findStation(stationId);
            const QString name = station == nullptr
                ? QString::fromStdString(stationId) : QString::fromStdString(station->name);
            painter.drawText(QRectF(legendBounds.left() + 36, y, legendBounds.width() - 70, 25),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             QStringLiteral("%1 — %2 contracts").arg(name).arg(count));
            y += 26;
        }
    }

    if (!plan.routePlan.warnings.empty()) {
        y += 12;
        painter.setPen(QColor{"#ffc76e"});
        painter.setFont(QFont(QStringLiteral("sans-serif"), 13));
        for (const auto &warning : plan.routePlan.warnings) {
            painter.drawText(QRectF(legendBounds.left() + 28, y, legendBounds.width() - 50, 42),
                             Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
                             QString::fromStdString(warning));
            y += 42;
        }
    }

    painter.end();
    return image;
}

} // namespace pyro::ui
