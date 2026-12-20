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
#include <QDoubleSpinBox>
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
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QSettings>
#include <QTabWidget>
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

QString stationName(const pyro::core::EntityId &stationId, const ContractPanel *contracts)
{
    for (const auto &station : contracts->stations()) {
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
    auto *tabs = new QTabWidget(this);
    auto *planPage = new QWidget(tabs);
    auto *planLayout = new QVBoxLayout(planPage);
    auto *teamPage = new QWidget(tabs);
    auto *teamLayout = new QVBoxLayout(teamPage);
    tabs->addTab(planPage, tr("Event Plan"));
    tabs->addTab(teamPage, tr("Teams"));
    root->addWidget(tabs);

    auto *intro = new QLabel(
        tr("Set pickup and dropoff counts on the map. Assignments update automatically. "
           "Teams are configured in the Teams tab before the event."), planPage);
    intro->setWordWrap(true);
    planLayout->addWidget(intro);

    auto *teamIntro = new QLabel(tr("Define each team lead, ship owner, ship prefab, and extra landing/takeoff minutes per stop."), teamPage);
    teamIntro->setWordWrap(true);
    teamLayout->addWidget(teamIntro);
    auto *eventSaveRow = new QHBoxLayout;
    eventName_ = new QLineEdit(teamPage);
    eventName_->setPlaceholderText(tr("Event name"));
    auto *saveEventButton = new QPushButton(tr("Save Event Setup"), teamPage);
    eventSaveRow->addWidget(eventName_, 1);
    eventSaveRow->addWidget(saveEventButton);
    teamLayout->addLayout(eventSaveRow);
    auto *eventLoadRow = new QHBoxLayout;
    savedEventSelector_ = new QComboBox(teamPage);
    savedEventSelector_->setPlaceholderText(tr("Choose a saved event"));
    auto *loadEventButton = new QPushButton(tr("Load"), teamPage);
    auto *deleteEventButton = new QPushButton(tr("Delete"), teamPage);
    eventLoadRow->addWidget(savedEventSelector_, 1);
    eventLoadRow->addWidget(loadEventButton);
    eventLoadRow->addWidget(deleteEventButton);
    teamLayout->addLayout(eventLoadRow);
    auto *teamButtons = new QHBoxLayout;
    auto *addTeamButton = new QPushButton(tr("Add Team"), teamPage);
    auto *removeTeamButton = new QPushButton(tr("Remove Selected Team"), teamPage);
    auto *refreshButton = new QPushButton(tr("Refresh Prefabs"), teamPage);
    teamButtons->addWidget(addTeamButton);
    teamButtons->addWidget(removeTeamButton);
    teamButtons->addStretch(1);
    teamButtons->addWidget(refreshButton);
    teamLayout->addLayout(teamButtons);
    teamConfigTable_ = new QTableWidget(teamPage);
    teamConfigTable_->setColumnCount(6);
    teamConfigTable_->setHorizontalHeaderLabels({tr("Team lead"), tr("Ship owner/name"), tr("Ship prefab"), tr("Pilot extra min / stop"), tr("Box monkeys"), tr("Handling min / stop")});
    teamConfigTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    teamConfigTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    teamConfigTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    teamConfigTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    teamConfigTable_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    teamConfigTable_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    teamConfigTable_->verticalHeader()->setVisible(false);
    teamLayout->addWidget(teamConfigTable_, 1);

    automaticStarts_ = new QCheckBox(tr("Choose a starting station for each team automatically"), this);
    automaticStarts_->setChecked(true);
    planLayout->addWidget(automaticStarts_);

    auto *startForm = new QFormLayout;
    startingStation_ = new QComboBox(this);
    startingStation_->addItem(tr("Choose starting station"), QString{});
    for (const auto &station : contractPanel_->stations()) {
        startingStation_->addItem(fromUtf8(station.name), fromUtf8(station.id));
    }
    startingStation_->setEnabled(false);
    startingStation_->setCurrentIndex(1);
    startForm->addRow(tr("One start for all teams"), startingStation_);
    stationLimit_ = new QSpinBox(this);
    stationLimit_->setRange(1, static_cast<int>(contractPanel_->stations().size()));
    stationLimit_->setValue(3);
    startForm->addRow(tr("Max locations per team"), stationLimit_);
    planLayout->addLayout(startForm);

    auto *tip = new QLabel(
        tr("The location limit is used when the teams can cover all pickup locations. "
           "If there are too few teams, it is relaxed so all available work can be assigned."), this);
    tip->setWordWrap(true);
    planLayout->addWidget(tip);

    summaryLabel_ = new QLabel(tr("Define teams to start planning."), planPage);
    summaryLabel_->setWordWrap(true);
    planLayout->addWidget(summaryLabel_);
    exportButton_ = new QPushButton(tr("Preview / Export Team Routes…"), this);
    exportButton_->setEnabled(false);
    planLayout->addWidget(exportButton_);
    auto *clearButton = new QPushButton(tr("Quick Clear Contracts and Route"), planPage);
    planLayout->addWidget(clearButton);

    auto *teamRow = new QHBoxLayout;
    auto *teamColumn = new QVBoxLayout;
    auto *taskColumn = new QVBoxLayout;
    teamSelector_ = new QListWidget(planPage);
    teamSelector_->setMaximumHeight(150);
    tasksList_ = new QListWidget(planPage);
    teamColumn->addWidget(new QLabel(tr("Teams · color matches map route"), planPage));
    teamColumn->addWidget(teamSelector_);
    taskColumn->addWidget(new QLabel(tr("Assigned pickups · click to complete or undo"), planPage));
    taskColumn->addWidget(tasksList_);
    teamRow->addLayout(teamColumn, 1);
    teamRow->addLayout(taskColumn, 2);
    planLayout->addLayout(teamRow, 1);

    unclaimedLabel_ = new QLabel(tr("No event plan yet."), this);
    unclaimedLabel_->setWordWrap(true);
    planLayout->addWidget(unclaimedLabel_);
    statusLabel_ = new QLabel(this);
    statusLabel_->setWordWrap(true);
    root->addWidget(statusLabel_);

    optimizationTimer_ = new QTimer(this);
    optimizationTimer_->setSingleShot(true);
    optimizationTimer_->setInterval(160);
    connect(optimizationTimer_, &QTimer::timeout, this, [this] { optimizeAssignments(); });
    connect(refreshButton, &QPushButton::clicked, this, [this] { refreshProfiles(); });
    connect(saveEventButton, &QPushButton::clicked, this, [this] { saveEventProfile(); });
    connect(loadEventButton, &QPushButton::clicked, this, [this] { loadEventProfile(); });
    connect(deleteEventButton, &QPushButton::clicked, this, [this] { deleteEventProfile(); });
    connect(eventName_, &QLineEdit::textEdited, this, [this](const QString &name) { event_.name = toUtf8(name); });
    connect(addTeamButton, &QPushButton::clicked, this, [this] {
        const int row = teamConfigTable_->rowCount();
        appendTeamRow(tr("Team %1 lead").arg(row + 1), tr("Team %1 ship").arg(row + 1));
        rebuildTeamsFromTable();
    });
    connect(removeTeamButton, &QPushButton::clicked, this, [this] {
        const int row = teamConfigTable_->currentRow();
        if (row >= 0) { teamConfigTable_->removeRow(row); rebuildTeamsFromTable(); }
    });
    connect(teamConfigTable_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *) { rebuildTeamsFromTable(); });
    connect(clearButton, &QPushButton::clicked, this, [this] {
        optimizationTimer_->stop();
        contractPanel_->resetCounts();
        optimizationTimer_->stop();
        result_.reset(); round_.reset();
        exportButton_->setEnabled(false);
        renderTeamList(); renderTasks(); renderUnclaimed(); updateMap();
        showStatus(tr("Contract counts and event route cleared."));
    });
    connect(exportButton_, &QPushButton::clicked, this, [this] { previewExport(); });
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
    QSettings teamSettings;
    const int savedTeams = teamSettings.beginReadArray(QStringLiteral("eventTeams"));
    for (int index = 0; index < savedTeams; ++index) {
        teamSettings.setArrayIndex(index);
        appendTeamRow(teamSettings.value(QStringLiteral("lead")).toString(),
                      teamSettings.value(QStringLiteral("owner")).toString(),
                      teamSettings.value(QStringLiteral("prefabId")).toString(),
                      teamSettings.value(QStringLiteral("stopoverBiasMinutes"), 0.0).toDouble(),
                      teamSettings.value(QStringLiteral("boxMonkeyCount"), 0).toInt(),
                      teamSettings.value(QStringLiteral("cargoHandlingMinutesPerStop"), 5.0).toDouble());
    }
    teamSettings.endArray();
    refreshProfiles();
}

void EventModePanel::setDistanceMatrix(std::shared_ptr<const pyro::core::DistanceMatrix> distances)
{
    distances_ = std::move(distances);
    scheduleOptimization();
}

void EventModePanel::refreshWorldLocations()
{
    const auto previous = startingStation_->currentData().toString();
    const QSignalBlocker blocker(startingStation_);
    startingStation_->clear();
    startingStation_->addItem(tr("Choose starting station"), QString{});
    for (const auto &station : contractPanel_->stations())
        startingStation_->addItem(fromUtf8(station.name), fromUtf8(station.id));
    const int index = startingStation_->findData(previous);
    startingStation_->setCurrentIndex(index >= 0 ? index : (startingStation_->count() > 1 ? 1 : 0));
    stationLimit_->setMaximum(static_cast<int>(contractPanel_->stations().size()));
    scheduleOptimization();
}

void EventModePanel::appendTeamRow(const QString &lead, const QString &owner,
                                   const QString &prefabId, double stopoverBiasMinutes,
                                   int boxMonkeyCount, double cargoHandlingMinutesPerStop)
{
    const int row = teamConfigTable_->rowCount();
    teamConfigTable_->insertRow(row);
    teamConfigTable_->setItem(row, 0, new QTableWidgetItem(lead));
    teamConfigTable_->setItem(row, 1, new QTableWidgetItem(owner));
    auto *prefab = new QComboBox(teamConfigTable_);
    prefab->addItem(tr("Select ship prefab"), QString{});
    std::string error;
    for (const auto &entry : prefabStore_.list(&error)) {
        prefab->addItem(tr("%1 · %2 × 100K km/s")
            .arg(fromUtf8(entry.name)).arg(entry.travelSpeed100kKmPerSec, 0, 'f', 2),
            fromUtf8(entry.id));
    }
    const int selected = prefab->findData(prefabId);
    if (selected >= 0) prefab->setCurrentIndex(selected);
    teamConfigTable_->setCellWidget(row, 2, prefab);
    connect(prefab, &QComboBox::currentIndexChanged, this, [this](int) { rebuildTeamsFromTable(); });
    auto *stopover = new QDoubleSpinBox(teamConfigTable_);
    stopover->setRange(0.0, 240.0);
    stopover->setDecimals(1);
    stopover->setSingleStep(0.5);
    stopover->setValue(std::max(0.0, stopoverBiasMinutes));
    stopover->setToolTip(tr("Extra minutes added for each pickup and dropoff stop to account for pilot landing/takeoff time."));
    teamConfigTable_->setCellWidget(row, 3, stopover);
    connect(stopover, &QDoubleSpinBox::valueChanged, this, [this](double) { rebuildTeamsFromTable(); });
    auto *boxMonkeys = new QSpinBox(teamConfigTable_);
    boxMonkeys->setRange(0, 100);
    boxMonkeys->setValue(std::clamp(boxMonkeyCount, 0, 100));
    boxMonkeys->setToolTip(tr("Box monkeys assigned to this team, excluding the pilot. At three or more, the pilot does not contribute to cargo handling."));
    teamConfigTable_->setCellWidget(row, 4, boxMonkeys);
    connect(boxMonkeys, &QSpinBox::valueChanged, this, [this](int) { rebuildTeamsFromTable(); });
    auto *handling = new QDoubleSpinBox(teamConfigTable_);
    handling->setRange(0.0, 240.0);
    handling->setDecimals(1);
    handling->setSingleStep(0.5);
    handling->setValue(std::clamp(cargoHandlingMinutesPerStop, 0.0, 240.0));
    handling->setToolTip(tr("Base cargo handling time per pickup/dropoff. Each box monkey removes 60 seconds; the pilot removes 30 seconds only when the team has fewer than three box monkeys."));
    teamConfigTable_->setCellWidget(row, 5, handling);
    connect(handling, &QDoubleSpinBox::valueChanged, this, [this](double) { rebuildTeamsFromTable(); });
}

void EventModePanel::refreshProfiles()
{
    refreshSavedEvents();
    const auto prefabs = prefabStore_.list();
    for (int row = 0; row < teamConfigTable_->rowCount(); ++row) {
        auto *combo = qobject_cast<QComboBox *>(teamConfigTable_->cellWidget(row, 2));
        if (!combo) continue;
        const auto previous = combo->currentData().toString();
        const QSignalBlocker blocker(combo);
        combo->clear(); combo->addItem(tr("Select ship prefab"), QString{});
        int selected = 0;
        for (const auto &entry : prefabs) {
            combo->addItem(tr("%1 · %2 × 100K km/s")
                .arg(fromUtf8(entry.name)).arg(entry.travelSpeed100kKmPerSec, 0, 'f', 2),
                fromUtf8(entry.id));
            if (combo->itemData(combo->count() - 1).toString() == previous) selected = combo->count() - 1;
        }
        combo->setCurrentIndex(selected);
    }
    rebuildTeamsFromTable();
}

void EventModePanel::refreshSavedEvents()
{
    const QString selectedName = savedEventSelector_->currentData().toString();
    QSettings settings;
    const auto profiles = settings.value(QStringLiteral("savedEventProfiles")).toList();
    const QSignalBlocker blocker(savedEventSelector_);
    savedEventSelector_->clear();
    savedEventSelector_->addItem(tr("Choose a saved event"), QString{});
    int selected = 0;
    for (const auto &entry : profiles) {
        const auto profile = entry.toMap();
        const QString name = profile.value(QStringLiteral("name")).toString();
        if (name.isEmpty()) continue;
        savedEventSelector_->addItem(name, name);
        if (name == selectedName) selected = savedEventSelector_->count() - 1;
    }
    savedEventSelector_->setCurrentIndex(selected);
}

void EventModePanel::saveEventProfile()
{
    const QString name = eventName_->text().trimmed();
    if (name.isEmpty()) {
        showStatus(tr("Enter an event name before saving."), true);
        return;
    }
    QVariantList teams;
    for (int row = 0; row < teamConfigTable_->rowCount(); ++row) {
        const auto *lead = teamConfigTable_->item(row, 0);
        const auto *owner = teamConfigTable_->item(row, 1);
        const auto *prefab = qobject_cast<QComboBox *>(teamConfigTable_->cellWidget(row, 2));
        teams.push_back(QVariantMap{
            {QStringLiteral("lead"), lead ? lead->text() : QString{}},
            {QStringLiteral("owner"), owner ? owner->text() : QString{}},
            {QStringLiteral("prefabId"), prefab ? prefab->currentData().toString() : QString{}},
            {QStringLiteral("stopoverBiasMinutes"),
             qobject_cast<QDoubleSpinBox *>(teamConfigTable_->cellWidget(row, 3))
                 ? qobject_cast<QDoubleSpinBox *>(teamConfigTable_->cellWidget(row, 3))->value() : 0.0},
            {QStringLiteral("boxMonkeyCount"),
             qobject_cast<QSpinBox *>(teamConfigTable_->cellWidget(row, 4))
                 ? qobject_cast<QSpinBox *>(teamConfigTable_->cellWidget(row, 4))->value() : 0},
            {QStringLiteral("cargoHandlingMinutesPerStop"),
             qobject_cast<QDoubleSpinBox *>(teamConfigTable_->cellWidget(row, 5))
                 ? qobject_cast<QDoubleSpinBox *>(teamConfigTable_->cellWidget(row, 5))->value() : 5.0},
        });
    }
    QSettings settings;
    auto profiles = settings.value(QStringLiteral("savedEventProfiles")).toList();
    auto existing = std::find_if(profiles.begin(), profiles.end(), [&](const QVariant &entry) {
        return entry.toMap().value(QStringLiteral("name")).toString() == name;
    });
    if (existing != profiles.end()
        && QMessageBox::question(this, tr("Replace saved event"),
               tr("A saved event named '%1' already exists. Replace it?").arg(name),
               QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) {
        return;
    }
    const QVariantMap profile{
        {QStringLiteral("name"), name},
        {QStringLiteral("automaticStarts"), automaticStarts_->isChecked()},
        {QStringLiteral("startingStationId"), startingStation_->currentData().toString()},
        {QStringLiteral("stationLimit"), stationLimit_->value()},
        {QStringLiteral("teams"), teams},
    };
    if (existing == profiles.end()) profiles.push_back(profile); else *existing = profile;
    settings.setValue(QStringLiteral("savedEventProfiles"), profiles);
    event_.name = toUtf8(name);
    refreshSavedEvents();
    for (int index = 0; index < savedEventSelector_->count(); ++index) {
        if (savedEventSelector_->itemData(index).toString() == name) {
            savedEventSelector_->setCurrentIndex(index);
            break;
        }
    }
    showStatus(tr("Saved event setup '%1' with team data only.").arg(name));
}

void EventModePanel::loadEventProfile()
{
    const QString name = savedEventSelector_->currentData().toString();
    if (name.isEmpty()) return;
    QSettings settings;
    const auto profiles = settings.value(QStringLiteral("savedEventProfiles")).toList();
    const auto profileIt = std::find_if(profiles.begin(), profiles.end(), [&](const QVariant &entry) {
        return entry.toMap().value(QStringLiteral("name")).toString() == name;
    });
    if (profileIt == profiles.end()) {
        showStatus(tr("Saved event could not be found."), true);
        refreshSavedEvents();
        return;
    }
    const auto profile = profileIt->toMap();
    event_.name = toUtf8(name);
    eventName_->setText(name);
    automaticStarts_->setChecked(profile.value(QStringLiteral("automaticStarts"), true).toBool());
    startingStation_->setCurrentIndex(std::max(0, startingStation_->findData(
        profile.value(QStringLiteral("startingStationId")).toString())));
    stationLimit_->setValue(std::clamp(profile.value(QStringLiteral("stationLimit"), 3).toInt(),
        1, static_cast<int>(contractPanel_->stations().size())));
    teamConfigTable_->setRowCount(0);
    for (const auto &teamValue : profile.value(QStringLiteral("teams")).toList()) {
        const auto team = teamValue.toMap();
        appendTeamRow(team.value(QStringLiteral("lead")).toString(),
                      team.value(QStringLiteral("owner")).toString(),
                      team.value(QStringLiteral("prefabId")).toString(),
                      team.value(QStringLiteral("stopoverBiasMinutes"), 0.0).toDouble(),
                      team.value(QStringLiteral("boxMonkeyCount"), 0).toInt(),
                      team.value(QStringLiteral("cargoHandlingMinutesPerStop"), 5.0).toDouble());
    }
    startingStation_->setEnabled(!automaticStarts_->isChecked());
    rebuildTeamsFromTable();
    showStatus(tr("Loaded '%1'. Current pickup and dropoff counts were left as entered.").arg(name));
}

void EventModePanel::deleteEventProfile()
{
    const QString name = savedEventSelector_->currentData().toString();
    if (name.isEmpty()) return;
    if (QMessageBox::question(this, tr("Delete saved event"),
            tr("Delete the saved event setup '%1'?").arg(name),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
    QSettings settings;
    auto profiles = settings.value(QStringLiteral("savedEventProfiles")).toList();
    profiles.erase(std::remove_if(profiles.begin(), profiles.end(), [&](const QVariant &entry) {
        return entry.toMap().value(QStringLiteral("name")).toString() == name;
    }), profiles.end());
    settings.setValue(QStringLiteral("savedEventProfiles"), profiles);
    refreshSavedEvents();
    showStatus(tr("Deleted saved event setup '%1'.").arg(name));
}

void EventModePanel::rebuildTeamsFromTable()
{
    const auto oldTeams = event_.teams;
    event_.ships.clear(); event_.teams.clear();
    const auto prefabs = prefabStore_.list();
    for (int row = 0; row < teamConfigTable_->rowCount(); ++row) {
        auto *leadItem = teamConfigTable_->item(row, 0);
        auto *ownerItem = teamConfigTable_->item(row, 1);
        auto *combo = qobject_cast<QComboBox *>(teamConfigTable_->cellWidget(row, 2));
        auto *stopover = qobject_cast<QDoubleSpinBox *>(teamConfigTable_->cellWidget(row, 3));
        auto *boxMonkeys = qobject_cast<QSpinBox *>(teamConfigTable_->cellWidget(row, 4));
        auto *handling = qobject_cast<QDoubleSpinBox *>(teamConfigTable_->cellWidget(row, 5));
        if (!combo || combo->currentData().toString().isEmpty()) continue;
        const auto prefabId = toUtf8(combo->currentData().toString());
        const auto prefab = std::find_if(prefabs.begin(), prefabs.end(), [&](const auto &candidate) { return candidate.id == prefabId; });
        if (prefab == prefabs.end()) continue;
        pyro::core::EntityId teamId = newEntityId();
        pyro::core::EntityId shipId = newEntityId();
        std::optional<pyro::core::EntityId> starting;
        const auto prior = static_cast<std::size_t>(row) < oldTeams.size() ? std::optional{oldTeams[static_cast<std::size_t>(row)]} : std::nullopt;
        if (prior) {
            teamId = prior->id; starting = prior->startingStationId;
            if (!prior->shipIds.empty()) shipId = prior->shipIds.front();
        }
        auto ownerName = ownerItem ? toUtf8(ownerItem->text()) : std::string{};
        if (ownerName.empty()) ownerName = prefab->name;
        std::string shipName = prefab->name;
        int samePrefabCount = 0;
        for (const auto &ship : event_.ships) if (ship.prefabId == prefabId) ++samePrefabCount;
        if (samePrefabCount == 1) {
            for (auto &ship : event_.ships) {
                if (ship.prefabId == prefabId && ship.name == prefab->name) ship.name = prefab->name + " 1";
            }
            shipName += " 2";
        } else if (samePrefabCount > 1) {
            shipName += " " + std::to_string(samePrefabCount + 1);
        }
        event_.ships.push_back({shipId, shipName, prefab->containerCapacity, prefabId,
                                prefab->travelSpeed100kKmPerSec});
        pyro::core::Team team{teamId, ownerName, {shipId}, starting, stationLimit_->value(), {}};
        team.leadName = leadItem ? toUtf8(leadItem->text()) : std::string{};
        team.stopoverBiasMinutes = stopover ? stopover->value() : 0.0;
        team.boxMonkeyCount = boxMonkeys ? boxMonkeys->value() : 0;
        team.cargoHandlingMinutesPerStop = handling ? handling->value() : 5.0;
        event_.teams.push_back(std::move(team));
    }
    QSettings teamSettings;
    teamSettings.beginWriteArray(QStringLiteral("eventTeams"));
    for (int row = 0; row < teamConfigTable_->rowCount(); ++row) {
        teamSettings.setArrayIndex(row);
        if (const auto *lead = teamConfigTable_->item(row, 0)) teamSettings.setValue(QStringLiteral("lead"), lead->text());
        if (const auto *owner = teamConfigTable_->item(row, 1)) teamSettings.setValue(QStringLiteral("owner"), owner->text());
        if (const auto *combo = qobject_cast<QComboBox *>(teamConfigTable_->cellWidget(row, 2)))
            teamSettings.setValue(QStringLiteral("prefabId"), combo->currentData().toString());
        if (const auto *stopover = qobject_cast<QDoubleSpinBox *>(teamConfigTable_->cellWidget(row, 3)))
            teamSettings.setValue(QStringLiteral("stopoverBiasMinutes"), stopover->value());
        if (const auto *boxMonkeys = qobject_cast<QSpinBox *>(teamConfigTable_->cellWidget(row, 4)))
            teamSettings.setValue(QStringLiteral("boxMonkeyCount"), boxMonkeys->value());
        if (const auto *handling = qobject_cast<QDoubleSpinBox *>(teamConfigTable_->cellWidget(row, 5)))
            teamSettings.setValue(QStringLiteral("cargoHandlingMinutesPerStop"), handling->value());
    }
    teamSettings.endArray();
    round_.reset();
    result_.reset();
    exportButton_->setEnabled(!event_.teams.empty());
    renderTeamList();
    renderTasks();
    renderUnclaimed();
    summaryLabel_->setText(tr("%1 teams · one ship per team").arg(event_.teams.size()));
    showStatus(event_.teams.empty() ? tr("Add teams and choose a ship prefab to begin.") : tr("Team configuration updated."));
    updateMap();
    scheduleOptimization();
}

void EventModePanel::scheduleOptimization()
{
    if (active_ && !event_.teams.empty()) optimizationTimer_->start();
}

void EventModePanel::optimizeAssignments()
{
    if (!active_ || event_.teams.empty()) return;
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
    result_ = optimizer_.assignInitial(event_, input, distances_ ? *distances_ : pyro::core::pyroDistanceMatrix(),
        {contractPanel_->maxBoxSizeScu(), contractPanel_->estimatedBoxesPerContract()});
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
    QString summary = tr("%1 teams · %2 pickups · %3 shared dropoff location(s)")
        .arg(event_.teams.size()).arg(pickups).arg(dropoffs);
    summary += tr(" · Jumpgates: %1").arg(result_->routePlan.jumpgateCount);
    if (!result_->routePlan.jumpgateCountComplete) {
        summary += tr(" (count incomplete: cross-system connection unmapped)");
    }
    if (!result_->routePlan.distanceComplete) {
        summary += tr(" · Distance total incomplete: one or more legs have no sourced Gm value");
    }
    std::size_t activeTeamsWithWork = 0;
    for (const auto &[teamId, state] : result_->round.teams) {
        (void)teamId;
        if (std::any_of(state.tasks.begin(), state.tasks.end(), [](const auto &task) { return !task.completed; }))
            ++activeTeamsWithWork;
    }
    if (activeTeamsWithWork > 0
        && result_->teamEstimatedReturnMinutes.size() >= activeTeamsWithWork) {
        std::vector<double> returnTimes;
        for (const auto &[teamId, minutes] : result_->teamEstimatedReturnMinutes) {
            (void)teamId;
            returnTimes.push_back(minutes);
        }
        const auto [shortest, longest] = std::minmax_element(returnTimes.begin(), returnTimes.end());
        summary += tr(" · Estimated return window: %1–%2 min")
            .arg(*shortest, 0, 'f', 1).arg(*longest, 0, 'f', 1);
    } else if (activeTeamsWithWork > 0) {
        summary += tr(" · Set travel speed on the ship prefabs for return-time estimates");
    }
    summaryLabel_->setText(summary);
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
    result_ = optimizer_.refresh(event_, *round_, distances_ ? *distances_ : pyro::core::pyroDistanceMatrix());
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
        QString label = team.leadName.empty()
            ? fromUtf8(team.name)
            : tr("%1 — %2").arg(fromUtf8(team.name), fromUtf8(team.leadName));
        if (result_) {
            const auto time = result_->teamEstimatedReturnMinutes.find(team.id);
            if (time != result_->teamEstimatedReturnMinutes.end())
                label += tr(" · %1 min").arg(time->second, 0, 'f', 1);
        }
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
                    tr("%1 · %2 pickups").arg(stationName(task.stationId, contractPanel_))
                        .arg(task.assignedContractCount), tasksList_);
                if (!task.contractIds.empty()) {
                    QStringList ids;
                    for (const auto &id : task.contractIds) ids.push_back(fromUtf8(id));
                    item->setToolTip(tr("Contracts: %1").arg(ids.join(", ")));
                }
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
        lines.push_back(tr("%1: %2").arg(stationName(stationId, contractPanel_)).arg(count));
    }
    unclaimedLabel_->setText(tr("Unassigned pickups:\n%1").arg(lines.join("\n")));
}

void EventModePanel::updateMap()
{
    if (!active_) return;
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
    auto *copyTextButton = new QPushButton(tr("Copy Route Text"), &dialog);
    auto *closeButton = new QPushButton(tr("Close"), &dialog);
    buttons->addStretch(1);
    buttons->addWidget(saveButton);
    buttons->addWidget(copyButton);
    buttons->addWidget(copyTextButton);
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
    connect(copyTextButton, &QPushButton::clicked, this, [this, message] {
        QStringList teamRoutes;
        for (const auto &team : event_.teams) {
            const auto route = std::find_if(result_->routePlan.shipRoutes.begin(),
                result_->routePlan.shipRoutes.end(), [&](const pyro::core::ShipRoute &entry) {
                    return !team.shipIds.empty() && entry.shipId == team.shipIds.front();
                });

            QStringList stations;
            if (route != result_->routePlan.shipRoutes.end()) {
                if (route->route.startingStationId) {
                    stations.push_back(stationName(*route->route.startingStationId, contractPanel_));
                }
                for (const auto &stop : route->route.stops) {
                    stations.push_back(stationName(stop.stationId, contractPanel_));
                }
            }
            if (!stations.isEmpty()) {
                teamRoutes.push_back(tr("Team %1: %2")
                    .arg(fromUtf8(team.name), stations.join(QStringLiteral("->"))));
            }
        }

        if (teamRoutes.isEmpty()) {
            message->setText(tr("There are no assigned team routes to copy."));
            return;
        }
        QApplication::clipboard()->setText(teamRoutes.join(QLatin1Char('\n')));
        message->setText(tr("Team route text copied to the clipboard."));
        showStatus(tr("Copied team route text to clipboard."));
    });
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void EventModePanel::activate()
{
    active_ = true;
    updateMap();
    renderTasks();
    renderUnclaimed();
    scheduleOptimization();
}

void EventModePanel::deactivate()
{
    active_ = false;
    optimizationTimer_->stop();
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
