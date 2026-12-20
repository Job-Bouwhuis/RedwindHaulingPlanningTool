#pragma once

#include "Core/World/WorldModel.h"

#include <QDialog>
#include <QPointF>

#include <functional>

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

class QMouseEvent;
class QPaintEvent;
class QPushButton;
class QResizeEvent;
class QWheelEvent;

class PlanetaryBodyView final : public QDialog
{
public:
    PlanetaryBodyView(const pyro::core::WorldMapData &world,
                      const pyro::core::WorldLocation &body,
                      std::function<void(const QString &, bool)> assignEndpoint,
                      QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    struct Marker {
        pyro::core::EntityId id;
        std::string name;
        std::array<double, 3> direction{};
    };

    QString bodyName_;
    std::vector<Marker> markers_;
    std::vector<std::string> unavailableLocations_;
    QPointF lastMousePosition_;
    QPointF pressPosition_;
    std::optional<std::size_t> selectedMarkerIndex_;
    double yaw_ = 0.0;
    double pitch_ = 0.0;
    double zoom_ = 1.0;
    bool dragging_ = false;
    std::function<void(const QString &, bool)> assignEndpoint_;
    QPushButton *pickupButton_ = nullptr;
    QPushButton *dropoffButton_ = nullptr;
};
