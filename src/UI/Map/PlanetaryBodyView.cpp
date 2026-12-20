#include "UI/Map/PlanetaryBodyView.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QFontMetricsF>
#include <QLineF>
#include <QPushButton>
#include <QPainterPath>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {

bool hasPosition(const pyro::core::WorldLocation &location)
{
    return location.sourcePosition && location.sourcePosition->components.size() >= 3;
}

bool isPlanetaryDestination(pyro::core::WorldLocationKind kind)
{
    return kind == pyro::core::WorldLocationKind::LandingZone
        || kind == pyro::core::WorldLocationKind::SurfaceLocation;
}

} // namespace

PlanetaryBodyView::PlanetaryBodyView(const pyro::core::WorldMapData &world,
                                     const pyro::core::WorldLocation &body,
                                     std::function<void(const QString &, bool)> assignEndpoint,
                                     QWidget *parent)
    : QDialog(parent), bodyName_(QString::fromStdString(body.name)),
      assignEndpoint_(std::move(assignEndpoint))
{
    setWindowTitle(tr("Planetary reference — %1").arg(bodyName_));
    setMinimumSize(620, 520);
    resize(820, 650);
    setMouseTracking(true);
    pickupButton_ = new QPushButton(tr("Use selected as pickup"), this);
    dropoffButton_ = new QPushButton(tr("Use selected as dropoff"), this);
    pickupButton_->setEnabled(false);
    dropoffButton_->setEnabled(false);
    connect(pickupButton_, &QPushButton::clicked, this, [this] {
        if (selectedMarkerIndex_ && assignEndpoint_)
            assignEndpoint_(QString::fromStdString(markers_[*selectedMarkerIndex_].id), false);
    });
    connect(dropoffButton_, &QPushButton::clicked, this, [this] {
        if (selectedMarkerIndex_ && assignEndpoint_)
            assignEndpoint_(QString::fromStdString(markers_[*selectedMarkerIndex_].id), true);
    });

    if (!hasPosition(body)) return;
    std::map<pyro::core::EntityId, const pyro::core::WorldLocation *> locationsById;
    for (const auto &location : world.locations) locationsById.emplace(location.id, &location);
    const auto belongsToBody = [&](const pyro::core::WorldLocation &location) {
        auto parentId = location.parentLocationId;
        while (parentId) {
            if (*parentId == body.id) return true;
            const auto parent = locationsById.find(*parentId);
            if (parent == locationsById.end()) break;
            parentId = parent->second->parentLocationId;
        }
        return false;
    };

    for (const auto &location : world.locations) {
        if (location.systemId != body.systemId || !isPlanetaryDestination(location.kind)
            || !belongsToBody(location)) continue;
        if (!hasPosition(location)) {
            unavailableLocations_.push_back(location.name);
            continue;
        }
        const auto &bodyPosition = body.sourcePosition->components;
        const auto &locationPosition = location.sourcePosition->components;
        std::array<double, 3> relative{};
        double magnitudeSquared = 0.0;
        for (std::size_t axis = 0; axis < relative.size(); ++axis) {
            relative[axis] = locationPosition[axis] - bodyPosition[axis];
            magnitudeSquared += relative[axis] * relative[axis];
        }
        const double magnitude = std::sqrt(magnitudeSquared);
        if (magnitude <= 1e-9) {
            unavailableLocations_.push_back(location.name);
            continue;
        }
        for (auto &component : relative) component /= magnitude;
        markers_.push_back({location.id, location.name, relative});
    }
    std::sort(markers_.begin(), markers_.end(), [](const Marker &left, const Marker &right) {
        return left.name < right.name;
    });
    std::sort(unavailableLocations_.begin(), unavailableLocations_.end());
}

void PlanetaryBodyView::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor{"#071522"});
    painter.setPen(QColor{"#e8f1f5"});
    painter.setFont(QFont(font().family(), 15, QFont::DemiBold));
    painter.drawText(QRectF(20, 14, width() - 40, 30), Qt::AlignLeft | Qt::AlignVCenter,
                     bodyName_ + tr(" — planetary reference"));
    painter.setPen(QColor{"#9bb2c1"});
    painter.setFont(QFont(font().family(), 9));
    painter.drawText(QRectF(20, 44, width() - 40, 25), Qt::AlignLeft | Qt::AlignVCenter,
                     tr("Drag to rotate · wheel to zoom · source locations only · no surface routes or distances"));

    const double radius = std::max(80.0, std::min(width(), height()) * 0.34) * zoom_;
    const QPointF center(width() * 0.5, height() * 0.53);
    QRadialGradient sphereGradient(center - QPointF(radius * 0.28, radius * 0.32), radius * 1.45);
    sphereGradient.setColorAt(0.0, QColor{"#327697"});
    sphereGradient.setColorAt(0.68, QColor{"#16415a"});
    sphereGradient.setColorAt(1.0, QColor{"#081d2b"});
    painter.setPen(QPen(QColor{"#83c8e3"}, 1.4));
    painter.setBrush(sphereGradient);
    painter.drawEllipse(center, radius, radius);

    painter.save();
    painter.setClipPath([&] {
        QPainterPath path;
        path.addEllipse(center, radius, radius);
        return path;
    }());
    painter.setPen(QPen(QColor{147, 213, 232, 46}, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(QRectF(center.x() - radius, center.y() - radius * 0.32,
                               radius * 2.0, radius * 0.64));
    painter.drawEllipse(QRectF(center.x() - radius * 0.34, center.y() - radius,
                               radius * 0.68, radius * 2.0));

    const double cosineYaw = std::cos(yaw_);
    const double sineYaw = std::sin(yaw_);
    const double cosinePitch = std::cos(pitch_);
    const double sinePitch = std::sin(pitch_);
    std::vector<QRectF> labelRects;
    for (std::size_t markerIndex = 0; markerIndex < markers_.size(); ++markerIndex) {
        const auto &marker = markers_[markerIndex];
        const auto &d = marker.direction;
        const double xYaw = d[0] * cosineYaw + d[2] * sineYaw;
        const double zYaw = -d[0] * sineYaw + d[2] * cosineYaw;
        const double yPitch = d[1] * cosinePitch - zYaw * sinePitch;
        const double zPitch = d[1] * sinePitch + zYaw * cosinePitch;
        const QPointF point(center.x() + xYaw * radius * 0.94,
                            center.y() - yPitch * radius * 0.94);
        const bool front = zPitch >= 0.0;
        painter.setPen(Qt::NoPen);
        painter.setBrush(front ? QColor{"#ffc96b"} : QColor{255, 201, 107, 105});
        painter.drawEllipse(point, front ? 4.2 : 3.2, front ? 4.2 : 3.2);
        if (selectedMarkerIndex_ == markerIndex) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor{"#ffffff"}, 1.8));
            painter.drawEllipse(point, 8.0, 8.0);
        }

        const QFont labelFont(font().family(), 9,
            selectedMarkerIndex_ == markerIndex ? QFont::Bold
                : front ? QFont::DemiBold : QFont::Normal);
        const QFontMetricsF metrics(labelFont);
        const double labelWidth = metrics.horizontalAdvance(QString::fromStdString(marker.name)) + 8.0;
        const QPointF labelOrigin = point + QPointF(7.0, -metrics.height() * 0.5);
        const QRectF labelRect(labelOrigin.x(), labelOrigin.y(), labelWidth, metrics.height() + 2.0);
        if (std::any_of(labelRects.begin(), labelRects.end(), [&](const QRectF &other) {
                return labelRect.intersects(other);
            })) continue;
        labelRects.push_back(labelRect);
        painter.setFont(labelFont);
        painter.setPen(front ? QColor{"#e8f1f5"} : QColor{220, 234, 241, 150});
        painter.drawText(labelRect, Qt::AlignVCenter | Qt::AlignLeft,
                         QString::fromStdString(marker.name));
    }
    painter.restore();

    painter.setPen(QColor{"#9bb2c1"});
    painter.setFont(QFont(font().family(), 9));
    const int countY = height() - 75;
    painter.drawText(QRectF(18, countY, width() - 36, 20), Qt::AlignLeft | Qt::AlignVCenter,
        selectedMarkerIndex_
            ? tr("Selected: %1").arg(QString::fromStdString(markers_[*selectedMarkerIndex_].name))
            : tr("Mapped locations: %1 · click a marker to select it")
                .arg(static_cast<qulonglong>(markers_.size())));
    if (!unavailableLocations_.empty()) {
        painter.drawText(QRectF(18, countY + 19, width() - 36, 29),
                         Qt::AlignLeft | Qt::AlignTop,
                         tr("No source position: %1").arg(QString::fromStdString(
                             unavailableLocations_.front())));
    }
}

void PlanetaryBodyView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        dragging_ = true;
        lastMousePosition_ = event->position();
        pressPosition_ = event->position();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QDialog::mousePressEvent(event);
}

void PlanetaryBodyView::mouseMoveEvent(QMouseEvent *event)
{
    if (!dragging_) {
        QDialog::mouseMoveEvent(event);
        return;
    }
    const QPointF delta = event->position() - lastMousePosition_;
    lastMousePosition_ = event->position();
    yaw_ += delta.x() * 0.008;
    pitch_ = std::clamp(pitch_ + delta.y() * 0.008, -1.35, 1.35);
    update();
    event->accept();
}

void PlanetaryBodyView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        const QPointF delta = event->position() - pressPosition_;
        dragging_ = false;
        unsetCursor();
        if (delta.manhattanLength() < 5.0) {
            const double radius = std::max(80.0, std::min(width(), height()) * 0.34) * zoom_;
            const QPointF center(width() * 0.5, height() * 0.53);
            const double cosineYaw = std::cos(yaw_);
            const double sineYaw = std::sin(yaw_);
            const double cosinePitch = std::cos(pitch_);
            const double sinePitch = std::sin(pitch_);
            double nearestDistance = 13.0;
            std::optional<std::size_t> selected;
            for (std::size_t index = 0; index < markers_.size(); ++index) {
                const auto &d = markers_[index].direction;
                const double xYaw = d[0] * cosineYaw + d[2] * sineYaw;
                const double zYaw = -d[0] * sineYaw + d[2] * cosineYaw;
                const double yPitch = d[1] * cosinePitch - zYaw * sinePitch;
                const QPointF point(center.x() + xYaw * radius * 0.94,
                                    center.y() - yPitch * radius * 0.94);
                const double distance = QLineF(point, event->position()).length();
                if (distance < nearestDistance) {
                    nearestDistance = distance;
                    selected = index;
                }
            }
            selectedMarkerIndex_ = selected;
            pickupButton_->setEnabled(selected.has_value());
            dropoffButton_->setEnabled(selected.has_value());
            update();
        }
        event->accept();
        return;
    }
    QDialog::mouseReleaseEvent(event);
}

void PlanetaryBodyView::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    constexpr int bottom = 10;
    const int buttonHeight = 32;
    dropoffButton_->setGeometry(width() - 205, height() - buttonHeight - bottom, 195, buttonHeight);
    pickupButton_->setGeometry(width() - 405, height() - buttonHeight - bottom, 190, buttonHeight);
}

void PlanetaryBodyView::wheelEvent(QWheelEvent *event)
{
    zoom_ = std::clamp(zoom_ * (event->angleDelta().y() > 0 ? 1.12 : 1.0 / 1.12),
                       0.7, 1.8);
    update();
    event->accept();
}
