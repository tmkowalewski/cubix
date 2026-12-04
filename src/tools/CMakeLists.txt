# =============================================================================
# ---------------------------- Globals definitions ----------------------------
# =============================================================================
# Modern CMake for module of Cubix
# [J. Dudouet]
#

# Here is the project name
project (CubixTools LANGUAGES CXX)
#
print(STATUS " -> ${PROJECT_NAME}")

# =============================================================================
# ----------------------------- Files definitions -----------------------------
# =============================================================================

file(GLOB sources ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
file(GLOB headers ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
list(REMOVE_ITEM headers ${CMAKE_CURRENT_SOURCE_DIR}/LinkDef.h)

include(GenerateROOTLibrary)
set(TOOLS_ROOT_DEPS ROOT::Hist ROOT::Gpad ROOT::Gui)
if(HAS_MATHMORE)
    list(APPEND TOOLS_ROOT_DEPS ROOT::MathMore)
endif()
if(HAS_ROOSTATS)
    # Bayesian fits (CXBayesianFitter)
    list(APPEND TOOLS_ROOT_DEPS ROOT::RooStats ROOT::RooFit ROOT::RooFitCore)
endif()
GENERATE_ROOT_DICTIONARY(${PROJECT_NAME} LINKDEF LinkDef.h HEADERS ${headers} SOURCES ${sources} DEPENDENCIES cubix::CubixCore ${TOOLS_ROOT_DEPS} tkn::tkphysics)

add_library(cubix::${PROJECT_NAME} ALIAS ${PROJECT_NAME})

# JSON (header only, used by the analysis suites): system nlohmann_json, or the copy shipped with tkn-lib
find_package(nlohmann_json 3 QUIET)
if(nlohmann_json_FOUND)
    get_target_property(NLOHMANN_JSON_INCLUDES nlohmann_json::nlohmann_json INTERFACE_INCLUDE_DIRECTORIES)
    target_include_directories(${PROJECT_NAME} PRIVATE ${NLOHMANN_JSON_INCLUDES})
    print("    ...Using nlohmann_json ${nlohmann_json_VERSION}")
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../../tkn-lib/src/builder/json.hpp)
    target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../tkn-lib/src/builder)
    target_compile_definitions(${PROJECT_NAME} PRIVATE CX_JSON_FROM_TKN)
    print("    ...Using the nlohmann json header of tkn-lib")
else()
    message(FATAL_ERROR "nlohmann json not found: install nlohmann-json or check out the tkn-lib submodule")
endif()

# directories for includes
target_include_directories( ${PROJECT_NAME}
    PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include>
)

# define public headers to be installed
set_target_properties(${PROJECT_NAME} PROPERTIES
    OUTPUT_NAME   ${PROJECT_NAME}
    PUBLIC_HEADER "${headers}"
    CXX_EXTENSIONS OFF
    BUILD_WITH_INSTALL_NAME_DIR 1
    BUILD_WITH_INSTALL_RPATH 1
    INSTALL_NAME_DIR "@rpath"
    )

target_compile_features(${PROJECT_NAME}
    PUBLIC cxx_constexpr
    PUBLIC cxx_std_11
    )

# =============================================================================
# -------------------------- Install local targets ----------------------------
# =============================================================================

install(TARGETS ${PROJECT_NAME}
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
    RUNTIME DESTINATION bin
    INCLUDES DESTINATION include
    PUBLIC_HEADER DESTINATION include
    )
