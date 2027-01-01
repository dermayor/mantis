cmake_minimum_required(VERSION 3.18 FATAL_ERROR)

# declare project
project(mantis VERSION 0.1.0)

# CXX standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(PYTHON "Build the python bindings" OFF)
option(COMPILE_EXAMPLES "Build the C++ examples" OFF)
option(MANTIS_TESTS "Build the tests, requires Catch2 3" OFF)
option(MANTIS_TUI "Build the terminal ui (mantis-tui), downloads FTXUI if it isn't installed" OFF)
option(MANTIS_APP "Build the desktop app (mantis-app), requires Qt 6.4 or newer. Linux only" OFF)
option(MANTIS_DPDK "Link DPDK, so that USRPs can use it. Linux only, still has to be enabled by the config" OFF)
# before anything else, so that it isn't hidden by another error like a missing UHD
if(MANTIS_DPDK AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "MANTIS_DPDK can't be used on ${CMAKE_SYSTEM_NAME}, UHD only supports DPDK on Linux. "
                      "Remove -DMANTIS_DPDK=ON")
endif()
if(MANTIS_APP AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "MANTIS_APP isn't supported on ${CMAKE_SYSTEM_NAME} yet, use mantis-tui (-DMANTIS_TUI=ON)")
endif()
option(MANTIS_WERROR "Treat warnings as errors" ON)
# a wheel may be used on a different machine than the one that built it
if(DEFINED SKBUILD)
  option(MANTIS_NATIVE "Optimize for the native arch" OFF)
else()
  option(MANTIS_NATIVE "Optimize for the native arch" ON)
endif()

# generate version config an supported drivers list
configure_file(cmake_templates/version.h.in
               ${CMAKE_CURRENT_BINARY_DIR}/include/mantis/version.h)

#####################################################################################
##                                 Compiler Flags                                  ##
#####################################################################################

# add warnings as errors and all warnings
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wall>)
if(MANTIS_WERROR)
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Werror>)
endif()

# compile as hidden for linking
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fvisibility=hidden>)

# compile with position independent code
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fPIC>)

# Set build optimisation options for the native arch
if(MANTIS_NATIVE AND APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-mcpu=native>) # what clang calls it on arm
elseif(MANTIS_NATIVE)
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-march=native>
                      $<$<COMPILE_LANGUAGE:CXX>:-mtune=native>)
endif()

# reuse what was compiled before, if ccache is installed. -DCMAKE_CXX_COMPILER_LAUNCHER= turns it off
find_program(MANTIS_CCACHE ccache)
mark_as_advanced(MANTIS_CCACHE)
if(MANTIS_CCACHE AND NOT DEFINED CMAKE_CXX_COMPILER_LAUNCHER)
  message(STATUS "Using ccache: ${MANTIS_CCACHE}")
  # without these it can't cache anything that uses precompiled headers, see its manual
  set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env CCACHE_SLOPPINESS=pch_defines,time_macros ${MANTIS_CCACHE})
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fpch-preprocess>)
  elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:SHELL:-Xclang -fno-pch-timestamp>")
  endif()
endif()

# don't link again just because a shared library that is used was built again, they load the new one anyway. Linking the
# python module takes seconds, and a change to the headers compiles (and links) whatever uses them regardless
set(CMAKE_LINK_DEPENDS_NO_SHARED ON)

# Set the default build type to release
if(NOT CMAKE_BUILD_TYPE OR CMAKE_BUILD_TYPE STREQUAL "")
  set(CMAKE_BUILD_TYPE "Release")
  message(STATUS "Build type not specified: defaulting to release.")
endif()

#####################################################################################
##                                 Dependencies                                    ##
#####################################################################################

if(POLICY CMP0167)
  # Use FindBoost.cmake to find Boost libs on newer cmake versions
  cmake_policy(SET CMP0167 NEW)
endif()

find_package(Threads REQUIRED)
find_package(nlohmann_json REQUIRED)
if(NOT DEFINED SKBUILD) # only used by the executables
  find_package(Boost REQUIRED COMPONENTS program_options)
endif()

if(PYTHON OR DEFINED SKBUILD) # python on request or pip install
  message(STATUS "Compiling with python support")
  find_package(
    Python3
    COMPONENTS Interpreter Development
    REQUIRED)
  set(PYBIND11_FINDPYTHON ON)
  find_package(pybind11 CONFIG REQUIRED)
  message(STATUS "pybind11 found, enabling PyMantis")
  set(PyMantisEnabled TRUE)
endif()

include(GNUInstallDirs)

# there is no ldconfig on macOS, so installed binaries have to know where the library is
if(APPLE)
  list(APPEND CMAKE_INSTALL_RPATH "${CMAKE_INSTALL_FULL_LIBDIR}")
endif()

# supported driver list for perror messaging
set(MANTIS_SUPPORTED_DRIVERS "UHD")

# get all mantis files EXCEPT Driver specific ones
file(GLOB_RECURSE SOURCE_FILES ${CMAKE_CURRENT_SOURCE_DIR}/src/lib/*.cpp)
list(APPEND SOURCE_FILES ${CMAKE_CURRENT_SOURCE_DIR}/src/config.cpp)

# get detail files (barring driver specific)
file(GLOB_RECURSE NO_DRIVER_DETAIL_FILES
     ${CMAKE_CURRENT_SOURCE_DIR}/src/detail/*.cpp)
list(FILTER NO_DRIVER_DETAIL_FILES EXCLUDE REGEX ".*/driver_impl/.*")
list(APPEND SOURCE_FILES ${NO_DRIVER_DETAIL_FILES})

#####################################################################################
##                                  relevant drivers                               ##
#####################################################################################

# uhd
find_package(UHD QUIET) # allow quiet fail when not installed
if(UHD_FOUND)
  message("Compiling with UHD support")
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-DM_UHD=TRUE>) # ifdef uhd flag
  if(APPLE) # homebrew isn't in the default search paths of the compiler
    include_directories(SYSTEM ${UHD_INCLUDE_DIRS})
    list(APPEND MANTIS_DRIVER_LIBS ${UHD_LIBRARIES})
  else()
    list(APPEND MANTIS_DRIVER_LIBS uhd) # update libs var
  endif()
  # shown by --drivers_list. Not the same as the libs, which are full paths on macOS
  list(APPEND MANTIS_ACTIVE_DRIVERS uhd)

  file(GLOB_RECURSE MANTIS_UHD_SOURCE_FILES src/detail/driver_impl/uhd/*.cpp)

  # add include uhd source files
  list(APPEND SOURCE_FILES ${MANTIS_UHD_SOURCE_FILES})
  if(NOT DEFINED SKBUILD)
    install(DIRECTORY
        ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/detail/driver_impl/uhd/
      DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/mantis/detail/driver_impl/uhd
    )# install mantis uhd impl includes
  endif()
else()
  message("Compiling without UHD support")
endif()

# dpdk. It is UHD that uses it, mantis only needs rte_eal for its version
if(MANTIS_DPDK)
  if(NOT UHD_FOUND)
    message(FATAL_ERROR "MANTIS_DPDK requires UHD, which wasn't found")
  endif()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(DPDK REQUIRED libdpdk>=19.11)
  message(STATUS "Compiling with DPDK ${DPDK_VERSION}")

  set(MANTIS_DPDK_LIBS ${DPDK_LINK_LIBRARIES})
  list(FILTER MANTIS_DPDK_LIBS INCLUDE REGEX "rte_eal")
  # its flags include an -march, so keep them away from everything else. Only affects targets of the current directory
  macro(mantis_set_dpdk_flags)
    set_source_files_properties(
      ${PROJECT_SOURCE_DIR}/src/detail/driver_impl/uhd/utilities/dpdk_utils.cpp
      PROPERTIES COMPILE_OPTIONS "${DPDK_CFLAGS}" COMPILE_DEFINITIONS M_DPDK
                 SKIP_PRECOMPILE_HEADERS ON) # they were compiled for another -march
  endmacro()
  mantis_set_dpdk_flags()
endif()

# add the "virtual" driver
file(GLOB_RECURSE MANTIS_VIRTUAL_SOURCE_FILES
     src/detail/driver_impl/virtual/*.cpp) # add include virtual source files
list(APPEND SOURCE_FILES ${MANTIS_VIRTUAL_SOURCE_FILES})

# install virtual msdr includes
if(NOT DEFINED SKBUILD)
  install(
    DIRECTORY
      ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/detail/driver_impl/virtual/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/mantis/detail/driver_impl/virtual/
  )# install mantis virtual impl includes
endif()

# make sure we found at least one driver library
if("${MANTIS_DRIVER_LIBS}" STREQUAL "")
  message(
    WARNING
      "[Warning] No supported drivers found.\nSupported drivers are: "
      "${MANTIS_SUPPORTED_DRIVERS}\nCompiling with virtual functionality only")
endif()

# generate build_info file
configure_file(cmake_templates/build_info.h.in
               ${CMAKE_CURRENT_BINARY_DIR}/include/mantis/build_info.h)

#####################################################################################
##                                   main library                                  ##
#####################################################################################

# main library
if(DEFINED SKBUILD) # need static linking for pip install
  add_library(mantis STATIC ${SOURCE_FILES})
else()
  # compiled once, for both the library and the tests. The latter can't link against it, as most of it is hidden
  add_library(mantis_objects OBJECT ${SOURCE_FILES})
  target_link_libraries(mantis_objects PUBLIC Threads::Threads nlohmann_json::nlohmann_json ${MANTIS_DRIVER_LIBS})
  target_include_directories(mantis_objects PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/include
                                                   ${CMAKE_CURRENT_SOURCE_DIR}/include)

  # big headers that most files use. Precompiled headers are included everywhere, which hides a missing #include: build
  # with -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON to find those, as CI does
  set(MANTIS_PRECOMPILED_HEADERS <algorithm> <chrono> <filesystem> <iostream> <memory> <mutex> <optional> <string>
                                 <thread> <vector> <nlohmann/json.hpp>)
  if(UHD_FOUND)
    list(APPEND MANTIS_PRECOMPILED_HEADERS <uhd/usrp/multi_usrp.hpp>)
  endif()
  target_precompile_headers(mantis_objects PRIVATE ${MANTIS_PRECOMPILED_HEADERS})

  add_library(mantis SHARED $<TARGET_OBJECTS:mantis_objects>)
endif()
add_library(mantis::mantis ALIAS mantis)

# link libs
target_link_libraries(
  mantis PUBLIC Threads::Threads nlohmann_json::nlohmann_json
                ${MANTIS_DRIVER_LIBS}
  PRIVATE ${MANTIS_DPDK_LIBS})

# include dirs. The build dir comes first everywhere, as versions before 0.1.0 generated version.h and build_info.h into
# the source dir. If they are still there, they must not be used
target_include_directories(
  mantis
  PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>
         $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

# the headers are c++20
target_compile_features(mantis PUBLIC cxx_std_20)

# version
# minor versions are not abi compatible before 1.0
set_target_properties(
  mantis PROPERTIES VERSION ${PROJECT_VERSION}
                    SOVERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})

#####################################################################################
##                                   PyMantis                                      ##
#####################################################################################

if(PyMantisEnabled)
  pybind11_add_module(mantis_python python/pymantis.cpp)
  target_link_libraries(mantis_python PRIVATE mantis)
  set_target_properties(mantis_python PROPERTIES OUTPUT_NAME mantis)
  if(DEFINED SKBUILD)
    set_target_properties(mantis_python PROPERTIES INSTALL_RPATH "$<IF:$<PLATFORM_ID:Darwin>,@loader_path,$ORIGIN>")

    install(TARGETS mantis_python DESTINATION mantis)

    install(
      DIRECTORY python/stubs/mantis/
      DESTINATION mantis
      FILES_MATCHING
      PATTERN "*.pyi")

    install(FILES python/__init__.py python/py.typed DESTINATION mantis)

    return() # no need to continue cpp install on pip build
  else()
    install(TARGETS mantis_python DESTINATION "${Python3_SITEARCH}/mantis")

    install(
      DIRECTORY python/stubs/mantis/
      DESTINATION "${Python3_SITEARCH}/mantis"
      FILES_MATCHING
      PATTERN "*.pyi")

    install(FILES python/__init__.py python/py.typed
            DESTINATION "${Python3_SITEARCH}/mantis")
  endif()
endif()

#####################################################################################
##                               library installation                              ##
#####################################################################################

# additional mantis files
set(OTHER_MANTIS_INCLUDES "")
list(APPEND OTHER_MANTIS_INCLUDES
     ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/mantis.h
     ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/config.h)

# install include dir
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/lib
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/mantis)

# install detail
install(
  DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/detail/
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/mantis/detail
  PATTERN "driver_impl" EXCLUDE)

install(
  FILES ${CMAKE_CURRENT_BINARY_DIR}/include/mantis/version.h
        ${CMAKE_CURRENT_BINARY_DIR}/include/mantis/build_info.h
        ${OTHER_MANTIS_INCLUDES} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/mantis)

install(
  TARGETS mantis
  EXPORT MantisTargets
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  INCLUDES
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(
  EXPORT MantisTargets
  FILE MantisTargets.cmake
  NAMESPACE mantis::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mantis)

#####################################################################################
##                                   executable                                    ##
#####################################################################################

# mantis
add_executable(mantis_bin ${CMAKE_CURRENT_SOURCE_DIR}/src/mantis.cpp)

target_link_libraries(mantis_bin PRIVATE mantis Boost::program_options)
set_target_properties(mantis_bin PROPERTIES OUTPUT_NAME mantis)

install(TARGETS mantis_bin DESTINATION ${CMAKE_INSTALL_BINDIR})


# scripts for setting up dpdk. mantis-tui runs them, and falls back to those of the source if it wasn't installed
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  install(PROGRAMS scripts/install_dpdk.sh scripts/configure_dpdk.sh DESTINATION ${CMAKE_INSTALL_DATADIR}/mantis)
endif()
macro(mantis_set_script_dirs) # only affects targets of the current directory
  set_source_files_properties(
    ${PROJECT_SOURCE_DIR}/tui/dpdk.cpp
    PROPERTIES
      COMPILE_DEFINITIONS
      "MANTIS_INSTALLED_SCRIPTS=\"${CMAKE_INSTALL_FULL_DATADIR}/mantis\";MANTIS_SOURCE_SCRIPTS=\"${PROJECT_SOURCE_DIR}/scripts\"")
endmacro()

# what mantis-tui and mantis-app have in common: streaming, and missions. Doesn't depend on any ui, used by the tests as well
if(MANTIS_TUI OR MANTIS_APP OR MANTIS_TESTS)
  add_library(mantis_engine OBJECT engine/files.cpp engine/missions.cpp engine/stream.cpp)
  target_link_libraries(mantis_engine PUBLIC Threads::Threads nlohmann_json::nlohmann_json ${MANTIS_DRIVER_LIBS})
  target_include_directories(mantis_engine PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/include
                                                   ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_precompile_headers(mantis_engine REUSE_FROM mantis_objects)
endif()

# the parts of mantis-tui that don't depend on its ui, used by the tests as well
if(MANTIS_TUI OR MANTIS_TESTS)
  add_library(mantis_tui_core OBJECT tui/dpdk.cpp tui/settings.cpp)
  target_link_libraries(mantis_tui_core PUBLIC Threads::Threads nlohmann_json::nlohmann_json ${MANTIS_DRIVER_LIBS})
  target_include_directories(mantis_tui_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/include
                                                     ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_precompile_headers(mantis_tui_core REUSE_FROM mantis_objects)
  mantis_set_script_dirs()
endif()

# mantis-tui
if(MANTIS_TUI)
  add_subdirectory(tui)
endif()

# mantis-app
if(MANTIS_APP)
  add_subdirectory(app)
endif()


#####################################################################################
##                                   examples                                      ##
#####################################################################################

if(COMPILE_EXAMPLES)
  set(EXAMPLES "")
  
  add_executable(cw_tx ${CMAKE_CURRENT_SOURCE_DIR}/examples/cpp/cw_tx.cpp)
  list(APPEND EXAMPLES cw_tx)
  target_link_libraries(cw_tx PRIVATE mantis Boost::program_options)
  
  add_executable(find_devices ${CMAKE_CURRENT_SOURCE_DIR}/examples/cpp/find_devices.cpp)
  list(APPEND EXAMPLES find_devices) 
  target_link_libraries(find_devices PRIVATE mantis Boost::program_options)
  
  add_executable(rx_to_file ${CMAKE_CURRENT_SOURCE_DIR}/examples/cpp/rx_to_file.cpp)
  list(APPEND EXAMPLES rx_to_file) 
  target_link_libraries(rx_to_file PRIVATE mantis Boost::program_options)
 
  add_executable(tx_from_file ${CMAKE_CURRENT_SOURCE_DIR}/examples/cpp/tx_from_file.cpp) 
  list(APPEND EXAMPLES tx_from_file)
  target_link_libraries(tx_from_file PRIVATE mantis Boost::program_options)

  add_executable(multi_channel_check ${CMAKE_CURRENT_SOURCE_DIR}/examples/cpp/multi_channel_check.cpp)
  list(APPEND EXAMPLES multi_channel_check)
  target_link_libraries(multi_channel_check PRIVATE mantis Boost::program_options)

  add_executable(pipe_simple ${CMAKE_CURRENT_SOURCE_DIR}/examples/cpp/pipe_simple.cpp)
  list(APPEND EXAMPLES pipe_simple)
  target_link_libraries(pipe_simple PRIVATE mantis)

  add_executable(pipe_scheduled ${CMAKE_CURRENT_SOURCE_DIR}/examples/cpp/pipe_scheduled.cpp)
  list(APPEND EXAMPLES pipe_scheduled)
  target_link_libraries(pipe_scheduled PRIVATE mantis)
  
endif()


#####################################################################################
##                                   tests                                         ##
#####################################################################################

if(MANTIS_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

#####################################################################################
##                MantisConfig.cmake and MantisConfigVersion.cmake                 ##
#####################################################################################

# mantis config
include(CMakePackageConfigHelpers)
configure_package_config_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/cmake_templates/MantisConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/cmake/MantisConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mantis)

# version config
write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/cmake/MantisConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMinorVersion)

#####################################################################################
##                               .cmake installations                              ##
#####################################################################################

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cmake/MantisConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/cmake/MantisConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mantis)

# install config json, without overwriting the one the user may have edited
install(
  CODE "
  set(MANTIS_CONFIG_DIR \"\$ENV{DESTDIR}$ENV{HOME}/.config/mantis\")
  if(EXISTS \"\${MANTIS_CONFIG_DIR}/mantis-config.json\")
    message(STATUS \"Keeping existing: \${MANTIS_CONFIG_DIR}/mantis-config.json\")
  else()
    message(STATUS \"Installing: \${MANTIS_CONFIG_DIR}/mantis-config.json\")
    file(COPY \"${PROJECT_SOURCE_DIR}/mantis-config.json\" DESTINATION \"\${MANTIS_CONFIG_DIR}\")
  endif()")

install(CODE "message(\"Mantis v${PROJECT_VERSION} successfully installed.\")")
if(NOT APPLE)
  install(CODE "message(\"Please run 'sudo ldconfig' to update the library cache.\")")
endif()
