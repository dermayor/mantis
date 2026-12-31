find_package(ftxui 6 QUIET)
if(NOT ftxui_FOUND)
  include(FetchContent)
  set(FTXUI_ENABLE_INSTALL OFF CACHE INTERNAL "")
  set(FTXUI_QUIET ON CACHE INTERNAL "")
  FetchContent_Declare(
    ftxui
    GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI.git
    GIT_TAG 5cfed50702f52d51c1b189b5f97f8beaf5eaa2a6 # v6.1.9
  )
  # our warnings (as errors) shouldn't apply to it
  get_directory_property(MANTIS_COMPILE_OPTIONS COMPILE_OPTIONS)
  set_directory_properties(PROPERTIES COMPILE_OPTIONS "")
  FetchContent_MakeAvailable(ftxui)
  set_directory_properties(PROPERTIES COMPILE_OPTIONS "${MANTIS_COMPILE_OPTIONS}")
endif()

add_executable(mantis_tui main.cpp $<TARGET_OBJECTS:mantis_tui_core> $<TARGET_OBJECTS:mantis_engine>)
target_link_libraries(mantis_tui PRIVATE mantis nlohmann_json::nlohmann_json Threads::Threads ftxui::component)
set_target_properties(mantis_tui PROPERTIES OUTPUT_NAME mantis-tui RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})

install(TARGETS mantis_tui DESTINATION ${CMAKE_INSTALL_BINDIR})
