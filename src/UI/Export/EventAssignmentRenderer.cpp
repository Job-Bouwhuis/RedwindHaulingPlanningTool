#include "UI/Export/EventAssignmentRenderer.h"

#include "Core/World/DistanceMatrix.h"
#include "Core/World/PyroWorld.h"
#include "UI/Map/RouteColorPalette.h"

#include <QFont>
#include <QLinearGradient>
#include <QLineF>
#include <QPainter>
#include <QPolygonF>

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
    constexpr double Inset = 46.0;
    return {bounds.left() + Inset + station.mapX * (bounds.width() - 2.0 * Inset),
            bounds.top() + Inset + station.mapY * (bounds.height() - 2.0 * Inset)};
}

void drawArrow(QPainter &painter, const QPointF &start, const QPointF &end,
               const QColor &color, qreal scale)
{
    const QLineF line(start, end);
    if (line.length() < 1.0) return;
    const QPointF direction = (end - start) / line.length();
    const QPointF normal{-direction.y(), direction.x()};
    const QPointF tip = end - direction * (18.0 * scale);
    const QPolygonF arrow{tip, tip - direction * (15.0 * scale) + normal * (7.0 * scale),
                          tip - direction * (15.0 * scale) - normal * (7.0 * scale)};
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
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
    painter.setPen(QPen(QColor{255, 255, 255, 18}, 2));
    painter.setBrush(Qt::NoBrush);
    for (int ring = 0; ring < 4; ++ring) {
        const double diameter = 190.0 + ring * 210.0;
        painter.drawEllipse(QRectF(center.x() - diameter * 1.05,
                                   center.y() - diameter * 0.45,
                                   diameter * 2.1, diameter * 0.9));
    }
    for (int star = 0; star < 100; ++star) {
        const int x = static_cast<int>(bounds.left() + 10
            + (star * 197 + 31) % std::max(1, static_cast<int>(bounds.width() - 20)));
        const int y = static_cast<int>(bounds.top() + 10
            + (star * 113 + 17) % std::max(1, static_cast<int>(bounds.height() - 20)));
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor{185, 218, 243, 35 + (star * 23) % 70});
        painter.drawEllipse(QPointF{static_cast<qreal>(x), static_cast<qreal>(y)},
                            star % 11 == 0 ? 2.0 : 1.1,
                            star % 11 == 0 ? 2.0 : 1.1);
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
                     QStringLiteral("Each map panel isolates one team's route for clear team-by-team viewing"));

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
                         QStringLiteral("TEAM: %1   |   SHIP: %2").arg(QString::fromStdString(team.name),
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
        painter.drawText(QRectF(tile.left() + 28, tile.top() + 57, tile.width() - 56, 28),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Start: %1").arg(startText));

        const QRectF mapBounds(tile.left() + 16, tile.top() + 96,
                               tile.width() - 32, 650);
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
            painter.setPen(QPen(color, 6, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(start, end);
            drawArrow(painter, start, end, color, 1.0);
            const auto distance = distances.distanceBetween(from->id, to->id);
            const QString distanceText = distance
                ? QString::fromStdString(pyro::core::formatDistanceGm(*distance))
                : QStringLiteral("n/a");
            const QPointF middle = QLineF(start, end).pointAt(0.5) + QPointF{0, -18};
            const QRectF label(middle.x() - 48, middle.y() - 16, 96, 32);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor{4, 12, 20, 230});
            painter.drawRoundedRect(label, 7, 7);
            painter.setPen(color.lighter(120));
            painter.setFont(QFont(QStringLiteral("sans-serif"), 14, QFont::Bold));
            painter.drawText(label, Qt::AlignCenter, distanceText);
        }

        for (const auto &station : pyro::core::pyroStations()) {
            const QPointF point = mapPoint(station, mapBounds);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor{94, 210, 255, 40});
            painter.drawEllipse(point, 16, 16);
            painter.setBrush(QColor{"#85ddfa"});
            painter.drawEllipse(point, 7, 7);
            painter.setPen(QColor{"#e2edf4"});
            painter.setFont(QFont(QStringLiteral("sans-serif"), 12, QFont::DemiBold));
            const qreal labelX = station.mapX > 0.76 ? point.x() - 190 : point.x() + 13;
            painter.drawText(QRectF(labelX, point.y() - 18, 178, 34),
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
                painter.setPen(task.completed ? QColor{"#78e0a1"} : QColor{"#d9e5ec"});
                painter.setFont(QFont(QStringLiteral("sans-serif"), 14));
                painter.drawText(QRectF(tile.left() + 34, taskY, tile.width() - 68, 23),
                                 Qt::AlignLeft | Qt::AlignVCenter,
                                 QStringLiteral("%1. %2 pickups at %3%4")
                                     .arg(++stopNumber).arg(task.assignedContractCount).arg(name).arg(complete));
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
                                 QStringLiteral("%1. Shared dropoff at %2").arg(++stopNumber).arg(name));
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
