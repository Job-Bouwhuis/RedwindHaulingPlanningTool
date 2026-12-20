#include "UI/Panels/FleetPanel.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QInputDialog>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QUuid>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <utility>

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

} // namespace

FleetPanel::FleetPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);

    auto *profileRow = new QHBoxLayout;
    profileRow->addWidget(new QLabel(tr("Fleet profile"), this));
    profileSelector_ = new QComboBox(this);
    profileSelector_->setMinimumWidth(140);
    profileRow->addWidget(profileSelector_, 1);
    root->addLayout(profileRow);

    auto *profileActions = new QHBoxLayout;
    auto *newButton = new QPushButton(tr("New Fleet"), this);
    auto *duplicateButton = new QPushButton(tr("Duplicate"), this);
    auto *saveButton = new QPushButton(tr("Save"), this);
    deleteProfileButton_ = new QPushButton(tr("Delete"), this);
    profileActions->addWidget(newButton);
    profileActions->addWidget(duplicateButton);
    profileActions->addWidget(saveButton);
    profileActions->addWidget(deleteProfileButton_);
    root->addLayout(profileActions);

    auto *form = new QFormLayout;
    fleetName_ = new QLineEdit(this);
    fleetName_->setPlaceholderText(tr("Unnamed fleet"));
    form->addRow(tr("Fleet name"), fleetName_);
    root->addLayout(form);

    shipsTable_ = new QTableWidget(this);
    shipsTable_->setColumnCount(4);
    shipsTable_->setHorizontalHeaderLabels({tr("Ship name"), tr("Container slots"), tr("Capacity (SCU)"), tr("Avg speed (100K km/s)")});
    shipsTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    shipsTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    shipsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    shipsTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    shipsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    shipsTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    shipsTable_->verticalHeader()->setVisible(false);
    root->addWidget(shipsTable_, 1);

    auto *shipActions = new QHBoxLayout;
    auto *addShipButton = new QPushButton(tr("Add Ship"), this);
    auto *addPrefabButton = new QPushButton(tr("Add Ship Prefab…"), this);
    auto *savePrefabButton = new QPushButton(tr("Save Selected as Prefab…"), this);
    auto *managePrefabsButton = new QPushButton(tr("Manage Prefabs…"), this);
    auto *quickAddButton = new QPushButton(tr("Ship Preview / Quick Add…"), this);
    auto *removeShipButton = new QPushButton(tr("Remove Ship"), this);
    auto *moveUpButton = new QPushButton(tr("Move Up"), this);
    auto *moveDownButton = new QPushButton(tr("Move Down"), this);
    capacitySummary_ = new QLabel(this);
    capacitySummary_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    shipActions->addWidget(addShipButton);
    shipActions->addWidget(addPrefabButton);
    shipActions->addWidget(removeShipButton);
    moveUpButton->setText(QStringLiteral("↑"));
    moveUpButton->setAccessibleName(tr("Move selected ship up"));
    moveDownButton->setText(QStringLiteral("↓"));
    moveDownButton->setAccessibleName(tr("Move selected ship down"));
    shipActions->addWidget(moveUpButton);
    shipActions->addWidget(moveDownButton);
    root->addLayout(shipActions);

    auto *shipActionsMore = new QHBoxLayout;
    shipActionsMore->addWidget(savePrefabButton);
    shipActionsMore->addWidget(managePrefabsButton);
    shipActionsMore->addWidget(quickAddButton);
    shipActionsMore->addWidget(capacitySummary_);
    root->addLayout(shipActionsMore);

    shipPreviewLabel_ = new QLabel(tr("Select a ship to preview its fleet entry."), this);
    root->addWidget(shipPreviewLabel_);

    statusLabel_ = new QLabel(this);
    statusLabel_->setWordWrap(true);
    root->addWidget(statusLabel_);

    connect(profileSelector_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index < 0) {
            return;
        }
        const auto requestedId = toUtf8(profileSelector_->itemData(index).toString());
        if (requestedId == activeFleet_.id) {
            return;
        }
        if (!confirmDiscardChanges(tr("switch profiles"))) {
            const QSignalBlocker blocker(profileSelector_);
            for (int current = 0; current < profileSelector_->count(); ++current) {
                if (toUtf8(profileSelector_->itemData(current).toString()) == activeFleet_.id) {
                    profileSelector_->setCurrentIndex(current);
                    break;
                }
            }
            return;
        }
        loadProfile(requestedId);
    });
    connect(fleetName_, &QLineEdit::textEdited, this, [this](const QString &name) {
        activeFleet_.name = toUtf8(name);
        setDirty(true);
        refreshProfiles();
    });
    connect(shipsTable_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (item->column() == 0) {
            updateShipName(item->row(), item->text());
        }
    });
    connect(shipsTable_, &QTableWidget::currentCellChanged, this,
            [this](int, int, int, int) { updateShipPreview(); });
    connect(newButton, &QPushButton::clicked, this, [this] { createFleet(); });
    connect(duplicateButton, &QPushButton::clicked, this, [this] { duplicateFleet(); });
    connect(saveButton, &QPushButton::clicked, this, [this] { saveCurrentProfile(); });
    connect(deleteProfileButton_, &QPushButton::clicked, this, [this] { deleteCurrentProfile(); });
    connect(addShipButton, &QPushButton::clicked, this, [this] { addShip(); });
    connect(addPrefabButton, &QPushButton::clicked, this, [this] { addShipFromPrefab(); });
    connect(savePrefabButton, &QPushButton::clicked, this, [this] { saveSelectedShipAsPrefab(); });
    connect(managePrefabsButton, &QPushButton::clicked, this, [this] { manageShipPrefabs(); });
    connect(quickAddButton, &QPushButton::clicked,
            this, [this] { showQuickAddDialog(); });
    connect(removeShipButton, &QPushButton::clicked, this, [this] { removeSelectedShip(); });
    connect(moveUpButton, &QPushButton::clicked, this, [this] { moveSelectedShip(-1); });
    connect(moveDownButton, &QPushButton::clicked, this, [this] { moveSelectedShip(1); });

    activeFleet_ = {newEntityId(), {}, {}};
    refreshProfiles();
    fleetName_->clear();
    renderShips();
    updateCapacitySummary();
    showStatus(tr("Create a fleet or load a saved profile."));
}

void FleetPanel::setSourceShips(const std::vector<pyro::core::SourceShip> &ships)
{
    sourceShips_ = ships;
}

void FleetPanel::refreshProfiles()
{
    const QSignalBlocker blocker(profileSelector_);
    profileSelector_->clear();
    const QString currentName = activeFleet_.name.empty()
        ? tr("Unnamed fleet") : fromUtf8(activeFleet_.name);
    const QString currentLabel = dirty_
        ? tr("%1 — unsaved").arg(currentName) : tr("%1 — current").arg(currentName);
    profileSelector_->addItem(currentLabel, fromUtf8(activeFleet_.id));

    std::vector<std::string> warnings;
    const auto profiles = profileStore_.list(&warnings);
    for (const auto &profile : profiles) {
        if (profile.id == activeFleet_.id) {
            continue;
        }
        const QString label = tr("%1 (%2)").arg(
            profile.name.empty() ? tr("Unnamed fleet") : fromUtf8(profile.name),
            fromUtf8(profile.id.substr(0, std::min<std::size_t>(8, profile.id.size()))));
        profileSelector_->addItem(label, fromUtf8(profile.id));
    }
    profileSelector_->setCurrentIndex(0);
    deleteProfileButton_->setEnabled(activeFleetIsSaved_);
    if (!warnings.empty()) {
        showStatus(tr("Some saved profiles could not be loaded: %1").arg(fromUtf8(warnings.front())), true);
    }
}

void FleetPanel::loadProfile(const pyro::core::EntityId &profileId)
{
    std::string error;
    const auto profile = profileStore_.load(profileId, &error);
    if (!profile) {
        showStatus(fromUtf8(error), true);
        refreshProfiles();
        return;
    }
    activeFleet_ = *profile;
    activeFleetIsSaved_ = true;
    setDirty(false);
    fleetName_->setText(fromUtf8(activeFleet_.name));
    renderShips();
    refreshProfiles();
    updateCapacitySummary();
    showStatus(tr("Loaded fleet profile."));
}

void FleetPanel::renderShips(int selectedRow)
{
    const QSignalBlocker blocker(shipsTable_);
    shipsTable_->clearContents();
    shipsTable_->setRowCount(static_cast<int>(activeFleet_.ships.size()));

    for (std::size_t index = 0; index < activeFleet_.ships.size(); ++index) {
        const auto &ship = activeFleet_.ships[index];
        const int row = static_cast<int>(index);
        auto *name = new QTableWidgetItem(fromUtf8(ship.name));
        name->setData(Qt::UserRole, fromUtf8(ship.id));
        shipsTable_->setItem(row, 0, name);

        auto *capacity = new QSpinBox(shipsTable_);
        capacity->setRange(1, std::numeric_limits<int>::max());
        capacity->setValue(std::max(1, ship.containerCapacity));
        shipsTable_->setCellWidget(row, 1, capacity);
        connect(capacity, &QSpinBox::valueChanged, this, [this, row](int value) {
            updateShipCapacity(row, value);
        });

        auto *total = new QTableWidgetItem(QString::number(ship.totalCapacityScu()));
        total->setFlags(total->flags() & ~Qt::ItemIsEditable);
        shipsTable_->setItem(row, 2, total);

        auto *speed = new QDoubleSpinBox(shipsTable_);
        speed->setRange(0.0, 10000.0);
        speed->setDecimals(2);
        speed->setSingleStep(0.01);
        speed->setValue(ship.travelSpeed100kKmPerSec);
        speed->setToolTip(tr("Average speed in units of 100,000 km/s. 1.00 = 100,000 km/s and 1.01 = 101,000 km/s. Route estimates automatically use 75% of this value. Zero means unspecified."));
        shipsTable_->setCellWidget(row, 3, speed);
        connect(speed, &QDoubleSpinBox::valueChanged, this, [this, row](double value) {
            updateShipTravelSpeed(row, value);
        });
    }

    if (selectedRow >= 0 && selectedRow < shipsTable_->rowCount()) {
        shipsTable_->selectRow(selectedRow);
    }
    updateShipPreview();
}

void FleetPanel::readShipsFromTable()
{
    const int rowCount = shipsTable_->rowCount();
    if (static_cast<int>(activeFleet_.ships.size()) != rowCount) {
        return;
    }
    for (int row = 0; row < rowCount; ++row) {
        if (auto *name = shipsTable_->item(row, 0)) {
            activeFleet_.ships[static_cast<std::size_t>(row)].name = toUtf8(name->text());
        }
        if (auto *capacity = qobject_cast<QSpinBox *>(shipsTable_->cellWidget(row, 1))) {
            activeFleet_.ships[static_cast<std::size_t>(row)].containerCapacity = capacity->value();
        }
        if (auto *speed = qobject_cast<QDoubleSpinBox *>(shipsTable_->cellWidget(row, 3))) {
            activeFleet_.ships[static_cast<std::size_t>(row)].travelSpeed100kKmPerSec = speed->value();
        }
    }
}

void FleetPanel::updateCapacitySummary()
{
    readShipsFromTable();
    std::int64_t totalCapacity = 0;
    for (const auto &ship : activeFleet_.ships) {
        totalCapacity += ship.totalCapacityScu();
    }
    capacitySummary_->setText(tr("Fleet capacity: %1 SCU").arg(totalCapacity));
}

void FleetPanel::setDirty(bool dirty)
{
    dirty_ = dirty;
    refreshProfiles();
}

bool FleetPanel::confirmDiscardChanges(const QString &action)
{
    if (!dirty_) {
        return true;
    }
    const auto choice = QMessageBox::question(
        this, tr("Unsaved fleet changes"),
        tr("Save changes before you %1?").arg(action),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (choice == QMessageBox::Save) {
        return saveCurrentProfile();
    }
    return choice == QMessageBox::Discard;
}

bool FleetPanel::saveCurrentProfile()
{
    readShipsFromTable();
    activeFleet_.name = toUtf8(fleetName_->text());
    std::string error;
    if (!profileStore_.save(activeFleet_, &error)) {
        showStatus(fromUtf8(error), true);
        return false;
    }
    activeFleetIsSaved_ = true;
    setDirty(false);
    refreshProfiles();
    showStatus(tr("Saved fleet profile."));
    return true;
}

void FleetPanel::createFleet()
{
    if (!confirmDiscardChanges(tr("create a new fleet"))) {
        return;
    }
    activeFleet_ = {newEntityId(), {}, {}};
    activeFleetIsSaved_ = false;
    fleetName_->clear();
    renderShips();
    updateCapacitySummary();
    setDirty(false);
    showStatus(tr("New fleet ready. Add ships, then save the profile."));
}

void FleetPanel::duplicateFleet()
{
    if (!confirmDiscardChanges(tr("duplicate this fleet"))) {
        return;
    }
    readShipsFromTable();
    activeFleet_.id = newEntityId();
    activeFleetIsSaved_ = false;
    setDirty(true);
    refreshProfiles();
    showStatus(tr("Fleet copy ready. Save it as a new profile."));
}

void FleetPanel::deleteCurrentProfile()
{
    if (!activeFleetIsSaved_) {
        return;
    }
    if (dirty_) {
        const auto choice = QMessageBox::question(
            this, tr("Delete fleet profile"),
            tr("Delete this saved profile and discard its unsaved changes?"),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
        if (choice != QMessageBox::Yes) {
            return;
        }
    } else if (QMessageBox::question(
                   this, tr("Delete fleet profile"), tr("Delete this saved fleet profile?"),
                   QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) {
        return;
    }

    std::string error;
    if (!profileStore_.remove(activeFleet_.id, &error)) {
        showStatus(fromUtf8(error), true);
        return;
    }
    activeFleet_ = {newEntityId(), {}, {}};
    activeFleetIsSaved_ = false;
    fleetName_->clear();
    renderShips();
    updateCapacitySummary();
    setDirty(false);
    showStatus(tr("Deleted fleet profile."));
}

void FleetPanel::addShip()
{
    readShipsFromTable();
    activeFleet_.ships.push_back({newEntityId(), {}, 1, {}});
    const int newRow = static_cast<int>(activeFleet_.ships.size()) - 1;
    renderShips(newRow);
    updateCapacitySummary();
    setDirty(true);
    updateShipPreview();
    if (auto *name = shipsTable_->item(newRow, 0)) {
        shipsTable_->editItem(name);
    }
}

void FleetPanel::saveSelectedShipAsPrefab()
{
    const int row = shipsTable_->currentRow();
    if (row < 0 || row >= static_cast<int>(activeFleet_.ships.size())) {
        showStatus(tr("Select a ship to save as a prefab."), true);
        return;
    }
    readShipsFromTable();
    const auto &ship = activeFleet_.ships[static_cast<std::size_t>(row)];
    if (sourceShips_.empty()) {
        showStatus(tr("Update Game Data before saving a source-backed ship prefab."), true);
        return;
    }
    QStringList choices;
    for (const auto &sourceShip : sourceShips_)
        choices.push_back(tr("%1 · %2").arg(fromUtf8(sourceShip.name), fromUtf8(sourceShip.className)));
    bool accepted = false;
    const QString choice = QInputDialog::getItem(this, tr("Save Ship Prefab"),
        tr("Upstream ship model"), choices, 0, false, &accepted);
    if (!accepted) return;
    const int selected = choices.indexOf(choice);
    if (selected < 0) return;
    const auto &sourceShip = sourceShips_[static_cast<std::size_t>(selected)];
    std::string readError;
    auto prefabs = prefabStore_.list(&readError);
    if (!readError.empty()) { showStatus(fromUtf8(readError), true); return; }
    const auto existing = std::find_if(prefabs.begin(), prefabs.end(), [&](const auto &prefab) {
        return prefab.sourceUuid == sourceShip.sourceUuid;
    });
    const QString name = fromUtf8(sourceShip.name);
    std::string error;
    const auto prefabId = existing == prefabs.end() ? newEntityId() : existing->id;
    if (!prefabStore_.save({prefabId, toUtf8(name), ship.containerCapacity,
                            ship.travelSpeed100kKmPerSec, sourceShip.sourceUuid, sourceShip.className}, &error)) {
        showStatus(fromUtf8(error), true);
        return;
    }
    showStatus(tr("Saved %1 as a ship prefab.").arg(name));
}

void FleetPanel::manageShipPrefabs()
{
    std::string readError;
    const auto prefabs = prefabStore_.list(&readError);
    if (!readError.empty()) {
        showStatus(fromUtf8(readError), true);
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Manage Ship Prefabs"));
    dialog.resize(680, 360);
    auto *layout = new QVBoxLayout(&dialog);
    auto *table = new QTableWidget(static_cast<int>(prefabs.size()), 3, &dialog);
    table->setHorizontalHeaderLabels({tr("Prefab name"), tr("Container slots"), tr("Average speed (100K km/s)")});
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table->verticalHeader()->setVisible(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    for (std::size_t row = 0; row < prefabs.size(); ++row) {
        const auto &prefab = prefabs[row];
        auto *name = new QTableWidgetItem(fromUtf8(prefab.name));
        name->setFlags(name->flags() & ~Qt::ItemIsEditable);
        name->setData(Qt::UserRole, fromUtf8(prefab.id));
        table->setItem(static_cast<int>(row), 0, name);
        auto *capacity = new QSpinBox(table);
        capacity->setRange(1, std::numeric_limits<int>::max());
        capacity->setValue(prefab.containerCapacity);
        table->setCellWidget(static_cast<int>(row), 1, capacity);
        auto *speed = new QDoubleSpinBox(table);
        speed->setRange(0.01, 10000.0);
        speed->setDecimals(2);
        speed->setSingleStep(0.01);
        speed->setValue(prefab.travelSpeed100kKmPerSec);
        table->setCellWidget(static_cast<int>(row), 2, speed);
    }
    layout->addWidget(table, 1);

    auto *buttons = new QHBoxLayout;
    auto *deleteButton = new QPushButton(tr("Delete Selected"), &dialog);
    auto *saveButton = new QPushButton(tr("Save Changes"), &dialog);
    auto *closeButton = new QPushButton(tr("Close"), &dialog);
    deleteButton->setEnabled(!prefabs.empty());
    saveButton->setEnabled(!prefabs.empty());
    buttons->addWidget(deleteButton);
    buttons->addStretch(1);
    buttons->addWidget(saveButton);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    connect(deleteButton, &QPushButton::clicked, &dialog, [this, table, deleteButton, saveButton, &dialog] {
        const int row = table->currentRow();
        if (row < 0) return;
        const auto *name = table->item(row, 0);
        if (!name) return;
        const QString prefabName = name->text();
        const auto answer = QMessageBox::question(&dialog, tr("Delete ship prefab"),
            tr("Delete the '%1' prefab? Ships already saved in fleets keep their current values.")
                .arg(prefabName), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
        if (answer != QMessageBox::Yes) return;
        std::string error;
        if (!prefabStore_.remove(toUtf8(name->data(Qt::UserRole).toString()), &error)) {
            QMessageBox::warning(&dialog, tr("Could not delete prefab"), fromUtf8(error));
            return;
        }
        table->removeRow(row);
        deleteButton->setEnabled(table->rowCount() > 0);
        saveButton->setEnabled(table->rowCount() > 0);
        showStatus(tr("Deleted ship prefab '%1'. Refresh Event Mode prefabs if it was selected there.")
            .arg(prefabName));
    });
    connect(saveButton, &QPushButton::clicked, &dialog, [this, table, &dialog, &prefabs] {
        QStringList names;
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto *name = table->item(row, 0);
            if (!name || name->text().trimmed().isEmpty()) {
                QMessageBox::warning(&dialog, tr("Invalid prefab"), tr("Every prefab needs a name."));
                return;
            }
            const QString normalized = name->text().trimmed().toCaseFolded();
            if (names.contains(normalized)) {
                QMessageBox::warning(&dialog, tr("Duplicate prefab name"),
                    tr("Each saved prefab needs a distinct name."));
                return;
            }
            names.push_back(normalized);
        }
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto *name = table->item(row, 0);
            const auto *capacity = qobject_cast<QSpinBox *>(table->cellWidget(row, 1));
            const auto *speed = qobject_cast<QDoubleSpinBox *>(table->cellWidget(row, 2));
            if (!name || !capacity || !speed) continue;
            const pyro::core::ShipPrefab prefab{
                toUtf8(name->data(Qt::UserRole).toString()), toUtf8(name->text().trimmed()),
                capacity->value(), speed->value(), prefabs[static_cast<std::size_t>(row)].sourceUuid,
                prefabs[static_cast<std::size_t>(row)].sourceClassName};
            std::string error;
            if (!prefabStore_.save(prefab, &error)) {
                QMessageBox::warning(&dialog, tr("Could not save prefabs"), fromUtf8(error));
                return;
            }
        }
        showStatus(tr("Saved ship prefab changes. Refresh Event Mode prefabs to update its selectors."));
        dialog.accept();
    });
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void FleetPanel::addShipFromPrefab()
{
    std::string error;
    const auto prefabs = prefabStore_.list(&error);
    if (!error.empty()) { showStatus(fromUtf8(error), true); return; }
    if (prefabs.empty()) {
        showStatus(tr("No saved ship prefabs yet. Save a selected ship as a prefab first."), true);
        return;
    }
    QStringList choices;
    for (const auto &prefab : prefabs) {
        choices.push_back(tr("%1 · %2 SCU · %3 × 100K km/s")
            .arg(fromUtf8(prefab.name)).arg(prefab.containerCapacity * 32)
            .arg(prefab.travelSpeed100kKmPerSec, 0, 'f', 2));
    }
    bool accepted = false;
    const QString choice = QInputDialog::getItem(this, tr("Add Ship Prefab"), tr("Ship prefab"),
        choices, 0, false, &accepted);
    if (!accepted) return;
    const auto index = choices.indexOf(choice);
    if (index < 0) return;
    const auto &prefab = prefabs[static_cast<std::size_t>(index)];
    readShipsFromTable();
    auto shipName = prefab.name;
    int count = 0;
    for (const auto &ship : activeFleet_.ships) if (ship.prefabId == prefab.id) ++count;
    if (count > 0) {
        if (count == 1) {
            for (auto &ship : activeFleet_.ships) {
                if (ship.prefabId == prefab.id && ship.name == prefab.name) ship.name = prefab.name + " 1";
            }
        }
        shipName += " " + std::to_string(count + 1);
    }
    activeFleet_.ships.push_back({newEntityId(), shipName, prefab.containerCapacity, prefab.id,
                                  prefab.travelSpeed100kKmPerSec});
    renderShips(static_cast<int>(activeFleet_.ships.size()) - 1);
    updateCapacitySummary();
    setDirty(true);
    showStatus(tr("Added %1 to the fleet.").arg(fromUtf8(shipName)));
}

void FleetPanel::saveSelectedShipAsQuickAdd()
{
    const int row = shipsTable_->currentRow();
    if (row < 0 || row >= static_cast<int>(activeFleet_.ships.size())) {
        showStatus(tr("Select a ship to save as a Quick Add preview."), true);
        return;
    }
    readShipsFromTable();
    activeFleet_.quickAddShipTemplate = activeFleet_.ships[static_cast<std::size_t>(row)];
    setDirty(true);
    updateShipPreview();
    showStatus(tr("Saved %1 as the Quick Add ship preview. Save the fleet profile to keep it.")
        .arg(fromUtf8(activeFleet_.quickAddShipTemplate->name.empty()
                          ? std::string{"Unnamed ship"} : activeFleet_.quickAddShipTemplate->name)));
}

void FleetPanel::showQuickAddDialog()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Ship Preview and Quick Add"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *preview = new QLabel(&dialog);
    preview->setWordWrap(true);
    if (activeFleet_.quickAddShipTemplate) {
        const auto &ship = *activeFleet_.quickAddShipTemplate;
        preview->setText(tr("Saved preview: %1 · %2 container slots · %3 SCU")
            .arg(fromUtf8(ship.name.empty() ? std::string{"Unnamed ship"} : ship.name))
            .arg(ship.containerCapacity).arg(ship.totalCapacityScu()));
    } else {
        preview->setText(tr("Select a ship in the fleet table, then save it as a Quick Add preview."));
    }
    layout->addWidget(preview);

    auto *actions = new QHBoxLayout;
    auto *savePreview = new QPushButton(tr("Save Selected Ship as Preview"), &dialog);
    auto *quickAdd = new QPushButton(tr("Add Preview to Fleet"), &dialog);
    quickAdd->setEnabled(activeFleet_.quickAddShipTemplate.has_value());
    actions->addWidget(savePreview);
    actions->addWidget(quickAdd);
    layout->addLayout(actions);

    auto *close = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    layout->addWidget(close);
    connect(savePreview, &QPushButton::clicked, &dialog, [this, preview, quickAdd] {
        saveSelectedShipAsQuickAdd();
        if (activeFleet_.quickAddShipTemplate) {
            const auto &ship = *activeFleet_.quickAddShipTemplate;
            preview->setText(tr("Saved preview: %1 · %2 container slots · %3 SCU")
                .arg(fromUtf8(ship.name.empty() ? std::string{"Unnamed ship"} : ship.name))
                .arg(ship.containerCapacity).arg(ship.totalCapacityScu()));
            quickAdd->setEnabled(true);
        }
    });
    connect(quickAdd, &QPushButton::clicked, &dialog, [this, &dialog] {
        quickAddSavedShip();
        dialog.accept();
    });
    connect(close, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    dialog.exec();
}

void FleetPanel::quickAddSavedShip()
{
    if (!activeFleet_.quickAddShipTemplate) {
        return;
    }
    readShipsFromTable();
    auto ship = *activeFleet_.quickAddShipTemplate;
    ship.id = newEntityId();
    activeFleet_.ships.push_back(std::move(ship));
    const int row = static_cast<int>(activeFleet_.ships.size()) - 1;
    renderShips(row);
    updateCapacitySummary();
    setDirty(true);
    updateShipPreview();
    showStatus(tr("Added the saved ship preview to this fleet. Save the fleet profile to keep it."));
}

void FleetPanel::updateShipPreview()
{
    if (activeFleet_.quickAddShipTemplate) {
        const auto &ship = *activeFleet_.quickAddShipTemplate;
    shipPreviewLabel_->setText(tr("Quick Add preview: %1 · %2 container slots · %3 SCU · %4 × 100K km/s")
            .arg(fromUtf8(ship.name.empty() ? std::string{"Unnamed ship"} : ship.name))
            .arg(ship.containerCapacity).arg(ship.totalCapacityScu()).arg(ship.travelSpeed100kKmPerSec, 0, 'f', 2));
        return;
    }
    const int row = shipsTable_->currentRow();
    if (row < 0 || row >= static_cast<int>(activeFleet_.ships.size())) {
        shipPreviewLabel_->setText(tr("Select a ship to preview its fleet entry."));
        return;
    }
    const auto &ship = activeFleet_.ships[static_cast<std::size_t>(row)];
    shipPreviewLabel_->setText(tr("Ship preview: %1 · %2 container slots · %3 SCU · %4 × 100K km/s")
        .arg(fromUtf8(ship.name.empty() ? std::string{"Unnamed ship"} : ship.name))
        .arg(ship.containerCapacity).arg(ship.totalCapacityScu()).arg(ship.travelSpeed100kKmPerSec, 0, 'f', 2));
}

void FleetPanel::removeSelectedShip()
{
    const int row = shipsTable_->currentRow();
    if (row < 0 || row >= static_cast<int>(activeFleet_.ships.size())) {
        return;
    }
    activeFleet_.ships.erase(activeFleet_.ships.begin() + row);
    renderShips(std::min(row, static_cast<int>(activeFleet_.ships.size()) - 1));
    updateCapacitySummary();
    setDirty(true);
}

void FleetPanel::moveSelectedShip(int offset)
{
    const int row = shipsTable_->currentRow();
    const int destination = row + offset;
    if (row < 0 || destination < 0 || destination >= static_cast<int>(activeFleet_.ships.size())) {
        return;
    }
    readShipsFromTable();
    std::swap(activeFleet_.ships[static_cast<std::size_t>(row)],
              activeFleet_.ships[static_cast<std::size_t>(destination)]);
    renderShips(destination);
    updateCapacitySummary();
    setDirty(true);
}

void FleetPanel::updateShipCapacity(int row, int capacity)
{
    if (row < 0 || row >= static_cast<int>(activeFleet_.ships.size())) {
        return;
    }
    auto &ship = activeFleet_.ships[static_cast<std::size_t>(row)];
    ship.containerCapacity = capacity;
    if (auto *total = shipsTable_->item(row, 2)) {
        total->setText(QString::number(ship.totalCapacityScu()));
    }
    updateCapacitySummary();
    setDirty(true);
    updateShipPreview();
}

void FleetPanel::updateShipTravelSpeed(int row, double speed)
{
    if (row < 0 || row >= static_cast<int>(activeFleet_.ships.size())) return;
    activeFleet_.ships[static_cast<std::size_t>(row)].travelSpeed100kKmPerSec = speed;
    setDirty(true);
    updateShipPreview();
}

void FleetPanel::updateShipName(int row, const QString &name)
{
    if (row < 0 || row >= static_cast<int>(activeFleet_.ships.size())) {
        return;
    }
    activeFleet_.ships[static_cast<std::size_t>(row)].name = toUtf8(name);
    std::vector<int> duplicates;
    for (int index = 0; index < static_cast<int>(activeFleet_.ships.size()); ++index) {
        const QString candidate = fromUtf8(activeFleet_.ships[static_cast<std::size_t>(index)].name);
        bool sameFamily = candidate == name;
        const QString prefix = name + QLatin1Char(' ');
        if (!sameFamily && candidate.startsWith(prefix)) {
            bool suffixIsNumber = false;
            candidate.mid(prefix.size()).toInt(&suffixIsNumber);
            sameFamily = suffixIsNumber;
        }
        if (sameFamily) duplicates.push_back(index);
    }
    if (duplicates.size() > 1) {
        const QSignalBlocker blocker(shipsTable_);
        for (std::size_t index = 0; index < duplicates.size(); ++index) {
            const int duplicateRow = duplicates[index];
            const QString numbered = QStringLiteral("%1 %2").arg(name).arg(index + 1);
            activeFleet_.ships[static_cast<std::size_t>(duplicateRow)].name = toUtf8(numbered);
            if (auto *item = shipsTable_->item(duplicateRow, 0)) item->setText(numbered);
        }
    }
    setDirty(true);
    updateShipPreview();
}

void FleetPanel::showStatus(const QString &message, bool isError)
{
    statusLabel_->setText(message);
    statusLabel_->setStyleSheet(isError ? QStringLiteral("color: #c0392b;") : QString{});
}
