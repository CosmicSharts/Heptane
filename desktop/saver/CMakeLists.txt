add_executable(heptane-saver main.cpp savers.cpp)
target_link_libraries(heptane-saver PRIVATE look Qt6::Widgets Qt6::DBus Qt6::Concurrent LayerShellQt::Interface)
install(TARGETS heptane-saver DESTINATION bin)
