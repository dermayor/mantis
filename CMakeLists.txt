cmake_minimum_required(VERSION 3.18 FATAL_ERROR)

# Parsing git tag
execute_process(
    COMMAND git describe --tags --abbrev=0
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    RESULT_VARIABLE GIT_TAG_RESULT
    OUTPUT_VARIABLE GIT_TAG
    ERROR_QUIET
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

# Default fallback
set(GIT_TAG_CLEAN "0.0.0")
if (GIT_TAG_RESULT EQUAL 0 AND NOT GIT_TAG STREQUAL "")
    # Extract only Major.Minor.Patch from anything like v1.2.3-rc4
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" GIT_TAG_CLEAN "${GIT_TAG}")
    string(REGEX REPLACE "^(v|V)" "" GIT_TAG_FOR_APT "${GIT_TAG}")
endif()

# declare project
project(mantis VERSION ${GIT_TAG_CLEAN})

# CXX standard
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_COMPILE_WARNING_AS_ERROR ON)

#####################################################################################
##                                 Compiler Flags                                  ##
#####################################################################################
# add warnings as errors and all warnings
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Werror>
        $<$<COMPILE_LANGUAGE:CXX>:-Wall>)

# compile as hidden for linking
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fvisibility=hidden>)

# compile with position independent code
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fPIC>)

# Set build optimisation options for the native arch
add_compile_options(
        $<$<COMPILE_LANGUAGE:CXX>:-march=native>
        $<$<COMPILE_LANGUAGE:CXX>:-mtune=native>)

# Set the default build type to release
if (NOT CMAKE_BUILD_TYPE OR CMAKE_BUILD_TYPE STREQUAL "")
    set(CMAKE_BUILD_TYPE "Release")
    message(STATUS "Build type not specified: defaulting to release.")
endif ()

#####################################################################################
##                                 Dependencies                                    ##
#####################################################################################
find_package(Threads REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(Boost REQUIRED COMPONENTS program_options)

# If PyMantis depends are found, PyMantis will be enabled by default
set(MANTIS_BUILD_PYTHON OFF)

find_package(Python3 COMPONENTS Interpreter Development QUIET)
find_package(pybind11 CONFIG QUIET)
if (pybind11_FOUND AND Python3_FOUND)
    set(MANTIS_BUILD_PYTHON ON)
endif()

if(MANTIS_BUILD_PYTHON)
    set(PYBIND11_FINDPYTHON ON)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-D__pymantis=TRUE>)
else()
    message(STATUS "MANTIS_BUILD_PYTHON=OFF detected, skipping PyMantis setup")
endif()

# supported driver list for messaging
set(MANTIS_SUPPORTED_DRIVERS "UHD")

# get all mantis files EXCEPT Driver specific ones
FILE(GLOB_RECURSE SOURCE_FILES ${CMAKE_CURRENT_SOURCE_DIR}/src/lib/*.cpp)
list(APPEND SOURCE_FILES ${CMAKE_CURRENT_SOURCE_DIR}/src/config.cpp)

#####################################################################################
##                                  relevant drivers                               ##
#####################################################################################

# uhd
find_package(UHD)
if (UHD_FOUND)
    message("Compiling with UHD support")
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-D__uhd=TRUE>)
    list(APPEND MANTIS_DRIVER_LIBS uhd)

    FILE(GLOB_RECURSE MANTIS_UHD_SOURCE_FILES src/driver_impl/uhd/*.cpp)
    list(APPEND SOURCE_FILES ${MANTIS_UHD_SOURCE_FILES})
    if(NOT DEFINED SKBUILD)
        install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/driver_impl/uhd DESTINATION include/mantis/driver_impl/)
    endif()
else ()
    message("Compiling without UHD support")
endif ()

# add the "virtual" driver
FILE(GLOB_RECURSE MANTIS_VIRTUAL_SOURCE_FILES src/driver_impl/virtual/*.cpp)
list(APPEND SOURCE_FILES ${MANTIS_VIRTUAL_SOURCE_FILES})

# install virtual msdr includes
if(NOT DEFINED SKBUILD)
    install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/driver_impl/virtual DESTINATION include/mantis/driver_impl/)
endif()

# make sure we found at least one driver library
if ("${MANTIS_DRIVER_LIBS}" STREQUAL "")
    message(WARNING "[Warning] No supported drivers found.\nSupported drivers are: ${MANTIS_SUPPORTED_DRIVERS}\nCompiling with virtual functionality only")
endif ()

#####################################################################################
##                                   main library                                  ##
#####################################################################################

# main library
if(DEFINED SKBUILD)
    add_library(mantis STATIC ${SOURCE_FILES})
else()
    add_library(mantis SHARED ${SOURCE_FILES})
endif()

# link libs
target_link_libraries(mantis PUBLIC Threads::Threads nlohmann_json::nlohmann_json Boost::program_options ${MANTIS_DRIVER_LIBS})

# include dirs
target_include_directories(mantis PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

# version
set_target_properties(mantis PROPERTIES VERSION ${PROJECT_VERSION})

# generate version config
configure_file(cmake_templates/version.h.in ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/version.h)
configure_file(cmake_templates/pyproject.toml.in ${CMAKE_CURRENT_SOURCE_DIR}/pyproject.toml)

#####################################################################################
##                                   PyMantis                                      ##
#####################################################################################

if(MANTIS_BUILD_PYTHON)
    pybind11_add_module(mantis_python python/pymantis.cpp)
    target_link_libraries(mantis_python PRIVATE mantis)
    set_target_properties(mantis_python PROPERTIES OUTPUT_NAME mantis)
    if(DEFINED SKBUILD)
        set_target_properties(mantis_python PROPERTIES INSTALL_RPATH "$ORIGIN")
        install(TARGETS mantis_python DESTINATION mantis)
        install(DIRECTORY python/stubs/mantis/ DESTINATION mantis FILES_MATCHING PATTERN "*.pyi")
        install(FILES python/__init__.py python/py.typed DESTINATION mantis)
        return()
    else()
        install(TARGETS mantis_python DESTINATION "${Python3_SITEARCH}/mantis")
        install(DIRECTORY python/stubs/mantis/ DESTINATION "${Python3_SITEARCH}/mantis" FILES_MATCHING PATTERN "*.pyi")
        install(FILES python/__init__.py python/py.typed DESTINATION "${Python3_SITEARCH}/mantis")
    endif()
endif()

#####################################################################################
##                               library installation                              ##
#####################################################################################

# additional mantis files
file(GLOB OTHER_MANTIS_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/*.h ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/*.hpp)

include(GNUInstallDirs)

# install include dir
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/mantis/lib DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/mantis)

install(FILES ${OTHER_MANTIS_INCLUDES} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/mantis)

install(TARGETS mantis
        EXPORT MantisTargets
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(EXPORT MantisTargets
        FILE MantisTargets.cmake
        NAMESPACE mantis::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mantis
)

#####################################################################################
##                                   executables                                   ##
#####################################################################################

# single mantis binary with all capabilities
add_executable(mantis-cli ${CMAKE_CURRENT_SOURCE_DIR}/src/mantis.cpp)
target_link_libraries(mantis-cli PRIVATE mantis)
set_target_properties(mantis-cli PROPERTIES OUTPUT_NAME mantis-cli)

install(TARGETS mantis-cli DESTINATION ${CMAKE_INSTALL_BINDIR})

#####################################################################################
##                           MantisConfig.cmake                                    ##
#####################################################################################

include(CMakePackageConfigHelpers)
configure_package_config_file(${CMAKE_CURRENT_SOURCE_DIR}/cmake/MantisConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/MantisConfig.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mantis)

#####################################################################################
##                                   Testing                                       ##
#####################################################################################

option(MANTIS_BUILD_TESTS "Build mantis tests" ON)

if(MANTIS_BUILD_TESTS)
    find_package(GTest REQUIRED)

    file(GLOB_RECURSE GTEST_SOURCES
            "${CMAKE_CURRENT_SOURCE_DIR}/*_util.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/*_tests.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/*_tests.cc"
            "${CMAKE_CURRENT_SOURCE_DIR}/main_gtest.cpp")

    add_executable(mantis-gtest ${GTEST_SOURCES})
    target_include_directories(mantis-gtest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/")
    target_link_libraries(mantis-gtest PRIVATE mantis GTest::gtest)
    include(GoogleTest)
    gtest_discover_tests(mantis-gtest
            PROPERTIES LABELS "Mantis"
    )
endif()

#####################################################################################
##                               .cmake installations                              ##
#####################################################################################
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/MantisConfig.cmake DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mantis)

# install config json
install(FILES ${PROJECT_SOURCE_DIR}/mantis-config.json DESTINATION ${CMAKE_INSTALL_DATADIR}/mantis)

install(CODE "message(\"Mantis v${PROJECT_VERSION} successfully installed.\nPlease run 'sudo ldconfig' to update the library cache.\")")

# CPACK
set(CPACK_GENERATOR "DEB")

set(CPACK_PACKAGE_NAME "mantis")
set(CPACK_PACKAGE_VERSION "${GIT_TAG_FOR_APT}")
set(CPACK_PACKAGE_DESCRIPTION "SDR Driver Abstraction Library")

set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Kernels Team")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libboost-program-options-dev, libuhd4.6.0t64, nlohmann-json3-dev, python3-pybind11")

set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)

include(CPack)