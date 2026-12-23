add_executable(probe probe.cpp)
target_link_libraries(probe PRIVATE Qt6::Gui Qt6::DBus Plasma::KWaylandClient)
