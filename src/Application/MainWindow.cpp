#include "Application/MainWindow.h"

#include "DeveloperOptions.h"
#include "Core/World/WorldDataService.h"
#include "Core/World/PyroWorld.h"
#include "UI/Panels/CasualModePanel.h"
#include "UI/Panels/ContractPanel.h"
#include "UI/Panels/EventModePanel.h"
#include "UI/Panels/FleetPanel.h"
#include "UI/Map/PyroMapWidget.h"

#include <QHBoxLayout>
#include <QComboBox>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QSplitter>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QSignalBlocker>
#include <QWidget>

#include <memory>
#include <set>

namespace {
std::shared_ptr<const pyro::core::DistanceMatrix> makeWorldDistances(const pyro::core::WorldMapData &world)
{
    std::vector<pyro::core::EntityId> ids;
    std::set<pyro::core::EntityId> included;
    for (const auto &station : pyro::core::pyroStations()) {
        ids.push_back(station.id);
        included.insert(station.id);
    }
    for (const auto &location : world.locations) {
        if (included.insert(location.id).second) ids.push_back(location.id);
    }
    auto matrix = std::make_shared<pyro::core::DistanceMatrix>(std::move(ids));
    const auto &pyroDistances = pyro::core::pyroDistanceMatrix();
    for (const auto &from : pyro::core::pyroStations()) {
        for (const auto &to : pyro::core::pyroStations()) {
            if (from.id >= to.id) continue;
            if (const auto distance = pyroDistances.distanceBetween(from.id, to.id))
                matrix->setDistance(from.id, to.id, *distance);
        }
    }
    pyro::core::configureWorldTravel(*matrix, world);
    return matrix;
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("Redwind Contract Planner");
    setWindowIcon(QIcon(QStringLiteral(":/icons/redwindLinehaulLogo.png")));
    resize(1500, 900);

    auto *workspace = new QSplitter(Qt::Horizontal, this);
    auto *modePages = new QTabWidget(workspace);
    modePages->setMinimumWidth(620);

    auto *mapPage = new QWidget(workspace);
    auto *mapLayout = new QVBoxLayout(mapPage);
    auto *mapControls = new QHBoxLayout;
    auto *mapDescription = new QLabel(tr("Shared live route map"), mapPage);
    auto *systemSelector = new QComboBox(mapPage);
    systemSelector->setMinimumWidth(140);
    systemSelector->setAccessibleName(tr("Map system"));
    systemSelector->setToolTip(tr("Choose the star system displayed on the map."));
    auto *updateGameDataButton = new QPushButton(tr("Update Game Data"), mapPage);
    auto *fitMapButton = new QPushButton(tr("Fit Map"), mapPage);
    mapControls->addWidget(mapDescription);
    mapControls->addStretch(1);
    mapControls->addWidget(systemSelector);
    mapControls->addWidget(updateGameDataButton);
    mapControls->addWidget(fitMapButton);

    auto *mapWidget = new PyroMapWidget(mapPage);
    auto *mapStatus = new QLabel(tr("Route lines update with the active planning mode."), mapPage);
    mapLayout->addLayout(mapControls);
    mapLayout->addWidget(mapWidget, 1);
    mapLayout->addWidget(mapStatus);
    connect(fitMapButton, &QPushButton::clicked, mapWidget, &PyroMapWidget::fitToMap);
    connect(systemSelector, qOverload<int>(&QComboBox::currentIndexChanged), mapWidget,
        [systemSelector, mapWidget, mapStatus](int index) {
            if (index < 0) return;
            mapWidget->setCurrentSystemId(systemSelector->currentData().toString());
            mapStatus->setText(QObject::tr("Map system: %1")
                .arg(systemSelector->currentText()));
        });

    if constexpr (pyro::developer::EnableStationMapEditor) {
        auto *editPositionsButton = new QPushButton(tr("Edit Positions"), mapPage);
        editPositionsButton->setCheckable(true);
        auto *savePositionsButton = new QPushButton(tr("Save Layout…"), mapPage);
        savePositionsButton->setEnabled(false);
        mapControls->insertWidget(1, editPositionsButton);
        mapControls->insertWidget(2, savePositionsButton);
        connect(editPositionsButton, &QPushButton::toggled, mapWidget,
                &PyroMapWidget::setStationEditingEnabled);
        connect(editPositionsButton, &QPushButton::toggled, savePositionsButton,
                &QPushButton::setEnabled);
        connect(savePositionsButton, &QPushButton::clicked, mapWidget,
                &PyroMapWidget::saveStationPositions);
        connect(mapWidget, &PyroMapWidget::stationPositionChanged, mapPage,
                [mapStatus](const QString &stationName, double mapX, double mapY) {
                    mapStatus->setText(QObject::tr("%1 position: %2, %3")
                        .arg(stationName).arg(mapX, 0, 'f', 3).arg(mapY, 0, 'f', 3));
                });
        connect(mapWidget, &PyroMapWidget::stationLayoutStatus, mapPage,
                [mapStatus](const QString &result) { mapStatus->setText(result); });
    }

    auto *casualPage = new QWidget(modePages);
    auto *casualLayout = new QVBoxLayout(casualPage);
    auto *casualInputs = new QTabWidget(casualPage);
    auto *routePage = new QWidget(casualInputs);
    auto *routeLayout = new QVBoxLayout(routePage);
    auto *contractPage = new QWidget(casualInputs);
    auto *contractLayout = new QVBoxLayout(contractPage);
    auto *contractPanel = new ContractPanel(contractPage);
    auto *casualModePanel = new CasualModePanel(contractPanel, mapWidget, routePage);
    routeLayout->addWidget(casualModePanel);
    contractLayout->addWidget(contractPanel);
    casualInputs->addTab(routePage, tr("Routes"));
    casualInputs->addTab(contractPage, tr("Pickups / Dropoffs"));
    casualLayout->addWidget(casualInputs);

    connect(mapWidget, &PyroMapWidget::stationSelected, casualPage,
            [contractPanel](const QString &stationId, const QString &) {
                contractPanel->selectStation(stationId);
            });
    connect(mapWidget, &PyroMapWidget::stationCountsChanged,
            contractPanel, &ContractPanel::setStationCounts);
    connect(mapWidget, &PyroMapWidget::contractEndpointAssignmentRequested,
            contractPanel, &ContractPanel::assignSelectedContractEndpoint);
    connect(contractPanel, &ContractPanel::stationSelectionRequested,
            mapWidget, &PyroMapWidget::selectStation);
    connect(contractPanel, &ContractPanel::contractCountsChanged,
            casualModePanel, &CasualModePanel::invalidatePlan);
    const auto refreshMapCounts = [contractPanel, mapWidget] {
        mapWidget->setWorkCounts(contractPanel->contractSet(), contractPanel->dropoffSet());
    };
    refreshMapCounts();
    connect(contractPanel, &ContractPanel::contractCountsChanged, casualPage, refreshMapCounts);

    auto *eventPage = new QWidget(modePages);
    auto *eventLayout = new QVBoxLayout(eventPage);
    auto *eventScroll = new QScrollArea(eventPage);
    eventScroll->setWidgetResizable(true);
    auto *eventModePanel = new EventModePanel(contractPanel, mapWidget, eventScroll);
    eventScroll->setWidget(eventModePanel);
    eventLayout->addWidget(eventScroll);
    connect(contractPanel, &ContractPanel::contractCountsChanged,
            eventModePanel, &EventModePanel::contractsChanged);

    connect(modePages, &QTabWidget::currentChanged, casualModePanel,
            [casualModePanel, eventModePanel, mapWidget, mapStatus](int index) {
                if (index == 0) {
                    mapWidget->setRoutePlanLabel(QObject::tr("CASUAL ROUTES"));
                    eventModePanel->deactivate();
                    casualModePanel->activate();
                    mapStatus->setText(QObject::tr("Casual Mode live routes"));
                } else if (index == 1) {
                    mapWidget->setRoutePlanLabel(QObject::tr("EVENT TEAMS"));
                    casualModePanel->deactivate();
                    eventModePanel->activate();
                    mapStatus->setText(QObject::tr("Event Mode team routes"));
                } else {
                    casualModePanel->deactivate();
                    eventModePanel->deactivate();
                    mapWidget->setRoutePlanLabel(QObject::tr("PYRO SYSTEM"));
                    mapWidget->clearRoutePlan();
                    mapStatus->setText(QObject::tr("Pyro system map · coordinates are for display only"));
                }
            });

    modePages->addTab(casualPage, tr("Casual Mode"));
    modePages->addTab(eventPage, tr("Event Mode"));
    auto *fleetPanel = new FleetPanel(modePages);
    modePages->addTab(fleetPanel, tr("Fleet"));

    workspace->addWidget(modePages);
    workspace->addWidget(mapPage);
    workspace->setStretchFactor(0, 0);
    workspace->setStretchFactor(1, 1);
    workspace->setSizes({820, 680});
    setCentralWidget(workspace);

    worldDataService_ = new pyro::core::WorldDataService(this);
    const auto showSnapshotStatus = [this, mapStatus, mapWidget, systemSelector, casualModePanel, eventModePanel, contractPanel, fleetPanel](const pyro::core::WorldDataUpdateResult &result) {
        if (!result.snapshot) {
            mapStatus->setText(result.message);
            return;
        }
        QString parseError;
        const auto world = worldDataService_->cachedWorldMap(&parseError);
        if (!world) {
            mapStatus->setText(result.message + tr(" World data could not be loaded: %1").arg(parseError));
            return;
        }
        const QString previousSystemId = mapWidget->currentSystemId();
        auto sharedWorld = std::make_shared<const pyro::core::WorldMapData>(*world);
        mapWidget->setWorldMapData(sharedWorld);
        contractPanel->setWorldMapData(*world);
        casualModePanel->refreshWorldLocations();
        eventModePanel->refreshWorldLocations();
        const auto sharedDistances = makeWorldDistances(*world);
        casualModePanel->setDistanceMatrix(sharedDistances);
        eventModePanel->setDistanceMatrix(sharedDistances);
        QString catalogError;
        if (const auto catalog = worldDataService_->cachedSourceCatalog(&catalogError); catalog) {
            fleetPanel->setSourceShips(catalog->ships);
            if (!catalog->contracts.empty()) contractPanel->setSourceContractReviews(catalog->contractReviews);
        }
        {
            const QSignalBlocker blocker(systemSelector);
            systemSelector->clear();
            for (const auto &system : world->systems) {
                systemSelector->addItem(QString::fromStdString(system.name),
                                        QString::fromStdString(system.id));
            }
            int desiredIndex = systemSelector->findData(previousSystemId);
            if (desiredIndex < 0) desiredIndex = systemSelector->findData(mapWidget->currentSystemId());
            if (desiredIndex >= 0) systemSelector->setCurrentIndex(desiredIndex);
        }
        mapStatus->setText(result.message + tr(" Parsed %1 systems, %2 locations, and %3 explicit jump connections.")
            .arg(static_cast<qulonglong>(world->systems.size()))
            .arg(static_cast<qulonglong>(world->locations.size()))
            .arg(static_cast<qulonglong>(world->jumpgates.size()))
            + (world->importWarnings.empty() ? QString{} : tr(" %1 source records were skipped or need review.")
                .arg(static_cast<qulonglong>(world->importWarnings.size())))
            + (catalogError.isEmpty() ? QString{} : tr(" Contract/ship catalog: %1").arg(catalogError)));
    };
    connect(updateGameDataButton, &QPushButton::clicked, this,
        [this, updateGameDataButton, mapStatus, showSnapshotStatus] {
            updateGameDataButton->setEnabled(false);
            mapStatus->setText(tr("Fetching and validating game data from GitHub…"));
            worldDataService_->refresh([updateGameDataButton, showSnapshotStatus](pyro::core::WorldDataUpdateResult result) {
                updateGameDataButton->setEnabled(true);
                showSnapshotStatus(result);
            });
        });

    if (const auto cached = worldDataService_->cachedSnapshot()) {
        showSnapshotStatus({true, cached, tr("Offline game data cache available · revision %1.")
            .arg(cached->commit.left(10))});
    } else {
        mapStatus->setText(tr("No cached game data yet · checking GitHub"));
    }
    worldDataService_->checkScheduledUpdate(showSnapshotStatus);
}
