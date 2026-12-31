find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets) # what Ubuntu 24.04 and Mint 22 have

# all of the ui except for main, used by its test as well
add_library(mantis_app_ui STATIC main_window.cpp mission_dialog.cpp sdr_dialog.cpp theme.cpp widgets.cpp)
target_link_libraries(mantis_app_ui PUBLIC mantis nlohmann_json::nlohmann_json Threads::Threads Qt6::Widgets)

add_executable(mantis_app main.cpp $<TARGET_OBJECTS:mantis_engine>)
target_link_libraries(mantis_app PRIVATE mantis_app_ui)
set_target_properties(mantis_app PROPERTIES OUTPUT_NAME mantis-app RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})

install(TARGETS mantis_app DESTINATION ${CMAKE_INSTALL_BINDIR})
