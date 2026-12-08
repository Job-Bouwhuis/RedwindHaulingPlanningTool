#pragma once

#include "Core/Models/Models.h"
#include "Core/Persistence/FleetProfileStore.h"
#include "Core/Routing/EventOptimizer.h"

#include <QWidget>

#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QSpinBox;
class QTimer;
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
    void refreshProfiles();
    void contractsChanged();

private:
    void loadSelectedFleet();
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
    pyro::core::FleetProfileStore profileStore_;
    pyro::core::EventOptimizer optimizer_;
    std::optional<pyro::core::Fleet> selectedFleet_;
    pyro::core::Event event_;
    std::optional<pyro::core::EventRound> round_;
    std::optional<pyro::core::EventOptimizationResult> result_;
    QTimer *optimizationTimer_ = nullptr;
    bool loadingTasks_ = false;

    QComboBox *profileSelector_ = nullptr;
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
