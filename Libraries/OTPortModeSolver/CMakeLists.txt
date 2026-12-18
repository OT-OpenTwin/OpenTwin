cmake_minimum_required(VERSION 3.20)

project(OTPortModeSolver LANGUAGES CXX)

include("$ENV{OT_CMAKE_DIR}/OTProject.cmake")

ot_initialize_lib(OTPortModeSolver OT_PORT_MODE_SOLVER_ROOT_PATH)
ot_add_compile_options(OTPortModeSolver NO_SDL)
ot_disable_warnings(OTPortModeSolver 4828)
ot_add_compile_definitions(OTPortModeSolver
    _SILENCE_ALL_CXX17_DEPRECATION_WARNINGS
    _SILENCE_TR1_NAMESPACE_DEPRECATION_WARNING
)

ot_add_dependency(OTPortModeSolver
    OTSystem
    OTCore
    OTGui
    OTCommunication
    OTModelEntities
    OTCartesianMesh
    OTDataStorage
    RJSON
    MONGO_CXX
    MONGO_C
)

# Reuse the header-only Eigen distribution from the configured Gmsh source tree.
find_path(OT_PORT_EIGEN_DIR Eigen/SparseLU PATHS "${GMSH_INC_PATH}/../contrib/eigen" NO_DEFAULT_PATH REQUIRED)
target_include_directories(OTPortModeSolver_core SYSTEM PRIVATE "${OT_PORT_EIGEN_DIR}")
if(MSVC)
    target_compile_options(OTPortModeSolver_core PRIVATE /bigobj)
endif()

ot_finalize_lib(OTPortModeSolver)
ot_add_test(OTPortModeSolver)
