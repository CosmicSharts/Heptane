add_executable(heptane-setup main.cpp)
target_link_libraries(heptane-setup PRIVATE look Qt6::Widgets Qt6::DBus Qt6::Network KF6::ConfigCore KF6::WindowSystem LayerShellQt::Interface)
install(TARGETS heptane-setup DESTINATION bin COMPONENT setup EXCLUDE_FROM_ALL)
