#include "Application/MainWindow.h"

#include "DeveloperOptions.h"
#include "UI/Panels/CasualModePanel.h"
#include "UI/Panels/ContractPanel.h"
#include "UI/Panels/EventModePanel.h"
#include "UI/Panels/FleetPanel.h"
#include "UI/Map/PyroMapWidget.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QSplitter>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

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
    auto *fitMapButton = new QPushButton(tr("Fit Map"), mapPage);
    mapControls->addWidget(mapDescription);
    mapControls->addStretch(1);
    mapControls->addWidget(fitMapButton);

    auto *mapWidget = new PyroMapWidget(mapPage);
    auto *mapStatus = new QLabel(tr("Route lines update with the active planning mode."), mapPage);
    mapLayout->addLayout(mapControls);
    mapLayout->addWidget(mapWidget, 1);
    mapLayout->addWidget(mapStatus);
    connect(fitMapButton, &QPushButton::clicked, mapWidget, &PyroMapWidget::fitToMap);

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
    modePages->addTab(new FleetPanel(modePages), tr("Fleet"));

    workspace->addWidget(modePages);
    workspace->addWidget(mapPage);
    workspace->setStretchFactor(0, 0);
    workspace->setStretchFactor(1, 1);
    workspace->setSizes({820, 680});
    setCentralWidget(workspace);
}
