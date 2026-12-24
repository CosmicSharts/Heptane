find_package(KF6 REQUIRED COMPONENTS IdleTime Archive)
find_library(CRYPT crypt REQUIRED)
add_executable(heptane-shell shell.h explorer.h shelf.h tags.h main.cpp bar.cpp start.cpp preview.cpp flyouts.cpp tray.cpp status.cpp notify.cpp windows.cpp desktop.cpp files.cpp jobs.cpp dialogs.cpp explorer.cpp shelf.cpp tags.cpp seek.cpp control.cpp sheets.cpp portal.cpp uac.cpp tools.cpp disk.cpp ease.cpp folds.cpp mobile.cpp)
target_link_libraries(heptane-shell PRIVATE prints look Qt6::Widgets Qt6::DBus Qt6::Concurrent KF6::ConfigCore KF6::KIOCore KF6::KIOGui KF6::KIOWidgets KF6::KIOFileWidgets KF6::Service KF6::Solid KF6::GlobalAccel KF6::IdleTime KF6::Archive
  KF6::GuiAddons KF6::WindowSystem KF6::NetworkManagerQt KF6::Screen LayerShellQt::Interface Plasma::KWaylandClient PkgConfig::PULSE PolkitQt6-1::Agent Qt6::PrintSupport ${CRYPT})
target_precompile_headers(heptane-shell PRIVATE shell.h)
install(TARGETS heptane-shell DESTINATION bin)
