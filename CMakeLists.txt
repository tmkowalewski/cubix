
# =============================================================================
# ---------------------------- Globals definitions ----------------------------
# =============================================================================
# [J. Dudouet]

# Effective cmake required
cmake_minimum_required(VERSION 3.10 FATAL_ERROR)

project(cubix
        DESCRIPTION  "ROOT based utility for gamma-ray spectroscopy analysis"
        LANGUAGES CXX
        )

# =============================================================================
# ---------------------------- Define color codes -----------------------------
# =============================================================================

if(NOT WIN32)
    string(ASCII 27 Esc)
    set(ColourReset "${Esc}[m")
    set(Red         "${Esc}[31m")
    set(Green       "${Esc}[32m")
    set(Blue        "${Esc}[34m")
    set(Yellow      "${Esc}[33m")
endif()

function(print)
    list(GET ARGV 0 MessageType)
    if(MessageType STREQUAL ERROR)
        list(REMOVE_AT ARGV 0)
        message("${Red}${ARGV}${ColourReset}")
    elseif(MessageType STREQUAL WARNING)
        list(REMOVE_AT ARGV 0)
        message("${Yellow}WARNING: ${ARGV}${ColourReset}")
    elseif(MessageType STREQUAL NOTICE)
        list(REMOVE_AT ARGV 0)
        message("${Blue}${ARGV}${ColourReset}")
    elseif(MessageType STREQUAL STATUS)
        list(REMOVE_AT ARGV 0)
        message("${Green}${ARGV}${ColourReset}")
    else()
        message("${ARGV}")
    endif()
endfunction()

# ==================================================================
# ---------------------- Define Cubix version ----------------------
# ==================================================================

set(Cubix_VERSION_MAJOR "1")
set(Cubix_VERSION_MINOR "4")
set(Cubix_VERSION "${Cubix_VERSION_MAJOR}.${Cubix_VERSION_MINOR}")

print(NOTICE "Cubix version: ${Cubix_VERSION}")

# ==================================================================
# -------------------- Compilation options -------------------------
# ==================================================================

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fpic")
print(NOTICE "Cubix compiled with c++11 standards")
set(configstd ${CMAKE_CXX${CMAKE_CXX_STANDARD}_STANDARD_COMPILE_OPTION})

# ==================================================================
# ------------------------- Build options --------------------------
# ==================================================================

include(GNUInstallDirs)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release")
endif()

option(BUILTIN_TKN    "build tkn in Cubix"                      OFF)

if(${CMAKE_BUILD_TYPE} STREQUAL "Debug")
    print(WARNING "Cubix compiled in ${CMAKE_BUILD_TYPE} mode !")
else()
    print(STATUS "Cubix compiled in ${CMAKE_BUILD_TYPE} mode !")
endif()

# ==================================================================
# ------------------------- Find ROOT ------------------------------
# ==================================================================

unset(HAS_ROOT_CONFIG CACHE)
EXECUTE_PROCESS(COMMAND which root-config OUTPUT_VARIABLE HAS_ROOT_CONFIG OUTPUT_STRIP_TRAILING_WHITESPACE)

if(NOT HAS_ROOT_CONFIG)
    message(FATAL_ERROR "root-config not found, make sure root is loaded in your environment")
endif()

# Workaround: some ROOT builds with io_uring support (e.g. Arch's root 6.42) export ROOT::RIO with a link
# dependency on uring::uring, but ROOTConfig.cmake never defines that target -> configure fails.
# Define it here (before any find_package(ROOT), tkn-lib included) when nobody else did.
if(NOT TARGET uring::uring)
    find_library(URING_LIBRARY NAMES uring)
    if(URING_LIBRARY)
        add_library(uring::uring UNKNOWN IMPORTED)
        set_target_properties(uring::uring PROPERTIES IMPORTED_LOCATION "${URING_LIBRARY}")
    else()
        add_library(uring::uring INTERFACE IMPORTED)
    endif()
endif()

find_package(ROOT 6.20 CONFIG REQUIRED)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_INSTALL_PREFIX}/lib)

include("${ROOT_USE_FILE}")
MESSAGE(STATUS "ROOT Found in $ENV{ROOTSYS}")
MESSAGE(STATUS "ROOT Version: ${ROOT_VERSION} ")

INCLUDE_DIRECTORIES( ${ROOT_INCLUDE_DIR} )
LINK_DIRECTORIES( ${ROOT_LIBRARY_DIR} )

unset(HAS_MATHMORE CACHE)
EXECUTE_PROCESS(COMMAND root-config --has-mathmore OUTPUT_VARIABLE HAS_MATHMORE OUTPUT_STRIP_TRAILING_WHITESPACE)

if(${HAS_MATHMORE})
    MESSAGE(STATUS "mathmore lib has been found")
    SET(HAS_MATHMORE On)
else ()
    print(WARNING "Cubix compiled without mathmore, angular correlations tool will not be available !")
    SET(HAS_MATHMORE OFF)
endif()

unset(HAS_ROOSTATS CACHE)
EXECUTE_PROCESS(COMMAND root-config --has-roofit OUTPUT_VARIABLE HAS_ROOFIT OUTPUT_STRIP_TRAILING_WHITESPACE)
if(${HAS_ROOFIT} STREQUAL "yes" AND TARGET ROOT::RooStats)
    MESSAGE(STATUS "RooStats has been found: Bayesian fits available")
    SET(HAS_ROOSTATS On)
else()
    print(WARNING "Cubix compiled without RooStats, Bayesian fits will not be available !")
    SET(HAS_ROOSTATS OFF)
endif()

unset(HAS_COCOA CACHE)
execute_process(COMMAND root-config --has-cocoa OUTPUT_VARIABLE HAS_COCOA OUTPUT_STRIP_TRAILING_WHITESPACE)

if(${HAS_COCOA})
    MESSAGE(STATUS "Mac graphics system Cocoa is used")
    SET(USE_COCOA On)
else()
    print(STATUS "Standard X11 unix graphics system is used")
    SET(USE_COCOA OFF)
endif()


# ==================================================================
# -------------------------- Link TkN ------------------------------
# ==================================================================

if(BUILTIN_TKN)

    find_package(Git REQUIRED)

    set(dir tkn-lib)

    if(NOT EXISTS ${dir}/CMakeLists.txt)
      execute_process(COMMAND ${GIT_EXECUTABLE} submodule update --init --recursive -- ${dir}
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    endif()

    if(TKN_BRANCH)
        print(WARNING "Using the TkN branch: ${TKN_BRANCH}")
        execute_process(COMMAND ${GIT_EXECUTABLE} checkout ${TKN_BRANCH}
          WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}/${dir})
    endif()

    SET(DB_DOWNLOAD ON CACHE BOOL "Download the TkN database at install")
    add_subdirectory(${dir})
    include_directories(${dir})
    include_directories(${CMAKE_CURRENT_BINARY_DIR}/tkn-lib)
    include_directories(${dir}/src/sqlite3)
    include_directories(${dir}/src/base)
    include_directories(${dir}/src/db)
    include_directories(${dir}/src/physics)

    include(${CMAKE_CURRENT_BINARY_DIR}/tkn-lib/TkNConfigVersion.cmake)
    set(TkNMinimal 1.2)
    if(PACKAGE_VERSION VERSION_GREATER_EQUAL ${TkNMinimal})
    else()
        print(ERROR "TkN version: ${PACKAGE_VERSION}")
        message(FATAL_ERROR "TkN version 1.2 is required")
    endif()
else()
    print(NOTICE "Looking for TkN:")
    find_package(tksqlite3 REQUIRED)
    find_package(TkN ${TkNMinimal} REQUIRED)
    include_directories(${TKN_INCLUDE_DIR})
endif()

list(APPEND EXTRA_EXTERNAL_LIBRARIES tkn::tkphysics)

# ==================================================================
# -------------------- cubix_config.h definition -------------------
# ==================================================================

# OS type required
if ( UNIX )
    set(CMAKE_OS_TYPE 1)
endif()
if ( WIN32 )
    set(CMAKE_OS_TYPE 2)
endif()
if ( APPLE )
    set(CMAKE_OS_TYPE 3)
endif()

# built the congiguration file
configure_file (
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cubix_config.h.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/cubix_config.h"
    )

# to include cubix_config.h
include_directories(${CMAKE_CURRENT_BINARY_DIR})

# ==================================================================
# ------------------- thiscubix definition -------------------------
# ==================================================================

set( CX_LIB_DIR ${CMAKE_INSTALL_PREFIX}/lib )
set( CX_BIN_DIR ${CMAKE_INSTALL_PREFIX}/bin )
set( CX_INCLUDE_DIR ${CMAKE_INSTALL_PREFIX}/include )
set( CX_INSTALL_DIR ${CMAKE_INSTALL_PREFIX} )
set( TKN_SYS_DIR ${TKN_INSTALL_DIR} )
if(BUILTIN_TKN)
    set( TKN_SYS_DIR ${CX_INSTALL_DIR} )
endif()

configure_file (
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/scripts/thiscubix.sh.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/thiscubix.sh"
    @ONLY
    )
configure_file (
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/scripts/thiscubix.zsh.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/thiscubix.zsh"
    @ONLY
    )
configure_file (
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/scripts/thiscubix.csh.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/thiscubix.csh"
    @ONLY
    )
configure_file (
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/scripts/cubix-config.in"
    "${CMAKE_CURRENT_BINARY_DIR}/cubix-config"
    @ONLY
    )

# ==================================================================
# --------------------- Define Cubix files -------------------------
# ==================================================================

# set the module path
set(CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)

# FIX Warning with rpath on macosx
if(APPLE)
    set(CMAKE_MACOSX_RPATH 1)
    SET(CMAKE_INSTALL_RPATH "${CMAKE_INSTALL_PREFIX}/lib")
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
endif()

print(NOTICE "Loading libraries")

add_subdirectory (src/core)
include_directories (src/core)

add_subdirectory (src/tools)
include_directories (src/tools)

add_subdirectory (src/radware_interface)
include_directories (src/radware_interface)

add_subdirectory (src/gui)
include_directories (src/gui)

file(GLOB icons ${CMAKE_CURRENT_SOURCE_DIR}/icons/*)
file(GLOB confs ${CMAKE_CURRENT_SOURCE_DIR}/conf/*)
file(GLOB databases ${CMAKE_CURRENT_SOURCE_DIR}/databases)

### ==================================================================
### ------------------- Compile Cubix Program  -----------------------
### ==================================================================

print(NOTICE "Building Cubix executable")

set (user_programs cubix CubeBuilder trans-prob-calc)

foreach( prog ${user_programs} )
    print(STATUS " -> ${prog}")
    add_executable(${prog} ${CMAKE_CURRENT_SOURCE_DIR}/exec/${prog}.cpp)
    target_link_libraries(${prog} ${EXTRA_EXTERNAL_LIBRARIES} ROOT::Rint cubix::CubixGui)
    install(TARGETS ${prog} RUNTIME DESTINATION bin)
endforeach()

### ==================================================================
### ------------------------ Install Targets -------------------------
### ==================================================================

print(NOTICE "Cubix Configuration")

install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/thiscubix.sh DESTINATION bin)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/thiscubix.zsh DESTINATION bin)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/thiscubix.csh DESTINATION bin)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/cubix-config DESTINATION bin)
install(PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/cmake/scripts/cubix-autocompletion.sh DESTINATION bin)
install(PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/cmake/scripts/cubix-autocompletion.zsh DESTINATION bin)

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cubix_config.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(FILES ${icons} DESTINATION icons COMPONENT icons)
install(FILES ${confs} DESTINATION conf COMPONENT conf)
install(DIRECTORY ${databases} DESTINATION ${CMAKE_INSTALL_PREFIX})
