pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon)
add_executable(heptane-osk osk.cpp)
target_link_libraries(heptane-osk PRIVATE look Qt6::Widgets Qt6::DBus KF6::GuiAddons Plasma::KWaylandClient PkgConfig::XKB)
install(TARGETS heptane-osk DESTINATION bin)
