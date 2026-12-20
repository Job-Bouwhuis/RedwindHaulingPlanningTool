#include "UI/Panels/CasualModePanel.h"

#include "Core/World/PyroWorld.h"
#include "UI/Export/CasualMapRenderer.h"
#include "UI/Map/PyroMapWidget.h"
#include "UI/Panels/ContractPanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>
#include <QApplication>
#include <QClipboard>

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

QString stationName(const pyro::core::EntityId &stationId, const ContractPanel *contracts)
{
    for (const auto &station : contracts->stations()) {
        if (station.id == stationId) {
            return fromUtf8(station.name);
        }
    }
    return fromUtf8(stationId);
}

} // namespace

CasualModePanel::CasualModePanel(ContractPanel *contractPanel,
                                 PyroMapWidget *mapWidget,
                                 QWidget *parent)
    : QWidget(parent), contractPanel_(contractPanel), mapWidget_(mapWidget)
{
    auto *layout = new QVBoxLayout(this);

    auto *profileRow = new QHBoxLayout;
    profileSelector_ = new QComboBox(this);
    auto *refreshButton = new QPushButton(tr("Refresh"), this);
    profileRow->addWidget(new QLabel(tr("Fleet"), this));
    profileRow->addWidget(profileSelector_, 1);
    profileRow->addWidget(refreshButton);
    layout->addLayout(profileRow);

    automaticStarts_ = new QCheckBox(tr("Choose starting stations automatically"), this);
    automaticStarts_->setChecked(true);
    layout->addWidget(automaticStarts_);

    manualStartsTable_ = new QTableWidget(this);
    manualStartsTable_->setColumnCount(2);
    manualStartsTable_->setHorizontalHeaderLabels({tr("Ship"), tr("Starting station")});
    manualStartsTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    manualStartsTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    manualStartsTable_->verticalHeader()->setVisible(false);
    manualStartsTable_->setMaximumHeight(150);
    manualStartsTable_->setEnabled(false);
    layout->addWidget(manualStartsTable_);

    optimizeButton_ = new QPushButton(tr("Optimize Routes"), this);
    optimizeButton_->setDefault(true);
    layout->addWidget(optimizeButton_);
    exportButton_ = new QPushButton(tr("Preview / Export PNG…"), this);
    exportButton_->setEnabled(false);
    layout->addWidget(exportButton_);

    statisticsLabel_ = new QLabel(tr("Fleet statistics will appear here."), this);
    statisticsLabel_->setWordWrap(true);
    layout->addWidget(statisticsLabel_);

    routesList_ = new QListWidget(this);
    layout->addWidget(routesList_, 1);

    routeDetails_ = new QPlainTextEdit(this);
    routeDetails_->setReadOnly(true);
    routeDetails_->setMaximumHeight(180);
    layout->addWidget(routeDetails_);

    unassignedLabel_ = new QLabel(this);
    unassignedLabel_->setWordWrap(true);
    layout->addWidget(unassignedLabel_);
    statusLabel_ = new QLabel(this);
    statusLabel_->setWordWrap(true);
    layout->addWidget(statusLabel_);

    optimizationTimer_ = new QTimer(this);
    optimizationTimer_->setSingleShot(true);
    optimizationTimer_->setInterval(160);
    connect(optimizationTimer_, &QTimer::timeout, this, [this] {
        if (active_ && selectedFleet_ && contractPanel_->contractSet().totalCount() > 0) {
            optimizeRoutes();
        }
    });

    connect(refreshButton, &QPushButton::clicked, this, [this] { refreshProfiles(); });
    connect(profileSelector_, &QComboBox::currentIndexChanged,
            this, [this](int) { loadSelectedFleet(); });
    connect(automaticStarts_, &QCheckBox::toggled, this, [this](bool automatic) {
        manualStartsTable_->setEnabled(!automatic);
        invalidatePlan();
    });
    connect(optimizeButton_, &QPushButton::clicked, this, [this] { optimizeRoutes(); });
    connect(exportButton_, &QPushButton::clicked, this, [this] { previewExport(); });
    connect(routesList_, &QListWidget::currentRowChanged,
            this, [this](int row) { showRouteDetails(row); });
    connect(manualStartsTable_, &QTableWidget::cellChanged,
            this, [this](int, int) { invalidatePlan(); });

    refreshProfiles();
}

void CasualModePanel::setDistanceMatrix(std::shared_ptr<const pyro::core::DistanceMatrix> distances)
{
    distances_ = std::move(distances);
    scheduleOptimization();
}

void CasualModePanel::refreshWorldLocations()
{
    renderManualStarts();
}

void CasualModePanel::refreshProfiles()
{
    const auto previousId = profileSelector_->currentData().toString();
    const QSignalBlocker blocker(profileSelector_);
    profileSelector_->clear();
    profileSelector_->addItem(tr("Select a saved fleet"), QString{});

    std::vector<std::string> warnings;
    const auto profiles = profileStore_.list(&warnings);
    int selectedIndex = 0;
    for (const auto &profile : profiles) {
        const QString label = tr("%1 (%2)").arg(
            profile.name.empty() ? tr("Unnamed fleet") : fromUtf8(profile.name),
            fromUtf8(profile.id.substr(0, std::min<std::size_t>(8, profile.id.size()))));
        profileSelector_->addItem(label, fromUtf8(profile.id));
        if (profileSelector_->itemData(profileSelector_->count() - 1).toString() == previousId) {
            selectedIndex = profileSelector_->count() - 1;
        }
    }
    profileSelector_->setCurrentIndex(selectedIndex);
    loadSelectedFleet();
    if (!warnings.empty()) {
        showStatus(tr("Some saved profiles could not be loaded: %1").arg(fromUtf8(warnings.front())), true);
    }
}

void CasualModePanel::loadSelectedFleet()
{
    const auto profileId = toUtf8(profileSelector_->currentData().toString());
    if (profileId.empty()) {
        selectedFleet_.reset();
        renderManualStarts();
        optimizeButton_->setEnabled(false);
        invalidatePlan();
        showStatus(tr("Save a fleet profile in the Fleet tab before optimizing."));
        return;
    }

    std::string error;
    selectedFleet_ = profileStore_.load(profileId, &error);
    if (!selectedFleet_) {
        renderManualStarts();
        optimizeButton_->setEnabled(false);
        invalidatePlan();
        showStatus(fromUtf8(error), true);
        return;
    }
    optimizeButton_->setEnabled(true);
    renderManualStarts();
    invalidatePlan();
    showStatus(tr("Loaded %1 ships.").arg(selectedFleet_->ships.size()));
}

void CasualModePanel::renderManualStarts()
{
    const QSignalBlocker blocker(manualStartsTable_);
    manualStartsTable_->clearContents();
    const std::size_t shipCount = selectedFleet_ ? selectedFleet_->ships.size() : 0;
    manualStartsTable_->setRowCount(static_cast<int>(shipCount));
    const auto &stations = contractPanel_->stations();

    for (std::size_t index = 0; index < shipCount; ++index) {
        const auto &ship = selectedFleet_->ships[index];
        manualStartsTable_->setItem(static_cast<int>(index), 0,
                                    new QTableWidgetItem(fromUtf8(ship.name.empty()
                                        ? ship.id : ship.name)));
        auto *start = new QComboBox(manualStartsTable_);
        for (const auto &station : stations) {
            start->addItem(fromUtf8(station.name), fromUtf8(station.id));
        }
        manualStartsTable_->setCellWidget(static_cast<int>(index), 1, start);
        connect(start, &QComboBox::currentIndexChanged,
                this, [this](int) { invalidatePlan(); });
    }
}

void CasualModePanel::optimizeRoutes()
{
    if (!selectedFleet_) {
        showStatus(tr("Select a saved fleet first."), true);
        return;
    }

    std::map<pyro::core::EntityId, pyro::core::EntityId> manualStarts;
    if (!automaticStarts_->isChecked()) {
        for (int row = 0; row < manualStartsTable_->rowCount(); ++row) {
            const auto &ship = selectedFleet_->ships[static_cast<std::size_t>(row)];
            const auto *start = qobject_cast<QComboBox *>(manualStartsTable_->cellWidget(row, 1));
            if (start != nullptr) {
                manualStarts[ship.id] = toUtf8(start->currentData().toString());
            }
        }
    }

    pyro::core::CasualRoutingRequest request{
        *selectedFleet_, contractPanel_->contractSet(), automaticStarts_->isChecked(),
        std::move(manualStarts), contractPanel_->dropoffSet(), true,
        contractPanel_->maxBoxSizeScu(), contractPanel_->estimatedBoxesPerContract(),
    };
    const pyro::core::CasualFleetOptimizer optimizer;
    result_ = optimizer.optimize(request, distances_ ? *distances_ : pyro::core::pyroDistanceMatrix());
    mapWidget_->setRoutePlan(result_->routePlan);
    renderPlan();
    showStatus(result_->isComplete()
        ? tr("Route plan generated.")
        : tr("Plan is incomplete. Check unassigned work and distance warnings."),
        !result_->isComplete());
}

void CasualModePanel::scheduleOptimization()
{
    if (active_ && selectedFleet_ && contractPanel_->contractSet().totalCount() > 0) {
        optimizationTimer_->start();
    }
}

void CasualModePanel::activate()
{
    active_ = true;
    if (result_) {
        mapWidget_->setRoutePlan(result_->routePlan);
    } else {
        mapWidget_->clearRoutePlan();
        scheduleOptimization();
    }
}

void CasualModePanel::deactivate()
{
    active_ = false;
    optimizationTimer_->stop();
}

void CasualModePanel::renderPlan()
{
    routesList_->clear();
    routeDetails_->clear();
    exportButton_->setEnabled(result_.has_value());
    if (!result_) {
        statisticsLabel_->setText(tr("Fleet statistics will appear here."));
        unassignedLabel_->clear();
        return;
    }

    const auto &statistics = result_->statistics;
    const QString combinedDistance = statistics.combinedDistanceGm
        ? QString::fromStdString(pyro::core::formatDistanceGm(*statistics.combinedDistanceGm))
        : tr("unavailable");
    QString jumpgateSummary = tr("Jumpgates: %1").arg(result_->routePlan.jumpgateCount);
    if (!result_->routePlan.jumpgateCountComplete) {
        jumpgateSummary += tr(" (count incomplete: cross-system connection unmapped)");
    }
    statisticsLabel_->setText(tr("Contracts: %1 assigned / %2 total\nShips: %3 active / %4 unused\nCombined distance: %5\n%6")
        .arg(statistics.assignedContracts)
        .arg(statistics.totalAvailableContracts)
        .arg(statistics.activeShipCount)
        .arg(statistics.unusedShipCount)
        .arg(combinedDistance)
        .arg(jumpgateSummary));

    auto *allRoutes = new QListWidgetItem(tr("All ship routes"), routesList_);
    allRoutes->setData(Qt::UserRole, QString{});
    for (const auto &shipRoute : result_->routePlan.shipRoutes) {
        const auto ship = std::find_if(selectedFleet_->ships.begin(), selectedFleet_->ships.end(),
            [&shipRoute](const auto &candidate) { return candidate.id == shipRoute.shipId; });
        const QString shipName = ship == selectedFleet_->ships.end() || ship->name.empty()
            ? fromUtf8(shipRoute.shipId) : fromUtf8(ship->name);
        const QString distance = result_->individualDistancesGm.contains(shipRoute.shipId)
            ? QString::fromStdString(pyro::core::formatDistanceGm(
                  result_->individualDistancesGm.at(shipRoute.shipId)))
            : tr("distance unavailable");
        auto *item = new QListWidgetItem(tr("%1 — %2").arg(shipName, distance), routesList_);
        item->setData(Qt::UserRole, fromUtf8(shipRoute.shipId));
    }
    routesList_->setCurrentRow(0);

    QStringList unassigned;
    for (const auto &[stationId, count] : result_->routePlan.unassignedContractsByStation) {
        unassigned.push_back(tr("%1: %2").arg(stationName(stationId, contractPanel_)).arg(count));
    }
    unassignedLabel_->setText(unassigned.isEmpty()
        ? tr("Unassigned contracts: none")
        : tr("Unassigned contracts:\n%1").arg(unassigned.join("\n")));

    if (!result_->routePlan.warnings.empty()) {
        QStringList warnings;
        for (const auto &warning : result_->routePlan.warnings) {
            warnings.push_back(fromUtf8(warning));
        }
        unassignedLabel_->setText(unassignedLabel_->text() + tr("\nWarnings:\n%1").arg(warnings.join("\n")));
    }
    if (result_->unusedShipIds.size() > 0) {
        QStringList unused;
        for (const auto &shipId : result_->unusedShipIds) {
            unused.push_back(fromUtf8(shipId));
        }
        unassignedLabel_->setText(unassignedLabel_->text() + tr("\nUnused ships: %1").arg(unused.join(", ")));
    }
}

void CasualModePanel::previewExport()
{
    if (!result_ || !selectedFleet_) {
        return;
    }

    const pyro::ui::CasualMapRenderer renderer;
    const QImage image = renderer.render(*selectedFleet_, *result_);
    if (image.isNull()) {
        showStatus(tr("Could not render the route plan image."), true);
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Casual Route Plan Preview"));
    dialog.resize(1200, 850);
    auto *layout = new QVBoxLayout(&dialog);
    auto *preview = new QLabel(&dialog);
    preview->setAlignment(Qt::AlignCenter);
    preview->setMinimumSize(900, 600);
    preview->setPixmap(QPixmap::fromImage(image).scaled(
        QSize{1120, 700}, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    layout->addWidget(preview, 1);
    auto *message = new QLabel(tr("Preview of the current fleet plan."), &dialog);
    layout->addWidget(message);

    auto *buttons = new QHBoxLayout;
    auto *saveButton = new QPushButton(tr("Save PNG…"), &dialog);
    auto *copyButton = new QPushButton(tr("Copy to Clipboard"), &dialog);
    auto *closeButton = new QPushButton(tr("Close"), &dialog);
    buttons->addStretch(1);
    buttons->addWidget(saveButton);
    buttons->addWidget(copyButton);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    connect(saveButton, &QPushButton::clicked, &dialog, [this, &dialog, &image, message] {
        QString path = QFileDialog::getSaveFileName(
            &dialog, tr("Export casual route plan"),
            QDir::home().filePath(QStringLiteral("casual-route-plan.png")),
            tr("PNG image (*.png)"));
        if (path.isEmpty()) {
            return;
        }
        if (!path.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)) {
            path += QStringLiteral(".png");
        }
        if (!image.save(path, "PNG")) {
            message->setText(tr("Could not save PNG to %1").arg(path));
            showStatus(tr("Could not save route plan image."), true);
            return;
        }
        message->setText(tr("Saved PNG to %1").arg(path));
        showStatus(tr("Exported route plan PNG."));
    });
    connect(copyButton, &QPushButton::clicked, &dialog, [this, &image, message] {
        QApplication::clipboard()->setImage(image);
        message->setText(tr("Route map copied to the clipboard."));
        showStatus(tr("Copied route map to clipboard."));
    });
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void CasualModePanel::showRouteDetails(int row)
{
    if (!result_ || row < 0 || row >= routesList_->count()) {
        routeDetails_->clear();
        return;
    }
    const auto *item = routesList_->item(row);
    const auto shipId = toUtf8(item->data(Qt::UserRole).toString());
    if (shipId.empty()) {
        mapWidget_->setHighlightedShipId({});
        routeDetails_->setPlainText(tr("Select a ship route to inspect its starting station and stops."));
        return;
    }
    mapWidget_->setHighlightedShipId(fromUtf8(shipId));

    const auto route = std::find_if(result_->routePlan.shipRoutes.begin(),
                                    result_->routePlan.shipRoutes.end(),
        [&shipId](const auto &candidate) { return candidate.shipId == shipId; });
    if (route == result_->routePlan.shipRoutes.end()) {
        routeDetails_->clear();
        return;
    }
    QStringList lines;
    lines.push_back(tr("Start: %1").arg(route->route.startingStationId
        ? stationName(*route->route.startingStationId, contractPanel_) : tr("not set")));
    for (std::size_t index = 0; index < route->route.stops.size(); ++index) {
        const auto &stop = route->route.stops[index];
        const auto stopDescription = stop.kind == pyro::core::RouteStopKind::Pickup
            ? tr("Pick up %1 contracts at %2")
                  .arg(stop.assignedContractCount).arg(stationName(stop.stationId, contractPanel_))
            : tr("Drop off %1 pickup contracts at %2")
                  .arg(stop.assignedContractCount).arg(stationName(stop.stationId, contractPanel_));
        lines.push_back(tr("%1. %2").arg(index + 1).arg(stopDescription));
        if (!stop.contractIds.empty()) {
            QStringList ids;
            for (const auto &id : stop.contractIds) ids.push_back(fromUtf8(id));
            lines.push_back(tr("   Contracts: %1").arg(ids.join(", ")));
        }
    }
    const auto distance = result_->individualDistancesGm.find(shipId);
    lines.push_back(tr("Route distance: %1").arg(distance == result_->individualDistancesGm.end()
        ? tr("unavailable") : QString::fromStdString(pyro::core::formatDistanceGm(distance->second))));
    routeDetails_->setPlainText(lines.join("\n"));
}

void CasualModePanel::invalidatePlan()
{
    optimizationTimer_->stop();
    if (!result_) {
        scheduleOptimization();
        return;
    }
    result_.reset();
    if (active_) {
        mapWidget_->clearRoutePlan();
        mapWidget_->setHighlightedShipId({});
    }
    renderPlan();
    showStatus(tr("Updating route as inputs change…"));
    scheduleOptimization();
}

void CasualModePanel::showStatus(const QString &message, bool isError)
{
    statusLabel_->setText(message);
    statusLabel_->setStyleSheet(isError ? QStringLiteral("color: #c0392b;") : QString{});
}
