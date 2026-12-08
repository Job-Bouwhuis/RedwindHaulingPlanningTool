find_package(Qt6 6.2 REQUIRED COMPONENTS Test Widgets)

add_executable(pyro_logistics_planner_tests
    FoundationTests.cpp
    ../src/Application/MainWindow.cpp
    ../src/Application/MainWindow.h
    ../src/UI/Panels/CasualModePanel.cpp
    ../src/UI/Panels/CasualModePanel.h
    ../src/UI/Panels/ContractPanel.cpp
    ../src/UI/Panels/ContractPanel.h
    ../src/UI/Panels/FleetPanel.cpp
    ../src/UI/Panels/FleetPanel.h
    ../src/UI/Panels/EventModePanel.cpp
    ../src/UI/Panels/EventModePanel.h
    ../src/UI/Map/PyroMapWidget.cpp
    ../src/UI/Map/PyroMapWidget.h
)

target_link_libraries(pyro_logistics_planner_tests PRIVATE pyro_persistence pyro_routing pyro_export Qt6::Test Qt6::Widgets)
target_include_directories(pyro_logistics_planner_tests PRIVATE ../src)

add_test(NAME foundation_tests COMMAND pyro_logistics_planner_tests)

add_executable(pyro_core_model_tests ModelTests.cpp)
target_link_libraries(pyro_core_model_tests PRIVATE pyro_core Qt6::Test)
add_test(NAME core_model_tests COMMAND pyro_core_model_tests)

add_executable(pyro_persistence_tests PersistenceTests.cpp)
target_link_libraries(pyro_persistence_tests PRIVATE pyro_persistence Qt6::Test Qt6::Core)
add_test(NAME persistence_tests COMMAND pyro_persistence_tests)

add_executable(pyro_routing_tests RoutingTests.cpp)
target_link_libraries(pyro_routing_tests PRIVATE pyro_routing Qt6::Test)
add_test(NAME routing_tests COMMAND pyro_routing_tests)

add_executable(pyro_casual_optimizer_tests CasualFleetOptimizerTests.cpp)
target_link_libraries(pyro_casual_optimizer_tests PRIVATE pyro_routing Qt6::Test)
add_test(NAME casual_optimizer_tests COMMAND pyro_casual_optimizer_tests)

add_executable(pyro_export_tests CasualMapRendererTests.cpp)
target_link_libraries(pyro_export_tests PRIVATE pyro_export Qt6::Test Qt6::Widgets)
add_test(NAME casual_map_export_tests COMMAND pyro_export_tests)
set_tests_properties(casual_map_export_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
set_tests_properties(foundation_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
