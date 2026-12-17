cmake_minimum_required(VERSION 3.20)

project(OTCartesianMesh LANGUAGES CXX)

include("$ENV{OT_CMAKE_DIR}/OTProject.cmake")

ot_initialize_lib(OTCartesianMesh OT_CARTESIAN_MESH_ROOT_PATH)
ot_add_compile_options(OTCartesianMesh NO_SDL)
ot_disable_warnings(OTCartesianMesh 4828)
ot_add_compile_definitions(OTCartesianMesh
    _SILENCE_ALL_CXX17_DEPRECATION_WARNINGS
    _SILENCE_TR1_NAMESPACE_DEPRECATION_WARNING
)

ot_add_dependency(OTCartesianMesh
    OTSystem
    OTCore
    OTGui
    OTCommunication
    OTModelEntities
    OTDataStorage
    RJSON
    MONGO_CXX
    MONGO_C
)

ot_finalize_lib(OTCartesianMesh)
ot_add_test(OTCartesianMesh)
