add_executable(heptane-gadgets gadget.h main.cpp gadgets.cpp gallery.cpp)
target_link_libraries(heptane-gadgets PRIVATE look Qt6::Widgets Qt6::DBus Qt6::Network LayerShellQt::Interface)
install(TARGETS heptane-gadgets DESTINATION bin)
