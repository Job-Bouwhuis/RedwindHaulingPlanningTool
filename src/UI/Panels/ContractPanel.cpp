#include "UI/Panels/ContractPanel.h"

#include "Core/World/PyroWorld.h"

#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QColor>
#include <QCompleter>
#include <QFormLayout>
#include <QHeaderView>
#include <QGroupBox>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace {

std::string toUtf8(const QString &value)
{
    return value.toUtf8().toStdString();
}

QString fromUtf8(const std::string &value)
{
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

} // namespace

ContractPanel::ContractPanel(QWidget *parent)
    : QWidget(parent)
{
    setMinimumWidth(330);
    setMaximumWidth(410);

    auto *layout = new QVBoxLayout(this);
    auto *heading = new QLabel(tr("Pickup and dropoff contracts"), this);
    QFont headingFont = heading->font();
    headingFont.setBold(true);
    heading->setFont(headingFont);
    layout->addWidget(heading);

    haulingMissionTypeFilter_ = new QCheckBox(
        tr("Filter to Hauling mission types"), this);
    haulingMissionTypeFilter_->setChecked(true);
    haulingMissionTypeFilter_->setToolTip(tr(
        "When enabled, the viewer hides records whose MissionType.Name is not Hauling, Hauling - Stellar, or Hauling - Interstellar. This only filters the viewer; it does not change planning data."));
    layout->addWidget(haulingMissionTypeFilter_);
    sourceContractReviewList_ = new QListWidget(this);
    sourceContractReviewList_->setAccessibleName(tr("Source hauling contract screening"));
    sourceContractReviewList_->setMaximumHeight(120);
    sourceContractReviewList_->setToolTip(tr(
        "Possible combat or uncertain contracts are called out here instead of being silently treated as cargo-only."));
    sourceContractReviewList_->addItem(tr("GitHub contract screening will appear here after source data is loaded."));
    layout->addWidget(sourceContractReviewList_);
    connect(haulingMissionTypeFilter_, &QCheckBox::toggled, this, [this] {
        renderSourceContractReviews();
    });

    auto *loadSettings = new QFormLayout;
    maxBoxSizeSelector_ = new QComboBox(this);
    for (const int size : {1, 2, 4, 8, 16, 24, 32}) {
        maxBoxSizeSelector_->addItem(tr("%1 SCU").arg(size), size);
    }
    maxBoxSizeSelector_->setCurrentIndex(maxBoxSizeSelector_->findData(32));
    estimatedBoxesSelector_ = new QSpinBox(this);
    estimatedBoxesSelector_->setRange(1, 1000);
    estimatedBoxesSelector_->setValue(3);
    loadSettings->addRow(tr("Max box size"), maxBoxSizeSelector_);
    loadSettings->addRow(tr("Estimated boxes per pickup"), estimatedBoxesSelector_);
    layout->addLayout(loadSettings);

    stationsTable_ = new QTableWidget(this);
    stationsTable_->setColumnCount(3);
    stationsTable_->setHorizontalHeaderLabels({tr("Station"), tr("Pickups"), tr("Dropoffs")});
    stationsTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    stationsTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    stationsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    stationsTable_->verticalHeader()->setVisible(false);
    stationsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    stationsTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    stationsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);

    stations_ = pyro::core::pyroStations();
    contractLocations_ = stations_;
    rebuildStationRows();
    layout->addWidget(stationsTable_, 1);

    auto *helper = new QGroupBox(tr("Contract helper (optional)"), this);
    auto *helperLayout = new QVBoxLayout(helper);
    contractsTable_ = new QTableWidget(helper);
    contractsTable_->setColumnCount(4);
    contractsTable_->setHorizontalHeaderLabels({tr("Contract"), tr("Pickup"), tr("Dropoff"), QString{}});
    contractsTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    contractsTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    contractsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    contractsTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    contractsTable_->verticalHeader()->setVisible(false);
    contractsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    contractsTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    contractsTable_->setMaximumHeight(155);
    helperLayout->addWidget(contractsTable_);
    addContractButton_ = new QPushButton(tr("Add Contract"), helper);
    helperLayout->addWidget(addContractButton_);
    layout->addWidget(helper);
    connect(addContractButton_, &QPushButton::clicked, this, [this] {
        if (stations_.empty()) return;
        const int row = contractsTable_->rowCount();
        updatingContracts_ = true;
        contractsTable_->insertRow(row);
        contractsTable_->selectRow(row);
        auto *identity = new QTableWidgetItem(tr("Contract %1").arg(row + 1));
        contractsTable_->setItem(row, 0, identity);
        auto makeLocation = [this, row](int column) {
            auto *selector = new QComboBox(contractsTable_);
            selector->setEditable(true);
            selector->setInsertPolicy(QComboBox::NoInsert);
            selector->completer()->setCaseSensitivity(Qt::CaseInsensitive);
            selector->completer()->setFilterMode(Qt::MatchContains);
            for (const auto &station : contractLocations_)
                selector->addItem(fromUtf8(station.name), fromUtf8(station.id));
            contractsTable_->setCellWidget(row, column, selector);
            connect(selector, &QComboBox::currentIndexChanged,
                    this, [this](int index) {
                if (index >= 0) updateIdentifiedContracts();
            });
        };
        makeLocation(1);
        makeLocation(2);
        auto *remove = new QPushButton(tr("Remove"), contractsTable_);
        contractsTable_->setCellWidget(row, 3, remove);
        connect(remove, &QPushButton::clicked, this, [this, remove] {
            for (int row = 0; row < contractsTable_->rowCount(); ++row) {
                if (contractsTable_->cellWidget(row, 3) == remove) {
                    contractsTable_->removeRow(row);
                    updateIdentifiedContracts();
                    return;
                }
            }
        });
        updatingContracts_ = false;
        updateIdentifiedContracts();
    });
    connect(contractsTable_, &QTableWidget::itemChanged, this,
            [this](QTableWidgetItem *) { updateIdentifiedContracts(); });

    auto *resetButton = new QPushButton(tr("Reset All"), this);
    layout->addWidget(resetButton);
    totalLabel_ = new QLabel(this);
    layout->addWidget(totalLabel_);

    connect(resetButton, &QPushButton::clicked, this, [this] { resetAll(); });
    connect(maxBoxSizeSelector_, &QComboBox::currentIndexChanged,
            this, [this](int) { emit contractCountsChanged(); });
    connect(estimatedBoxesSelector_, &QSpinBox::valueChanged,
            this, [this](int) { emit contractCountsChanged(); });
    connect(stationsTable_, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (auto *name = stationsTable_->item(row, 0)) {
            emit stationSelectionRequested(name->data(Qt::UserRole).toString());
        }
    });
    updateTotal();
}

void ContractPanel::rebuildStationRows()
{
    for (const auto &station : stations_) {
        if (contracts_.countsByStation.contains(station.id)) continue;
        const int row = stationsTable_->rowCount();
        stationsTable_->insertRow(row);
        contracts_.countsByStation.emplace(station.id, 0);
        dropoffs_.countsByStation.emplace(station.id, 0);

        auto *name = new QTableWidgetItem(fromUtf8(station.name));
        name->setData(Qt::UserRole, fromUtf8(station.id));
        stationsTable_->setItem(row, 0, name);

        auto makeCount = [this, row](int column) {
            auto *count = new QSpinBox(stationsTable_);
            count->setRange(0, std::numeric_limits<int>::max());
            count->setButtonSymbols(QAbstractSpinBox::UpDownArrows);
            stationsTable_->setCellWidget(row, column, count);
            return count;
        };
        auto *pickupCount = makeCount(1);
        auto *dropoffCount = makeCount(2);
        connect(pickupCount, &QSpinBox::valueChanged, this, [this, pickupCount, stationId = station.id](int value) {
            value = std::max(value, helperPickupCounts_[stationId]);
            if (pickupCount->value() != value) { const QSignalBlocker blocker(pickupCount); pickupCount->setValue(value); }
            contracts_.countsByStation[stationId] = value;
            updateTotal();
            emit contractCountsChanged();
        });
        connect(dropoffCount, &QSpinBox::valueChanged, this,
                [this, dropoffCount, stationId = station.id](int value) {
            value = std::max(value, helperDropoffCounts_[stationId]);
            if (dropoffCount->value() != value) { const QSignalBlocker blocker(dropoffCount); dropoffCount->setValue(value); }
            dropoffs_.countsByStation[stationId] = value;
            updateTotal();
            emit contractCountsChanged();
        });
    }
}

const std::vector<pyro::core::Station> &ContractPanel::stations() const noexcept
{
    return stations_;
}

void ContractPanel::setWorldMapData(const pyro::core::WorldMapData &world)
{
    stations_ = pyro::core::pyroStations();
    contractLocations_ = stations_;
    std::map<pyro::core::EntityId, std::string> systemNames;
    std::map<pyro::core::EntityId, std::string> locationNames;
    for (const auto &system : world.systems) systemNames[system.id] = system.name;
    for (const auto &location : world.locations) locationNames[location.id] = location.name;
    for (const auto &location : world.locations) {
        const bool station = location.kind == pyro::core::WorldLocationKind::SpaceStation
            || location.kind == pyro::core::WorldLocationKind::OrbitalStation;
        const bool planetary = location.kind == pyro::core::WorldLocationKind::LandingZone
            || location.kind == pyro::core::WorldLocationKind::SurfaceLocation;
        if (!station && !planetary) continue;
        std::string label = location.name;
        if (location.parentLocationId) {
            const auto parent = locationNames.find(*location.parentLocationId);
            if (parent != locationNames.end() && planetary) label += " · " + parent->second;
        }
        const auto system = systemNames.find(location.systemId);
        if (system != systemNames.end()) label += " — " + system->second;
        contractLocations_.push_back({location.id, label,
            location.mapX.value_or(0.5), location.mapY.value_or(0.5)});
        if (station && std::none_of(stations_.begin(), stations_.end(), [&](const auto &known) {
                return known.id == location.id;
            })) {
            stations_.push_back({location.id, location.name,
                location.mapX.value_or(0.5), location.mapY.value_or(0.5)});
        }
    }
    for (int row = 0; row < contractsTable_->rowCount(); ++row) {
        for (int column : {1, 2}) {
            auto *selector = qobject_cast<QComboBox *>(contractsTable_->cellWidget(row, column));
            if (selector == nullptr) continue;
            const auto selected = selector->currentData().toString();
            const QSignalBlocker blocker(selector);
            selector->clear();
            for (const auto &station : contractLocations_)
                selector->addItem(fromUtf8(station.name), fromUtf8(station.id));
            const int index = selector->findData(selected);
            selector->setCurrentIndex(index >= 0 ? index : 0);
        }
    }
    rebuildStationRows();
    updateIdentifiedContracts();
    updateTotal();
    emit contractCountsChanged();
}

void ContractPanel::assignSelectedContractEndpoint(const QString &locationId, bool dropoff)
{
    if (contractsTable_->rowCount() == 0) return;
    int row = contractsTable_->currentRow();
    if (row < 0) row = 0;
    contractsTable_->selectRow(row);
    auto *selector = qobject_cast<QComboBox *>(contractsTable_->cellWidget(row, dropoff ? 2 : 1));
    if (selector == nullptr) return;
    const int index = selector->findData(locationId);
    if (index >= 0) selector->setCurrentIndex(index);
}

void ContractPanel::updateIdentifiedContracts()
{
    if (updatingContracts_) return;
    std::vector<pyro::core::Contract> identified;
    std::map<pyro::core::EntityId, int> pickupCounts;
    std::map<pyro::core::EntityId, int> dropoffCounts;
    for (int row = 0; row < contractsTable_->rowCount(); ++row) {
        const auto *identity = contractsTable_->item(row, 0);
        const auto *pickup = qobject_cast<QComboBox *>(contractsTable_->cellWidget(row, 1));
        const auto *dropoff = qobject_cast<QComboBox *>(contractsTable_->cellWidget(row, 2));
        if (identity == nullptr || pickup == nullptr || dropoff == nullptr
            || identity->text().trimmed().isEmpty()) continue;
        const auto pickupId = toUtf8(pickup->currentData().toString());
        const auto dropoffId = toUtf8(dropoff->currentData().toString());
        identified.push_back({toUtf8(identity->text().trimmed()), pickupId, dropoffId});
        ++pickupCounts[pickupId];
        ++dropoffCounts[dropoffId];
    }
    for (const auto &[stationId, count] : helperPickupCounts_)
        contracts_.countsByStation[stationId] = std::max(0, contracts_.countsByStation[stationId] - count);
    for (const auto &[stationId, count] : helperDropoffCounts_)
        dropoffs_.countsByStation[stationId] = std::max(0, dropoffs_.countsByStation[stationId] - count);
    for (const auto &[stationId, count] : pickupCounts) contracts_.countsByStation[stationId] += count;
    for (const auto &[stationId, count] : dropoffCounts) dropoffs_.countsByStation[stationId] += count;
    helperPickupCounts_ = std::move(pickupCounts);
    helperDropoffCounts_ = std::move(dropoffCounts);
    contracts_.identifiedContracts = std::move(identified);
    for (int row = 0; row < stationsTable_->rowCount(); ++row) {
        const auto *name = stationsTable_->item(row, 0);
        if (name == nullptr) continue;
        const auto stationId = toUtf8(name->data(Qt::UserRole).toString());
        auto *pickup = qobject_cast<QSpinBox *>(stationsTable_->cellWidget(row, 1));
        auto *dropoff = qobject_cast<QSpinBox *>(stationsTable_->cellWidget(row, 2));
        if (pickup != nullptr) { const QSignalBlocker blocker(pickup); pickup->setValue(contracts_.countsByStation[stationId]); }
        if (dropoff != nullptr) { const QSignalBlocker blocker(dropoff); dropoff->setValue(dropoffs_.countsByStation[stationId]); }
    }
    updateTotal();
    emit contractCountsChanged();
}

const pyro::core::ContractSet &ContractPanel::contractSet() const noexcept
{
    return contracts_;
}

const pyro::core::ContractSet &ContractPanel::dropoffSet() const noexcept
{
    return dropoffs_;
}

int ContractPanel::maxBoxSizeScu() const noexcept
{
    return maxBoxSizeSelector_->currentData().toInt();
}

int ContractPanel::estimatedBoxesPerContract() const noexcept
{
    return estimatedBoxesSelector_->value();
}

void ContractPanel::selectStation(const QString &stationId)
{
    for (int row = 0; row < stationsTable_->rowCount(); ++row) {
        const auto *name = stationsTable_->item(row, 0);
        if (name != nullptr && name->data(Qt::UserRole).toString() == stationId) {
            stationsTable_->selectRow(row);
            stationsTable_->scrollToItem(name);
            return;
        }
    }
}

void ContractPanel::setStationCounts(const QString &stationId, int pickupCount, int dropoffCount)
{
    for (int row = 0; row < stationsTable_->rowCount(); ++row) {
        const auto *name = stationsTable_->item(row, 0);
        if (name == nullptr || name->data(Qt::UserRole).toString() != stationId) {
            continue;
        }
        stationsTable_->selectRow(row);
        auto *pickup = qobject_cast<QSpinBox *>(stationsTable_->cellWidget(row, 1));
        auto *dropoff = qobject_cast<QSpinBox *>(stationsTable_->cellWidget(row, 2));
        if (pickup != nullptr && dropoff != nullptr) {
            pickup->setValue(pickupCount);
            dropoff->setValue(dropoffCount);
        }
        return;
    }
}

void ContractPanel::setSourceContractReviews(
    const std::vector<pyro::core::HaulingContractReview> &reviews)
{
    sourceContractReviews_ = reviews;
    renderSourceContractReviews();
}

void ContractPanel::renderSourceContractReviews()
{
    const auto &reviews = sourceContractReviews_;
    sourceContractReviewList_->clear();
    int likelyCargoOnly = 0;
    int excludedMixed = 0;
    int needsReview = 0;
    int notHauling = 0;
    int visibleReviews = 0;
    for (const auto &review : reviews) {
        using pyro::core::HaulingContractDisposition;
        if (review.disposition == HaulingContractDisposition::LikelyCargoOnly) ++likelyCargoOnly;
        else if (review.disposition == HaulingContractDisposition::ExcludedMixedOrCombat) ++excludedMixed;
        else if (review.disposition == HaulingContractDisposition::NeedsReview) ++needsReview;
        else ++notHauling;
    }
    sourceContractReviewList_->addItem(
        tr("Catalog: %1 records · %2 likely cargo-only (verify) · %3 mixed/combat · %4 need review · %5 not hauling")
            .arg(static_cast<qulonglong>(reviews.size())).arg(likelyCargoOnly).arg(excludedMixed)
            .arg(needsReview).arg(notHauling));
    likelyCargoOnly = 0;
    for (const auto &review : reviews) {
        using pyro::core::HaulingContractDisposition;
        if (review.disposition == HaulingContractDisposition::NotHauling
            && haulingMissionTypeFilter_->isChecked()) {
            continue;
        }
        if (review.disposition == HaulingContractDisposition::LikelyCargoOnly) {
            ++likelyCargoOnly;
            const QString name = fromUtf8(review.displayName.empty()
                ? review.sourceUuid : review.displayName);
            auto *item = new QListWidgetItem(
                tr("LIKELY CARGO-ONLY — VERIFY: %1 [%2]").arg(name,
                    fromUtf8(review.missionTypeName)), sourceContractReviewList_);
            item->setToolTip(tr("Source ID: %1\n%2")
                .arg(fromUtf8(review.sourceUuid), review.reasons.empty()
                    ? tr("Heuristic classification; cargo-only status is not guaranteed.")
                    : fromUtf8(review.reasons.front())));
            item->setForeground(QColor(255, 195, 72));
            ++visibleReviews;
            continue;
        }

        const QString name = fromUtf8(review.displayName.empty()
            ? review.sourceUuid : review.displayName);
        const QString missionType = fromUtf8(review.missionTypeName);
        const bool uncertain = review.disposition == HaulingContractDisposition::NeedsReview;
        const QString category = uncertain ? tr("REVIEW")
            : review.disposition == HaulingContractDisposition::NotHauling
                ? tr("NOT HAULING") : tr("POSSIBLE COMBAT — EXCLUDED");
        QString reason;
        if (!review.reasons.empty()) {
            reason = fromUtf8(review.reasons.front());
            if (review.reasons.size() > 1) {
                reason += tr(" (+%1 more reasons)")
                    .arg(static_cast<qulonglong>(review.reasons.size() - 1));
            }
        }
        auto *item = new QListWidgetItem(tr("%1: %2 [%3] — %4").arg(category, name,
                                         missionType.isEmpty() ? tr("unknown mission type") : missionType,
                                         reason),
                                         sourceContractReviewList_);
        item->setToolTip(tr("Source ID: %1\n%2")
            .arg(fromUtf8(review.sourceUuid), reason));
        item->setForeground(review.disposition == HaulingContractDisposition::NotHauling
            ? QColor(170, 185, 198)
            : uncertain ? QColor(255, 195, 72) : QColor(255, 112, 112));
        ++visibleReviews;
    }

    if (visibleReviews == 0) {
        sourceContractReviewList_->addItem(
            haulingMissionTypeFilter_->isChecked()
                ? tr("No hauling-family candidates found in the loaded source data.")
                : tr("No source mission records found in the loaded catalog."));
    } else if (likelyCargoOnly > 0) {
        sourceContractReviewList_->insertItem(0,
            tr("%1 likely cargo-only candidate(s) are marked VERIFY; screening is heuristic.")
                .arg(likelyCargoOnly));
    }
}

void ContractPanel::updateTotal()
{
    totalLabel_->setText(tr("Pickups: %1   Dropoffs: %2")
        .arg(contracts_.totalCount()).arg(dropoffs_.totalCount()));
}

void ContractPanel::resetAll()
{
    updatingContracts_ = true;
    contractsTable_->setRowCount(0);
    updatingContracts_ = false;
    helperPickupCounts_.clear();
    helperDropoffCounts_.clear();
    contracts_.identifiedContracts.clear();
    for (int row = 0; row < stationsTable_->rowCount(); ++row) {
        auto *name = stationsTable_->item(row, 0);
        auto *count = qobject_cast<QSpinBox *>(stationsTable_->cellWidget(row, 1));
        if (name == nullptr || count == nullptr) {
            continue;
        }
        contracts_.countsByStation[toUtf8(name->data(Qt::UserRole).toString())] = 0;
        dropoffs_.countsByStation[toUtf8(name->data(Qt::UserRole).toString())] = 0;
        const QSignalBlocker blocker(count);
        count->setValue(0);
        auto *dropoffCount = qobject_cast<QSpinBox *>(stationsTable_->cellWidget(row, 2));
        if (dropoffCount != nullptr) {
            const QSignalBlocker dropoffBlocker(dropoffCount);
            dropoffCount->setValue(0);
        }
    }
    updateTotal();
    emit contractCountsChanged();
}

void ContractPanel::resetCounts()
{
    resetAll();
}
