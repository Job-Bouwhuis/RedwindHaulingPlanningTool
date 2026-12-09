#include "UI/Panels/ContractPanel.h"

#include "Core/World/PyroWorld.h"

#include <QAbstractSpinBox>
#include <QComboBox>
#include <QColor>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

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

    sourceContractReviewList_ = new QListWidget(this);
    sourceContractReviewList_->setAccessibleName(tr("Source hauling contract screening"));
    sourceContractReviewList_->setMaximumHeight(120);
    sourceContractReviewList_->setToolTip(tr(
        "Possible combat or uncertain contracts are called out here instead of being silently treated as cargo-only."));
    sourceContractReviewList_->addItem(tr("GitHub contract screening will appear here after source data is loaded."));
    layout->addWidget(sourceContractReviewList_);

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

    const auto &stations = pyro::core::pyroStations();
    stationsTable_->setRowCount(static_cast<int>(stations.size()));
    for (std::size_t row = 0; row < stations.size(); ++row) {
        const auto &station = stations[row];
        contracts_.countsByStation.emplace(station.id, 0);
        dropoffs_.countsByStation.emplace(station.id, 0);

        auto *name = new QTableWidgetItem(fromUtf8(station.name));
        name->setData(Qt::UserRole, fromUtf8(station.id));
        stationsTable_->setItem(static_cast<int>(row), 0, name);

        auto makeCount = [this, row](int column) {
            auto *count = new QSpinBox(stationsTable_);
            count->setRange(0, std::numeric_limits<int>::max());
            count->setButtonSymbols(QAbstractSpinBox::UpDownArrows);
            stationsTable_->setCellWidget(static_cast<int>(row), column, count);
            return count;
        };
        auto *pickupCount = makeCount(1);
        auto *dropoffCount = makeCount(2);
        connect(pickupCount, &QSpinBox::valueChanged, this, [this, stationId = station.id](int value) {
            contracts_.countsByStation[stationId] = value;
            updateTotal();
            emit contractCountsChanged();
        });
        connect(dropoffCount, &QSpinBox::valueChanged, this,
                [this, stationId = station.id](int value) {
            dropoffs_.countsByStation[stationId] = value;
            updateTotal();
            emit contractCountsChanged();
        });
    }
    layout->addWidget(stationsTable_, 1);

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
    sourceContractReviewList_->clear();
    int likelyCargoOnly = 0;
    int visibleReviews = 0;
    for (const auto &review : reviews) {
        using pyro::core::HaulingContractDisposition;
        if (review.disposition == HaulingContractDisposition::NotHauling) {
            continue;
        }
        if (review.disposition == HaulingContractDisposition::LikelyCargoOnly) {
            ++likelyCargoOnly;
            const QString name = fromUtf8(review.displayName.empty()
                ? review.sourceUuid : review.displayName);
            auto *item = new QListWidgetItem(
                tr("LIKELY CARGO-ONLY — VERIFY: %1").arg(name), sourceContractReviewList_);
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
        const bool uncertain = review.disposition == HaulingContractDisposition::NeedsReview;
        const QString category = uncertain ? tr("REVIEW") : tr("POSSIBLE COMBAT — EXCLUDED");
        QString reason;
        if (!review.reasons.empty()) {
            reason = fromUtf8(review.reasons.front());
            if (review.reasons.size() > 1) {
                reason += tr(" (+%1 more reasons)")
                    .arg(static_cast<qulonglong>(review.reasons.size() - 1));
            }
        }
        auto *item = new QListWidgetItem(tr("%1: %2 — %3").arg(category, name, reason),
                                         sourceContractReviewList_);
        item->setToolTip(tr("Source ID: %1\n%2")
            .arg(fromUtf8(review.sourceUuid), reason));
        item->setForeground(uncertain ? QColor(255, 195, 72) : QColor(255, 112, 112));
        ++visibleReviews;
    }

    if (visibleReviews == 0) {
        sourceContractReviewList_->addItem(
            tr("No cargo-hauling candidates found in the loaded source data."));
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
