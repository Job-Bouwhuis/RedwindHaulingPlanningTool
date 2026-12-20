cmake_minimum_required(VERSION 3.21)

project(RedwindContractPlanner
    VERSION 0.1.0
    DESCRIPTION "Offline contract planner for Redwind hauling routes"
    LANGUAGES CXX
)

include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Network Widgets)

add_executable(pyro_logistics_planner WIN32
    src/DeveloperOptions.h
    src/Application/Main.cpp
    src/Application/MainWindow.cpp
    src/Application/MainWindow.h
    src/Core/World/WorldDataService.cpp
    src/Core/World/WorldDataService.h
    src/Core/World/SourceCatalogReader.cpp
    src/Core/World/SourceCatalogReader.h
    resources.qrc
    src/UI/Panels/CasualModePanel.cpp
    src/UI/Panels/CasualModePanel.h
    src/UI/Panels/ContractPanel.cpp
    src/UI/Panels/ContractPanel.h
    src/UI/Panels/FleetPanel.cpp
    src/UI/Panels/FleetPanel.h
    src/UI/Panels/EventModePanel.cpp
    src/UI/Panels/EventModePanel.h
    src/UI/Map/PyroMapWidget.cpp
    src/UI/Map/PyroMapWidget.h
    src/UI/Map/PlanetaryBodyView.cpp
    src/UI/Map/PlanetaryBodyView.h
)
set_target_properties(pyro_logistics_planner PROPERTIES OUTPUT_NAME redwind_contract_planner)

target_link_libraries(pyro_logistics_planner PRIVATE Qt6::Widgets Qt6::Network)
target_include_directories(pyro_logistics_planner PRIVATE src)

add_library(pyro_core
    src/Core/Models/Models.cpp
    src/Core/Models/Validation.cpp
    src/Core/World/DistanceMatrix.cpp
    src/Core/World/PyroWorld.cpp
    src/Core/World/HaulingContractClassifier.cpp
    src/Core/World/HaulingContractClassifier.h
    src/Core/World/SourceDataModels.h
    src/Core/World/WorldModel.cpp
    src/Core/World/WorldModel.h
    src/Core/Models/Models.h
    src/Core/Models/Validation.h
    src/Core/World/DistanceMatrix.h
    src/Core/World/PyroWorld.h
)
target_include_directories(pyro_core PUBLIC src)

add_library(pyro_persistence
    src/Core/Persistence/FleetProfileStore.cpp
    src/Core/Persistence/FleetProfileStore.h
    src/Core/Persistence/ShipPrefabStore.cpp
    src/Core/Persistence/ShipPrefabStore.h
)
target_link_libraries(pyro_persistence PUBLIC pyro_core Qt6::Core)
target_include_directories(pyro_persistence PUBLIC src)
target_link_libraries(pyro_logistics_planner PRIVATE pyro_persistence)

add_library(pyro_routing
    src/Core/Routing/InitialRoutingEngine.cpp
    src/Core/Routing/InitialRoutingEngine.h
    src/Core/Routing/CasualFleetOptimizer.cpp
    src/Core/Routing/CasualFleetOptimizer.h
    src/Core/Routing/EventOptimizer.cpp
    src/Core/Routing/EventOptimizer.h
)
target_link_libraries(pyro_routing PUBLIC pyro_core)
target_include_directories(pyro_routing PUBLIC src)
target_link_libraries(pyro_logistics_planner PRIVATE pyro_routing)

add_library(pyro_export
    src/UI/Export/CasualMapRenderer.cpp
    src/UI/Export/CasualMapRenderer.h
    src/UI/Export/EventAssignmentRenderer.cpp
    src/UI/Export/EventAssignmentRenderer.h
    src/UI/Map/RouteColorPalette.h
)
target_link_libraries(pyro_export PUBLIC pyro_routing Qt6::Gui)
target_include_directories(pyro_export PUBLIC src)
target_link_libraries(pyro_logistics_planner PRIVATE pyro_export)

install(TARGETS pyro_logistics_planner
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)
if(UNIX AND NOT APPLE)
    configure_file(
        packaging/linux/redwind-contract-planner.desktop.in
        "${CMAKE_CURRENT_BINARY_DIR}/redwind-contract-planner.desktop"
        @ONLY
    )
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/redwind-contract-planner.desktop"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/applications"
    )
    install(FILES assets/redwindLinehaulLogo.png
        DESTINATION "${CMAKE_INSTALL_DATADIR}/pixmaps"
        RENAME redwind-contract-planner.png
    )
endif()

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
