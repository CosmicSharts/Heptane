find_library(PAM pam REQUIRED)
add_executable(heptane-logon main.cpp)
target_link_libraries(heptane-logon PRIVATE look Qt6::Widgets Qt6::DBus Qt6::Network Qt6::Concurrent LayerShellQt::Interface ${PAM})
install(TARGETS heptane-logon DESTINATION bin)
