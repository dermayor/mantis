find_package(Catch2 3 REQUIRED)
include(Catch)

# most of the library is hidden, so the tests use its object files instead of linking against it
add_executable(
  mantis_tests
  test_config.cpp
  test_device_manager.cpp
  test_engine.cpp
  test_errors.cpp
  test_gpio.cpp
  test_missions.cpp
  test_msdr_params.cpp
  test_msocket.cpp
  test_pipes.cpp
  test_time_tag.cpp
  test_tui.cpp
  test_virtual_channels.cpp
  $<TARGET_OBJECTS:mantis_engine>
  $<TARGET_OBJECTS:mantis_tui_core>
  $<TARGET_OBJECTS:mantis_objects>)
target_precompile_headers(mantis_tests REUSE_FROM mantis_objects)

target_include_directories(mantis_tests PRIVATE ${PROJECT_BINARY_DIR}/include
                                                ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(mantis_tests PRIVATE Catch2::Catch2WithMain Threads::Threads
                                           nlohmann_json::nlohmann_json ${MANTIS_DRIVER_LIBS} ${MANTIS_DPDK_LIBS})

if(UHD_FOUND)
  # a fake usrp, so that the uhd driver can be tested without a radio. See fake_uhd/fake_usrp.h
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  find_path(MULTI_USRP_DIR uhd/usrp/multi_usrp.hpp HINTS ${UHD_INCLUDE_DIRS} REQUIRED)
  set(FAKE_UHD_DIR ${CMAKE_CURRENT_BINARY_DIR}/fake_uhd)
  file(MAKE_DIRECTORY ${FAKE_UHD_DIR})
  add_custom_command(
    OUTPUT ${FAKE_UHD_DIR}/fake_usrp_base.h
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/fake_uhd/generate_base.py
            ${MULTI_USRP_DIR} ${FAKE_UHD_DIR}/fake_usrp_base.h
    DEPENDS fake_uhd/generate_base.py ${MULTI_USRP_DIR}/uhd/usrp/multi_usrp.hpp ${MULTI_USRP_DIR}/uhd/stream.hpp)
  add_custom_target(fake_usrp_base DEPENDS ${FAKE_UHD_DIR}/fake_usrp_base.h)

  target_sources(mantis_tests PRIVATE test_uhd.cpp test_dpdk.cpp fake_uhd/fake_usrp.cpp)
  target_include_directories(mantis_tests PRIVATE ${FAKE_UHD_DIR})
  if(MANTIS_DPDK)
    target_compile_definitions(mantis_tests PRIVATE MANTIS_TEST_DPDK)
  endif()
  add_dependencies(mantis_tests fake_usrp_base)

  # an executable of its own, as it replaces operator new
  add_executable(mantis_allocation_tests test_uhd_allocations.cpp fake_uhd/fake_usrp.cpp
                                         $<TARGET_OBJECTS:mantis_objects>)
  target_precompile_headers(mantis_allocation_tests REUSE_FROM mantis_objects)
  target_include_directories(mantis_allocation_tests PRIVATE ${PROJECT_BINARY_DIR}/include
                                                             ${PROJECT_SOURCE_DIR}/include ${FAKE_UHD_DIR})
  target_link_libraries(mantis_allocation_tests PRIVATE Catch2::Catch2WithMain Threads::Threads
                        nlohmann_json::nlohmann_json ${MANTIS_DRIVER_LIBS} ${MANTIS_DPDK_LIBS})
  add_dependencies(mantis_allocation_tests fake_usrp_base)
  catch_discover_tests(mantis_allocation_tests PROPERTIES TIMEOUT 60)

  if(CMAKE_SYSTEM_NAME STREQUAL "Linux") # there is no simple way to preload on macOS
    add_library(fake_usrp MODULE fake_uhd/fake_usrp.cpp)
    target_include_directories(fake_usrp PRIVATE ${FAKE_UHD_DIR})
    target_link_libraries(fake_usrp PRIVATE ${MANTIS_DRIVER_LIBS})
    add_dependencies(fake_usrp fake_usrp_base)
    add_test(NAME uhd_binaries
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/test_uhd_binaries.sh $<TARGET_FILE:mantis_bin>
                     $<TARGET_FILE:fake_usrp> $<$<BOOL:${COMPILE_EXAMPLES}>:$<TARGET_FILE:multi_channel_check>>
                     $<$<BOOL:${COMPILE_EXAMPLES}>:$<TARGET_FILE:pipe_scheduled>>)
    set_tests_properties(uhd_binaries PROPERTIES TIMEOUT 120)
  endif()
endif()

# every test case runs in a process of its own, as the device manager is a singleton
catch_discover_tests(mantis_tests PROPERTIES TIMEOUT 60)

add_test(NAME cli COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/test_cli.sh $<TARGET_FILE:mantis_bin>)
set_tests_properties(cli PROPERTIES TIMEOUT 120)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME configure_dpdk COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_configure_dpdk.py
                                       ${PROJECT_SOURCE_DIR}/scripts/configure_dpdk.sh)
  set_tests_properties(configure_dpdk PROPERTIES TIMEOUT 60)
  add_test(NAME cmake_dpdk_macos COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/test_cmake_dpdk.sh ${CMAKE_COMMAND}
                                         ${PROJECT_SOURCE_DIR})
  set_tests_properties(cmake_dpdk_macos PROPERTIES TIMEOUT 60)
endif()

# the code in docs/classes. Uses the object files as well, since some of the pages are about internals
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(DOCS_DIR ${PROJECT_SOURCE_DIR}/docs/classes)
set(DOCS_TEST ${CMAKE_CURRENT_SOURCE_DIR}/test_docs.py)
file(GLOB DOCS_PAGES CONFIGURE_DEPENDS ${DOCS_DIR}/*.md)
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/docs_code.cpp
  COMMAND ${Python3_EXECUTABLE} ${DOCS_TEST} generate ${DOCS_DIR} ${CMAKE_CURRENT_BINARY_DIR}/docs_code.cpp
  DEPENDS ${DOCS_PAGES} ${DOCS_TEST})
add_executable(mantis_docs_code ${CMAKE_CURRENT_BINARY_DIR}/docs_code.cpp $<TARGET_OBJECTS:mantis_engine>
                                $<TARGET_OBJECTS:mantis_objects>)
target_precompile_headers(mantis_docs_code REUSE_FROM mantis_objects)
target_include_directories(mantis_docs_code PRIVATE ${PROJECT_BINARY_DIR}/include ${PROJECT_SOURCE_DIR}/include
                                                    ${PROJECT_SOURCE_DIR})
target_link_libraries(mantis_docs_code PRIVATE Threads::Threads nlohmann_json::nlohmann_json ${MANTIS_DRIVER_LIBS}
                                               ${MANTIS_DPDK_LIBS})
add_test(NAME docs_cpp COMMAND ${Python3_EXECUTABLE} ${DOCS_TEST} cpp ${DOCS_DIR} $<TARGET_FILE:mantis_docs_code>)
add_test(NAME docs_links COMMAND ${Python3_EXECUTABLE} ${DOCS_TEST} links ${PROJECT_SOURCE_DIR})
set_tests_properties(docs_cpp docs_links PROPERTIES TIMEOUT 120)

if(MANTIS_TUI)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME tui_smoke COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_tui_smoke.py
                                  $<TARGET_FILE:mantis_tui>)
  set_tests_properties(tui_smoke PROPERTIES TIMEOUT 120)
endif()

if(MANTIS_APP)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
  add_executable(mantis_app_tests test_app.cpp $<TARGET_OBJECTS:mantis_engine>)
  target_link_libraries(mantis_app_tests PRIVATE mantis_app_ui Catch2::Catch2 Qt6::Test)
  catch_discover_tests(mantis_app_tests PROPERTIES TIMEOUT 60)
endif()

if(PyMantisEnabled)
  # same layout as an installed package
  set(PYMANTIS_DIR ${CMAKE_CURRENT_BINARY_DIR}/python/mantis)
  add_custom_target(
    mantis_python_package ALL
    DEPENDS mantis_python
    COMMAND ${CMAKE_COMMAND} -E make_directory ${PYMANTIS_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy ${PROJECT_SOURCE_DIR}/python/__init__.py $<TARGET_FILE:mantis_python>
            ${PYMANTIS_DIR})
  add_test(NAME python COMMAND ${Python3_EXECUTABLE} -m unittest discover -v -s
                               ${CMAKE_CURRENT_SOURCE_DIR}/python)
  set_tests_properties(python PROPERTIES ENVIRONMENT "PYTHONPATH=${CMAKE_CURRENT_BINARY_DIR}/python" TIMEOUT 120)
  add_test(NAME python_examples
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_examples.py
                   ${PROJECT_SOURCE_DIR}/examples/python/pipe_simple.py
                   ${PROJECT_SOURCE_DIR}/examples/python/pipe_scheduled.py)
  set_tests_properties(
    python_examples PROPERTIES ENVIRONMENT "PYTHONPATH=${CMAKE_CURRENT_BINARY_DIR}/python" TIMEOUT 120
                               SKIP_RETURN_CODE 77)
  add_test(NAME docs_python COMMAND ${Python3_EXECUTABLE} ${DOCS_TEST} python ${DOCS_DIR})
  set_tests_properties(docs_python PROPERTIES ENVIRONMENT "PYTHONPATH=${CMAKE_CURRENT_BINARY_DIR}/python" TIMEOUT 120
                                              SKIP_RETURN_CODE 77)
endif()

if(COMPILE_EXAMPLES)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME cpp_examples COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_examples.py
                                     $<TARGET_FILE:pipe_simple> $<TARGET_FILE:pipe_scheduled>)
  set_tests_properties(cpp_examples PROPERTIES TIMEOUT 120)
endif()
