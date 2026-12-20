#pragma once

#include "Core/Models/Models.h"
#include "Core/World/WorldModel.h"

#include <QPointF>
#include <QRectF>
#include <QWidget>

#include <optional>
#include <map>
#include <memory>
#include <array>

class QMouseEvent;
class PlanetaryBodyView;
class QPainter;
class QFrame;
class QLabel;
class QPushButton;
class QResizeEvent;
class QSpinBox;
class QWheelEvent;

class PyroMapWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit PyroMapWidget(QWidget *parent = nullptr);

    void setWorldMapData(std::shared_ptr<const pyro::core::WorldMapData> worldMap);
    void setCurrentSystemId(const QString &systemId);
    [[nodiscard]] QString currentSystemId() const;
    void setRoutePlan(const pyro::core::RoutePlan &plan);
    void setRoutePlanLabel(const QString &label);
    void clearRoutePlan();
    void setWorkCounts(const pyro::core::ContractSet &pickups,
                       const pyro::core::ContractSet &dropoffs);
    void selectStation(const QString &stationId);
    void setHighlightedShipId(const QString &shipId);
    void setStationEditingEnabled(bool enabled);
    void saveStationPositions();

public slots:
    void fitToMap();

signals:
    void stationSelected(const QString &stationId, const QString &stationName);
    void stationCountsChanged(const QString &stationId, int pickupCount, int dropoffCount);
    void stationPositionChanged(const QString &stationName, double mapX, double mapY);
    void stationLayoutStatus(const QString &message);
    void contractEndpointAssignmentRequested(const QString &locationId, bool dropoff);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    [[nodiscard]] QPointF toScreen(const pyro::core::Station &station) const;
    [[nodiscard]] QPointF toScreen(const pyro::core::WorldLocation &location) const;
    [[nodiscard]] QPointF mapPoint(const pyro::core::WorldLocation &location) const;
    [[nodiscard]] bool showingSourceSystem() const;
    void rebuildSourceBounds();
    [[nodiscard]] QPointF toMapPosition(const QPointF &screenPosition) const;
    [[nodiscard]] const pyro::core::Station *stationAt(const QPointF &position) const;
    [[nodiscard]] const pyro::core::WorldLocation *contractLocationAt(const QPointF &position) const;
    void drawRoutePlan(QPainter &painter) const;
    void drawStations(QPainter &painter) const;
    void drawSourceSystem(QPainter &painter) const;
    void showStationCountEditor(const pyro::core::Station &station);
    void positionStationCountEditor();
    void syncStationCountEditor();
    void showContractLocationEditor(const pyro::core::WorldLocation &location,
                                    const QPointF &position);

    std::optional<pyro::core::RoutePlan> routePlan_;
    std::shared_ptr<const pyro::core::WorldMapData> worldMap_;
    std::optional<pyro::core::EntityId> currentSystemId_;
    QRectF sourcePositionBounds_;
    std::array<double, 3> sourceRotationAxisOrigin_{};
    std::array<double, 3> sourceRotationAxisDirection_{};
    bool rotateSourceSystem_ = false;
    bool hasSourcePositions_ = false;
    QString routePlanLabel_ = QStringLiteral("ROUTE PLAN");
    pyro::core::ContractSet pickupCounts_;
    pyro::core::ContractSet dropoffCounts_;
    QFrame *stationCountEditor_ = nullptr;
    QLabel *stationCountEditorTitle_ = nullptr;
    QSpinBox *stationPickupCount_ = nullptr;
    QSpinBox *stationDropoffCount_ = nullptr;
    QFrame *contractLocationEditor_ = nullptr;
    QLabel *contractLocationEditorTitle_ = nullptr;
    std::optional<pyro::core::EntityId> contractLocationEditorId_;
    std::optional<pyro::core::EntityId> stationCountEditorStationId_;
    std::optional<pyro::core::EntityId> selectedStationId_;
    std::optional<pyro::core::EntityId> hoveredStationId_;
    std::optional<pyro::core::EntityId> highlightedShipId_;
    std::optional<pyro::core::EntityId> draggingStationId_;
    std::map<pyro::core::EntityId, QPointF> stationPositions_;
    QPointF panOffset_;
    QPointF lastMousePosition_;
    double zoom_ = 1.0;
    bool dragging_ = false;
    bool stationEditingEnabled_ = false;
};
