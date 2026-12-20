#pragma once

#include "Core/Models/Models.h"
#include "Core/World/DistanceMatrix.h"
#include "Core/Persistence/FleetProfileStore.h"
#include "Core/Routing/CasualFleetOptimizer.h"

#include <QWidget>

#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QImage;
class QTimer;
class ContractPanel;
class PyroMapWidget;

class CasualModePanel final : public QWidget
{
    Q_OBJECT

public:
    explicit CasualModePanel(ContractPanel *contractPanel,
                             PyroMapWidget *mapWidget,
                             QWidget *parent = nullptr);

public slots:
    void refreshProfiles();
    void invalidatePlan();
    void activate();
    void deactivate();
    void setDistanceMatrix(std::shared_ptr<const pyro::core::DistanceMatrix> distances);
    void refreshWorldLocations();

private:
    void loadSelectedFleet();
    void renderManualStarts();
    void optimizeRoutes();
    void scheduleOptimization();
    void previewExport();
    void renderPlan();
    void showRouteDetails(int row);
    void showStatus(const QString &message, bool isError = false);

    ContractPanel *contractPanel_ = nullptr;
    PyroMapWidget *mapWidget_ = nullptr;
    std::shared_ptr<const pyro::core::DistanceMatrix> distances_;
    pyro::core::FleetProfileStore profileStore_;
    std::optional<pyro::core::Fleet> selectedFleet_;
    std::optional<pyro::core::CasualFleetPlanResult> result_;

    QComboBox *profileSelector_ = nullptr;
    QCheckBox *automaticStarts_ = nullptr;
    QTableWidget *manualStartsTable_ = nullptr;
    QPushButton *optimizeButton_ = nullptr;
    QPushButton *exportButton_ = nullptr;
    QListWidget *routesList_ = nullptr;
    QPlainTextEdit *routeDetails_ = nullptr;
    QLabel *statisticsLabel_ = nullptr;
    QLabel *unassignedLabel_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QTimer *optimizationTimer_ = nullptr;
    bool active_ = false;
};
