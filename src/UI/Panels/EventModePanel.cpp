#include "UI/Panels/EventModePanel.h"

#include "Core/World/PyroWorld.h"
#include "UI/Export/EventAssignmentRenderer.h"
#include "UI/Map/PyroMapWidget.h"
#include "UI/Map/RouteColorPalette.h"
#include "UI/Panels/ContractPanel.h"

#include <QCheckBox>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QPixmap>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <QUuid>

#include <algorithm>

namespace {

QString fromUtf8(const std::string &value)
{
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

std::string toUtf8(const QString &value)
{
    return value.toUtf8().toStdString();
}

pyro::core::EntityId newEntityId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
}

QString stationName(const pyro::core::EntityId &stationId)
{
    for (const auto &station : pyro::core::pyroStations()) {
        if (station.id == stationId) return fromUtf8(station.name);
    }
    return fromUtf8(stationId);
}

QString progressName(pyro::core::TeamProgressState state)
{
    using pyro::core::TeamProgressState;
    switch (state) {
    case TeamProgressState::Waiting: return QObject::tr("Waiting");
    case TeamProgressState::Assigned: return QObject::tr("Assigned");
    case TeamProgressState::Working: return QObject::tr("Working");
    case TeamProgressState::Completed: return QObject::tr("Done");
    case TeamProgressState::AvailableForReassignment: return QObject::tr("Done");
    }
    return QObject::tr("Waiting");
}

} // namespace

EventModePanel::EventModePanel(ContractPanel *contractPanel,
                               PyroMapWidget *mapWidget,
                               QWidget *parent)
    : QWidget(parent), contractPanel_(contractPanel), mapWidget_(mapWidget)
{
    auto *root = new QVBoxLayout(this);

    auto *intro = new QLabel(
        tr("Choose the saved fleet that represents your teams; each ship is one team. "
           "Click a station on the map to set pickup and dropoff counts. Assignments update automatically. "
           "Automatic starts place each team at its first assigned pickup."), this);
    intro->setWordWrap(true);
    root->addWidget(intro);

    auto *fleetRow = new QHBoxLayout;
    profileSelector_ = new QComboBox(this);
    auto *refreshButton = new QPushButton(tr("Refresh"), this);
    fleetRow->addWidget(new QLabel(tr("Team fleet"), this));
    fleetRow->addWidget(profileSelector_, 1);
    fleetRow->addWidget(refreshButton);
    root->addLayout(fleetRow);

    automaticStarts_ = new QCheckBox(tr("Choose a starting station for each team automatically"), this);
    automaticStarts_->setChecked(true);
    root->addWidget(automaticStarts_);

    auto *startForm = new QFormLayout;
    startingStation_ = new QComboBox(this);
    startingStation_->addItem(tr("Choose starting station"), QString{});
    for (const auto &station : pyro::core::pyroStations()) {
        startingStation_->addItem(fromUtf8(station.name), fromUtf8(station.id));
    }
    startingStation_->setEnabled(false);
    startingStation_->setCurrentIndex(1);
    startForm->addRow(tr("One start for all teams"), startingStation_);
    stationLimit_ = new QSpinBox(this);
    stationLimit_->setRange(1, static_cast<int>(pyro::core::pyroStations().size()));
    stationLimit_->setValue(3);
    startForm->addRow(tr("Max locations per team"), stationLimit_);
    root->addLayout(startForm);

    auto *tip = new QLabel(
        tr("The location limit is used when the teams can cover all pickup locations. "
           "If there are too few teams, it is relaxed so all available work can be assigned."), this);
    tip->setWordWrap(true);
    root->addWidget(tip);

    summaryLabel_ = new QLabel(tr("Select a fleet to create teams."), this);
    summaryLabel_->setWordWrap(true);
    root->addWidget(summaryLabel_);
    exportButton_ = new QPushButton(tr("Preview / Export Team Routes…"), this);
    exportButton_->setEnabled(false);
    root->addWidget(exportButton_);

    auto *teamRow = new QHBoxLayout;
    auto *teamColumn = new QVBoxLayout;
    auto *taskColumn = new QVBoxLayout;
    teamSelector_ = new QListWidget(this);
    teamSelector_->setMaximumHeight(150);
    tasksList_ = new QListWidget(this);
    teamColumn->addWidget(new QLabel(tr("Teams · color matches map route"), this));
    teamColumn->addWidget(teamSelector_);
    taskColumn->addWidget(new QLabel(tr("Assigned pickups · click to complete or undo"), this));
    taskColumn->addWidget(tasksList_);
    teamRow->addLayout(teamColumn, 1);
    teamRow->addLayout(taskColumn, 2);
    root->addLayout(teamRow, 1);

    unclaimedLabel_ = new QLabel(tr("No event plan yet."), this);
    unclaimedLabel_->setWordWrap(true);
    root->addWidget(unclaimedLabel_);
    statusLabel_ = new QLabel(this);
    statusLabel_->setWordWrap(true);
    root->addWidget(statusLabel_);

    optimizationTimer_ = new QTimer(this);
    optimizationTimer_->setSingleShot(true);
    optimizationTimer_->setInterval(160);
    connect(optimizationTimer_, &QTimer::timeout, this, [this] { optimizeAssignments(); });
    connect(refreshButton, &QPushButton::clicked, this, [this] { refreshProfiles(); });
    connect(exportButton_, &QPushButton::clicked, this, [this] { previewExport(); });
    connect(profileSelector_, &QComboBox::currentIndexChanged,
            this, [this](int) { loadSelectedFleet(); });
    connect(automaticStarts_, &QCheckBox::toggled, this, [this](bool automatic) {
        startingStation_->setEnabled(!automatic);
        scheduleOptimization();
    });
    connect(startingStation_, &QComboBox::currentIndexChanged,
            this, [this](int) { if (!automaticStarts_->isChecked()) scheduleOptimization(); });
    connect(stationLimit_, &QSpinBox::valueChanged,
            this, [this](int) { scheduleOptimization(); });
    connect(teamSelector_, &QListWidget::currentRowChanged, this, [this](int) {
        renderTasks();
        updateMap();
    });
    connect(tasksList_, &QListWidget::itemChanged,
            this, [this](QListWidgetItem *item) { toggleSelectedTask(item); });

    event_.id = newEntityId();
    refreshProfiles();
}

void EventModePanel::refreshProfiles()
{
    const auto previousId = profileSelector_->currentData().toString();
    const QSignalBlocker blocker(profileSelector_);
    profileSelector_->clear();
    profileSelector_->addItem(tr("Select a saved fleet"), QString{});
    std::vector<std::string> warnings;
    const auto profiles = profileStore_.list(&warnings);
    int selected = 0;
    for (const auto &profile : profiles) {
        profileSelector_->addItem(fromUtf8(profile.name.empty() ? std::string{"Unnamed fleet"}
                                                                 : profile.name),
                                  fromUtf8(profile.id));
        if (profileSelector_->itemData(profileSelector_->count() - 1).toString() == previousId) {
            selected = profileSelector_->count() - 1;
        }
    }
    profileSelector_->setCurrentIndex(selected);
    loadSelectedFleet();
    if (!warnings.empty()) {
        showStatus(tr("Some saved fleets could not be read: %1").arg(fromUtf8(warnings.front())), true);
    }
}

void EventModePanel::loadSelectedFleet()
{
    optimizationTimer_->stop();
    const auto profileId = toUtf8(profileSelector_->currentData().toString());
    if (profileId.empty()) {
        selectedFleet_.reset();
        event_.ships.clear();
        event_.teams.clear();
        round_.reset();
        result_.reset();
        exportButton_->setEnabled(false);
        renderTeamList();
        renderTasks();
        renderUnclaimed();
        updateMap();
        summaryLabel_->setText(tr("Select a saved fleet to use its ships as event teams."));
        showStatus(tr("Teams are taken from the saved fleet; edit them in Fleet before the mission."));
        return;
    }

    std::string error;
    selectedFleet_ = profileStore_.load(profileId, &error);
    if (!selectedFleet_) {
        showStatus(fromUtf8(error), true);
        return;
    }
    event_ = {};
    event_.id = newEntityId();
    event_.ships = selectedFleet_->ships;
    for (const auto &ship : selectedFleet_->ships) {
        const auto name = ship.name.empty() ? ship.id : ship.name;
        event_.teams.push_back({newEntityId(), name, {ship.id}, std::nullopt, stationLimit_->value()});
    }
    round_.reset();
    result_.reset();
    exportButton_->setEnabled(false);
    renderTeamList();
    renderTasks();
    renderUnclaimed();
    summaryLabel_->setText(tr("%1 teams · one ship per team").arg(event_.teams.size()));
    showStatus(tr("Team list loaded. Routes recalculate automatically."));
    updateMap();
    scheduleOptimization();
}

void EventModePanel::scheduleOptimization()
{
    if (selectedFleet_) optimizationTimer_->start();
}

void EventModePanel::optimizeAssignments()
{
    if (!selectedFleet_) return;
    for (auto &team : event_.teams) {
        team.maxStationsPerRound = stationLimit_->value();
        if (automaticStarts_->isChecked()) {
            team.startingStationId.reset();
        } else {
            const auto start = toUtf8(startingStation_->currentData().toString());
            team.startingStationId = start.empty()
                ? std::nullopt : std::optional<pyro::core::EntityId>{start};
        }
    }
    pyro::core::EventRound input;
    input.id = newEntityId();
    input.contractAvailability = contractPanel_->contractSet();
    input.dropoffAvailability = contractPanel_->dropoffSet();
    result_ = optimizer_.assignInitial(event_, input, pyro::core::pyroDistanceMatrix());
    exportButton_->setEnabled(true);
    round_ = result_->round;
    renderTeamList();
    renderTasks();
    renderUnclaimed();
    updateMap();
    const auto pickups = contractPanel_->contractSet().totalCount();
    const auto dropoffs = std::count_if(contractPanel_->dropoffSet().countsByStation.begin(),
        contractPanel_->dropoffSet().countsByStation.end(), [](const auto &entry) {
            return entry.second > 0;
        });
    summaryLabel_->setText(tr("%1 teams · %2 pickups · %3 shared dropoff location(s)")
        .arg(event_.teams.size()).arg(pickups).arg(dropoffs));
    showStatus(result_->warnings.empty()
        ? tr("Assignments updated.")
        : tr("Some work could not be routed. See the unassigned list."), !result_->warnings.empty());
}

void EventModePanel::toggleSelectedTask(QListWidgetItem *item)
{
    if (loadingTasks_ || !round_ || item == nullptr) return;
    const int row = teamSelector_->currentRow();
    if (row < 0 || static_cast<std::size_t>(row) >= event_.teams.size()) return;
    const auto &teamId = event_.teams[static_cast<std::size_t>(row)].id;
    const auto taskIndex = static_cast<std::size_t>(tasksList_->row(item));
    if (!pyro::core::toggleTaskCompletion(*round_, teamId, taskIndex)) return;
    result_ = optimizer_.refresh(event_, *round_, pyro::core::pyroDistanceMatrix());
    round_ = result_->round;
    renderTeamList();
    renderTasks();
    renderUnclaimed();
    updateMap();
}

void EventModePanel::renderTeamList()
{
    const int selected = teamSelector_->currentRow();
    const QSignalBlocker blocker(teamSelector_);
    teamSelector_->clear();
    for (const auto &team : event_.teams) {
        QString label = fromUtf8(team.name);
        if (round_) {
            const auto state = round_->teams.find(team.id);
            if (state != round_->teams.end()) label += tr(" · %1").arg(progressName(state->second.progress));
        }
        auto *item = new QListWidgetItem(label, teamSelector_);
        if (result_) {
            const auto route = std::find_if(result_->routePlan.shipRoutes.begin(),
                result_->routePlan.shipRoutes.end(), [&](const pyro::core::ShipRoute &entry) {
                    return !team.shipIds.empty() && entry.shipId == team.shipIds.front();
                });
            if (route != result_->routePlan.shipRoutes.end()) {
                item->setForeground(pyro::ui::routeColor(static_cast<std::size_t>(
                    std::distance(result_->routePlan.shipRoutes.begin(), route))));
            }
        }
    }
    if (teamSelector_->count() > 0) {
        teamSelector_->setCurrentRow(std::clamp(selected, 0, teamSelector_->count() - 1));
    }
}

void EventModePanel::renderTasks()
{
    loadingTasks_ = true;
    tasksList_->clear();
    const int row = teamSelector_->currentRow();
    if (round_ && row >= 0 && static_cast<std::size_t>(row) < event_.teams.size()) {
        const auto state = round_->teams.find(event_.teams[static_cast<std::size_t>(row)].id);
        if (state != round_->teams.end()) {
            for (const auto &task : state->second.tasks) {
                auto *item = new QListWidgetItem(
                    tr("%1 · %2 pickups").arg(stationName(task.stationId))
                        .arg(task.assignedContractCount), tasksList_);
                item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                item->setCheckState(task.completed ? Qt::Checked : Qt::Unchecked);
            }
        }
    }
    if (tasksList_->count() == 0) tasksList_->addItem(tr("No pickup locations assigned"));
    loadingTasks_ = false;
}

void EventModePanel::renderUnclaimed()
{
    if (!result_) {
        unclaimedLabel_->setText(tr("Unassigned work will appear here."));
        return;
    }
    if (result_->unclaimedContractsByStation.empty()) {
        unclaimedLabel_->setText(tr("Unassigned pickups: none"));
        return;
    }
    QStringList lines;
    for (const auto &[stationId, count] : result_->unclaimedContractsByStation) {
        lines.push_back(tr("%1: %2").arg(stationName(stationId)).arg(count));
    }
    unclaimedLabel_->setText(tr("Unassigned pickups:\n%1").arg(lines.join("\n")));
}

void EventModePanel::updateMap()
{
    if (result_) {
        mapWidget_->setRoutePlan(result_->routePlan);
        const int row = teamSelector_->currentRow();
        if (row >= 0 && static_cast<std::size_t>(row) < event_.teams.size()) {
            const auto &team = event_.teams[static_cast<std::size_t>(row)];
            mapWidget_->setHighlightedShipId(team.shipIds.empty()
                ? QString{} : fromUtf8(team.shipIds.front()));
        }
    } else {
        mapWidget_->clearRoutePlan();
        mapWidget_->setHighlightedShipId({});
    }
}

void EventModePanel::previewExport()
{
    if (!result_) return;
    const pyro::ui::EventAssignmentRenderer renderer;
    const QImage image = renderer.render(event_, *result_);
    if (image.isNull()) {
        showStatus(tr("Could not render the event route image."), true);
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Event Team Routes Preview"));
    dialog.resize(1180, 850);
    auto *layout = new QVBoxLayout(&dialog);
    auto *scroll = new QScrollArea(&dialog);
    scroll->setWidgetResizable(false);
    auto *preview = new QLabel(scroll);
    preview->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    preview->setPixmap(QPixmap::fromImage(image));
    scroll->setWidget(preview);
    layout->addWidget(scroll, 1);

    auto *message = new QLabel(
        tr("Each panel shows one team's route by itself, so overlapping routes stay readable."), &dialog);
    message->setWordWrap(true);
    layout->addWidget(message);

    auto *buttons = new QHBoxLayout;
    auto *saveButton = new QPushButton(tr("Save PNG…"), &dialog);
    auto *copyButton = new QPushButton(tr("Copy Image to Clipboard"), &dialog);
    auto *closeButton = new QPushButton(tr("Close"), &dialog);
    buttons->addStretch(1);
    buttons->addWidget(saveButton);
    buttons->addWidget(copyButton);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    connect(saveButton, &QPushButton::clicked, &dialog, [this, &dialog, &image, message] {
        QString path = QFileDialog::getSaveFileName(
            &dialog, tr("Export event team routes"),
            QDir::home().filePath(QStringLiteral("event-team-routes.png")),
            tr("PNG image (*.png)"));
        if (path.isEmpty()) return;
        if (!path.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)) {
            path += QStringLiteral(".png");
        }
        if (!image.save(path, "PNG")) {
            message->setText(tr("Could not save PNG to %1").arg(path));
            showStatus(tr("Could not save event route image."), true);
            return;
        }
        message->setText(tr("Saved PNG to %1").arg(path));
        showStatus(tr("Exported event team route PNG."));
    });
    connect(copyButton, &QPushButton::clicked, &dialog, [this, &image, message] {
        QApplication::clipboard()->setImage(image);
        message->setText(tr("Event team routes copied to the clipboard."));
        showStatus(tr("Copied event team routes to clipboard."));
    });
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void EventModePanel::activate()
{
    updateMap();
    renderTasks();
    renderUnclaimed();
    scheduleOptimization();
}

void EventModePanel::contractsChanged()
{
    scheduleOptimization();
}

void EventModePanel::showStatus(const QString &message, bool isError)
{
    statusLabel_->setText(message);
    statusLabel_->setStyleSheet(isError ? QStringLiteral("color: #c0392b;") : QString{});
}
