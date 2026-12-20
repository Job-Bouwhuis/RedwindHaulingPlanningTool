#include "UI/Export/EventAssignmentRenderer.h"

#include "Core/World/DistanceMatrix.h"
#include "Core/World/PyroWorld.h"
#include "UI/Map/RouteColorPalette.h"

#include <QFont>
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
    const auto &stations = pyro::core::pyroStations();
    const auto station = std::find_if(stations.begin(), stations.end(), [&](const auto &candidate) {
        return candidate.id == id;
    });
    return station == stations.end() ? nullptr : &*station;
}

const pyro::core::Ship *findShip(const pyro::core::Event &event,
                                 const pyro::core::EntityId &id)
{
    const auto ship = std::find_if(event.ships.begin(), event.ships.end(), [&](const auto &candidate) {
        return candidate.id == id;
    });
    return ship == event.ships.end() ? nullptr : &*ship;
}

QPointF mapPoint(const pyro::core::Station &station, const QRectF &bounds)
{
    constexpr double WorldWidth = 1000.0;
    constexpr double WorldHeight = 720.0;
    const double scale = std::min((bounds.width() - 72.0) / WorldWidth,
                                  (bounds.height() - 72.0) / WorldHeight);
    return bounds.center() + QPointF((station.mapX - 0.5) * WorldWidth * scale,
                                     (station.mapY - 0.5) * WorldHeight * scale);
}

void drawArrow(QPainter &painter, const QPointF &start, const QPointF &end,
               const QColor &color, qreal scale)
{
    const QLineF line(start, end);
    if (line.length() < 20.0 * scale) return;
    const QPointF direction = (end - start) / line.length();
    const QPointF normal{-direction.y(), direction.x()};
    const QPointF tip = line.pointAt(0.58);
    const double length = std::min(24.0 * scale, std::max(14.0 * scale, line.length() * 0.28));
    const double halfWidth = length * 0.52;
    const QPointF base = tip - direction * length;
    const QPolygonF arrow{tip, base + normal * halfWidth, base - normal * halfWidth};
    painter.setBrush(color.lighter(155));
    painter.setPen(QPen(QColor{2, 8, 14, 240}, 3.2 * scale,
                        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPolygon(arrow);
}

void drawMapBackground(QPainter &painter, const QRectF &bounds)
{
    painter.setPen(QPen(QColor{113, 172, 202, 45}, 2));
    painter.setBrush(QColor{5, 15, 23, 100});
    painter.drawRoundedRect(bounds, 18, 18);
    painter.save();
    painter.setClipRect(bounds.adjusted(4, 4, -4, -4));
    const QPointF center = bounds.center();
    painter.setPen(QPen(QColor{255, 255, 255, 15}, 1.0));
    painter.setBrush(Qt::NoBrush);
    for (int ring = 0; ring < 4; ++ring) {
        const double diameter = 180.0 + ring * 155.0;
        painter.drawEllipse(QRectF(center.x() - diameter * 1.1,
                                   center.y() - diameter * 0.58,
                                   diameter * 2.2, diameter * 1.16));
    }
    for (int star = 0; star < 85; ++star) {
        const int x = static_cast<int>(bounds.left()) + (star * 173 + 47) % std::max(1, static_cast<int>(bounds.width()));
        const int y = static_cast<int>(bounds.top()) + (star * 97 + 31) % std::max(1, static_cast<int>(bounds.height()));
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor{185, 218, 243, 32 + (star * 19) % 70});
        const qreal radius = star % 9 == 0 ? 1.5 : 0.8;
        painter.drawEllipse(QPointF{static_cast<qreal>(x), static_cast<qreal>(y)}, radius, radius);
    }
    painter.restore();
}

} // namespace

QImage EventAssignmentRenderer::render(const pyro::core::Event &event,
                                       const pyro::core::EventOptimizationResult &plan) const
{
    constexpr int Width = 2640;
    constexpr int HeaderHeight = 180;
    constexpr int TileWidth = 1260;
    constexpr int Margin = 40;
    constexpr int Gap = 40;
    const int teamCount = static_cast<int>(event.teams.size());
    const int columns = teamCount <= 1 ? 1 : 2;
    std::size_t maxStops = 0;
    for (const auto &[teamId, state] : plan.round.teams) {
        (void)teamId;
        maxStops = std::max(maxStops, state.tasks.size());
    }
    for (const auto &route : plan.routePlan.shipRoutes) {
        const auto dropoffCount = std::count_if(route.route.stops.begin(), route.route.stops.end(),
            [](const pyro::core::RouteStop &stop) {
                return stop.kind == pyro::core::RouteStopKind::Dropoff;
            });
        maxStops = std::max(maxStops, route.route.stops.size() + dropoffCount);
    }
    const int tileHeight = std::max(940, 810 + static_cast<int>(maxStops) * 26);
    const int rows = std::max(1, (teamCount + columns - 1) / columns);
    const int height = HeaderHeight + Margin * 2 + rows * tileHeight + (rows - 1) * Gap;

    QImage image(QSize{Width, height}, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor{"#081521"});
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QLinearGradient background(0, 0, Width, height);
    background.setColorAt(0.0, QColor{"#081521"});
    background.setColorAt(0.55, QColor{"#0c2030"});
    background.setColorAt(1.0, QColor{"#101827"});
    painter.fillRect(image.rect(), background);

    painter.setPen(QColor{"#e8f0f5"});
    painter.setFont(QFont(QStringLiteral("sans-serif"), 38, QFont::Bold));
    painter.drawText(QRectF(Margin, 28, Width - Margin * 2, 60),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     event.name.empty() ? QStringLiteral("REDWIND EVENT — TEAM ROUTES")
                                        : QString::fromStdString(event.name));
    painter.setPen(QColor{"#9db3c2"});
    painter.setFont(QFont(QStringLiteral("sans-serif"), 19));
    painter.drawText(QRectF(Margin, 96, Width - Margin * 2, 38),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("Each map panel isolates one team's route · estimates use 75% of average ship speed plus per-stop time"));

    const auto &distances = pyro::core::pyroDistanceMatrix();
    for (int teamIndex = 0; teamIndex < teamCount; ++teamIndex) {
        const auto &team = event.teams[static_cast<std::size_t>(teamIndex)];
        const int column = teamIndex % columns;
        const int row = teamIndex / columns;
        const bool fullWidth = columns == 1 || (teamCount % 2 == 1 && row == rows - 1);
        const int currentTileWidth = fullWidth ? Width - Margin * 2 : TileWidth;
        const int tileLeft = fullWidth ? Margin : Margin + column * (TileWidth + Gap);
        const QRectF tile(tileLeft,
                          HeaderHeight + Margin + row * (tileHeight + Gap),
                          currentTileWidth, tileHeight);
        const auto route = std::find_if(plan.routePlan.shipRoutes.begin(),
            plan.routePlan.shipRoutes.end(), [&](const pyro::core::ShipRoute &entry) {
                return !team.shipIds.empty() && entry.shipId == team.shipIds.front();
            });
        const auto routeIndex = route == plan.routePlan.shipRoutes.end()
            ? static_cast<std::size_t>(teamIndex)
            : static_cast<std::size_t>(std::distance(plan.routePlan.shipRoutes.begin(), route));
        const QColor color = routeColor(routeIndex);

        painter.setPen(QPen(QColor{color.red(), color.green(), color.blue(), 180}, 3));
        painter.setBrush(QColor{5, 15, 23, 165});
        painter.drawRoundedRect(tile, 22, 22);

        const auto *ship = team.shipIds.empty() ? nullptr : findShip(event, team.shipIds.front());
        painter.setPen(color.lighter(115));
        painter.setFont(QFont(QStringLiteral("sans-serif"), 24, QFont::Bold));
        painter.drawText(QRectF(tile.left() + 28, tile.top() + 18, tile.width() - 56, 38),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("SHIP OWNER: %1   |   LEAD: %2   |   SHIP: %3").arg(
                             QString::fromStdString(team.name),
                             team.leadName.empty() ? QStringLiteral("not set")
                                                   : QString::fromStdString(team.leadName),
                             ship && !ship->name.empty() ? QString::fromStdString(ship->name)
                                                        : QStringLiteral("ship not assigned")));

        std::optional<pyro::core::EntityId> teamStart;
        if (route != plan.routePlan.shipRoutes.end()) teamStart = route->route.startingStationId;
        const auto teamState = plan.round.teams.find(team.id);
        if (!teamStart && teamState != plan.round.teams.end()) {
            teamStart = teamState->second.currentStationId;
        }
        QString startText = QStringLiteral("No start selected");
        if (teamStart) {
            if (const auto *startStation = findStation(*teamStart)) {
                startText = QString::fromStdString(startStation->name);
            }
        }
        painter.setPen(QColor{"#c1d0da"});
        painter.setFont(QFont(QStringLiteral("sans-serif"), 15));
        painter.drawText(QRectF(tile.left() + 28, tile.top() + 58, tile.width() - 56, 22),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Start: %1").arg(startText));

        const auto totalDistance = plan.teamDistancesGm.find(team.id);
        painter.setPen(color.lighter(120));
        painter.setFont(QFont(QStringLiteral("sans-serif"), 16, QFont::Bold));
        painter.drawText(QRectF(tile.left() + 28, tile.top() + 81, tile.width() - 56, 22),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         totalDistance == plan.teamDistancesGm.end()
                             ? QStringLiteral("Total flight distance: unavailable")
                             : QStringLiteral("Total flight distance: %1 · Estimated return: %2")
                                   .arg(QString::fromStdString(pyro::core::formatDistanceGm(totalDistance->second)),
                                        plan.teamEstimatedReturnMinutes.contains(team.id)
                                            ? QStringLiteral("%1 min")
                                                .arg(plan.teamEstimatedReturnMinutes.at(team.id), 0, 'f', 1)
                                            : QStringLiteral("speed not set")));

        const QRectF mapBounds(tile.left() + 16, tile.top() + 106,
                               tile.width() - 32, 640);
        drawMapBackground(painter, mapBounds);

        std::vector<const pyro::core::Station *> routeStations;
        if (route != plan.routePlan.shipRoutes.end()) {
            if (route->route.startingStationId) {
                routeStations.push_back(findStation(*route->route.startingStationId));
            }
            for (const auto &stop : route->route.stops) routeStations.push_back(findStation(stop.stationId));
        }
        for (std::size_t leg = 1; leg < routeStations.size(); ++leg) {
            const auto *from = routeStations[leg - 1];
            const auto *to = routeStations[leg];
            if (!from || !to) continue;
            const QPointF start = mapPoint(*from, mapBounds);
            const QPointF end = mapPoint(*to, mapBounds);
            painter.setPen(QPen(color, 2.8, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(start, end);
            drawArrow(painter, start, end, color, 1.0);
            const auto distance = distances.distanceBetween(from->id, to->id);
            const QString distanceText = distance
                ? QString::fromStdString(pyro::core::formatDistanceGm(*distance))
                : QStringLiteral("n/a");
            const QPointF middle = QLineF(start, end).pointAt(0.5) + QPointF{0, -10};
            const QRectF label(middle.x() - 30, middle.y() - 11, 60, 20);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor{4, 12, 20, 230});
            painter.drawRoundedRect(label, 5, 5);
            painter.setPen(color.lighter(120));
            painter.setFont(QFont(QStringLiteral("sans-serif"), 8, QFont::DemiBold));
            painter.drawText(label, Qt::AlignCenter, distanceText);
        }

        for (const auto &station : pyro::core::pyroStations()) {
            const QPointF point = mapPoint(station, mapBounds);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor{94, 210, 255, 28});
            painter.drawEllipse(point, 14, 14);
            painter.setBrush(QColor{"#75dafa"});
            painter.drawEllipse(point, 6, 6);
            painter.setPen(QColor{"#e2edf4"});
            painter.setFont(QFont(QStringLiteral("sans-serif"), 9, QFont::Medium));
            painter.drawText(QRectF(point.x() + 11, point.y() - 11, 190, 22),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             QString::fromStdString(station.name));
        }

        qreal taskY = tile.top() + 768;
        painter.setPen(QColor{"#d9e5ec"});
        painter.setFont(QFont(QStringLiteral("sans-serif"), 15, QFont::Bold));
        painter.drawText(QRectF(tile.left() + 28, taskY, tile.width() - 56, 24),
                         Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("ASSIGNED STOPS"));
        taskY += 31;
        std::size_t stopNumber = 0;
        const auto state = plan.round.teams.find(team.id);
        if (state != plan.round.teams.end()) {
            for (const auto &task : state->second.tasks) {
                const auto *station = findStation(task.stationId);
                const QString name = station ? QString::fromStdString(station->name)
                                             : QString::fromStdString(task.stationId);
                const QString complete = task.completed ? QStringLiteral(" · DONE") : QString{};
                QString contractText;
                if (!task.contractIds.empty()) {
                    QStringList ids;
                    for (const auto &id : task.contractIds) ids.push_back(QString::fromStdString(id));
                    contractText = QStringLiteral(" · %1").arg(ids.join(QStringLiteral(", ")));
                }
                painter.setPen(task.completed ? QColor{"#78e0a1"} : QColor{"#d9e5ec"});
                painter.setFont(QFont(QStringLiteral("sans-serif"), 14));
                painter.drawText(QRectF(tile.left() + 34, taskY, tile.width() - 68, 23),
                                 Qt::AlignLeft | Qt::AlignVCenter,
                                 QStringLiteral("%1. %2 pickups at %3%4%5")
                                     .arg(++stopNumber).arg(task.assignedContractCount).arg(name).arg(contractText).arg(complete));
                taskY += 25;
            }
        }
        if (route != plan.routePlan.shipRoutes.end()) {
            for (const auto &stop : route->route.stops) {
                if (stop.kind != pyro::core::RouteStopKind::Dropoff) continue;
                const auto *station = findStation(stop.stationId);
                const QString name = station ? QString::fromStdString(station->name)
                                             : QString::fromStdString(stop.stationId);
                painter.setPen(QColor{"#ffd36a"});
                painter.setFont(QFont(QStringLiteral("sans-serif"), 14));
                painter.drawText(QRectF(tile.left() + 34, taskY, tile.width() - 68, 23),
                                 Qt::AlignLeft | Qt::AlignVCenter,
                                 QStringLiteral("%1. Dropoff %2 contracts at %3%4")
                                     .arg(++stopNumber).arg(stop.assignedContractCount).arg(name)
                                     .arg(stop.contractIds.empty() ? QString{} : QStringLiteral(" · ")
                                         + [&stop] { QStringList ids; for (const auto &id : stop.contractIds) ids.push_back(QString::fromStdString(id)); return ids.join(QStringLiteral(", ")); }()));
                taskY += 25;
            }
        }
        if (stopNumber == 0) {
            painter.setPen(QColor{"#9db3c2"});
            painter.setFont(QFont(QStringLiteral("sans-serif"), 14));
            painter.drawText(QRectF(tile.left() + 34, taskY, tile.width() - 68, 24),
                             Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("No pickup locations assigned"));
        }
    }

    painter.end();
    return image;
}

} // namespace pyro::ui
