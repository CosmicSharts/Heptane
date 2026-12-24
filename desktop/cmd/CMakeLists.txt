add_executable(cmd cmd.cpp edit.cpp tools.cpp)
set_target_properties(cmd PROPERTIES AUTOMOC OFF)
install(TARGETS cmd DESTINATION lib/heptane)

find_package(qtermwidget6 REQUIRED)
add_executable(heptane-cmd window.cpp)
target_link_libraries(heptane-cmd PRIVATE look Qt6::Widgets Qt6::Network Qt6::DBus KF6::ConfigCore KF6::ConfigGui qtermwidget6)
install(TARGETS heptane-cmd DESTINATION bin)
