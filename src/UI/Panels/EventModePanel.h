#pragma once

#include "Core/Models/Models.h"
#include "Core/World/DistanceMatrix.h"
#include "Core/Persistence/ShipPrefabStore.h"
#include "Core/Routing/EventOptimizer.h"

#include <QWidget>

#include <optional>
#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QSpinBox;
class QTimer;
class QTableWidget;
class QLineEdit;
class ContractPanel;
class PyroMapWidget;

class EventModePanel final : public QWidget
{
    Q_OBJECT

public:
    explicit EventModePanel(ContractPanel *contractPanel,
                            PyroMapWidget *mapWidget,
                            QWidget *parent = nullptr);

public slots:
    void activate();
    void deactivate();
    void refreshProfiles();
    void contractsChanged();
    void setDistanceMatrix(std::shared_ptr<const pyro::core::DistanceMatrix> distances);
    void refreshWorldLocations();

private:
    void rebuildTeamsFromTable();
    void appendTeamRow(const QString &lead = {}, const QString &owner = {},
                       const QString &prefabId = {}, double stopoverBiasMinutes = 0.0,
                       int boxMonkeyCount = 0, double cargoHandlingMinutesPerStop = 5.0);
    void refreshSavedEvents();
    void saveEventProfile();
    void loadEventProfile();
    void deleteEventProfile();
    void scheduleOptimization();
    void optimizeAssignments();
    void previewExport();
    void toggleSelectedTask(QListWidgetItem *item);
    void renderTeamList();
    void renderTasks();
    void renderUnclaimed();
    void updateMap();
    void showStatus(const QString &message, bool isError = false);

    ContractPanel *contractPanel_ = nullptr;
    PyroMapWidget *mapWidget_ = nullptr;
    std::shared_ptr<const pyro::core::DistanceMatrix> distances_;
    pyro::core::ShipPrefabStore prefabStore_;
    pyro::core::EventOptimizer optimizer_;
    pyro::core::Event event_;
    std::optional<pyro::core::EventRound> round_;
    std::optional<pyro::core::EventOptimizationResult> result_;
    QTimer *optimizationTimer_ = nullptr;
    bool loadingTasks_ = false;
    bool active_ = false;

    QTableWidget *teamConfigTable_ = nullptr;
    QLineEdit *eventName_ = nullptr;
    QComboBox *savedEventSelector_ = nullptr;
    QCheckBox *automaticStarts_ = nullptr;
    QComboBox *startingStation_ = nullptr;
    QSpinBox *stationLimit_ = nullptr;
    QListWidget *teamSelector_ = nullptr;
    QListWidget *tasksList_ = nullptr;
    QLabel *summaryLabel_ = nullptr;
    QPushButton *exportButton_ = nullptr;
    QLabel *unclaimedLabel_ = nullptr;
    QLabel *statusLabel_ = nullptr;
};
