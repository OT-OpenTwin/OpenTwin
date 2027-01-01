cmake_minimum_required(VERSION 3.20)
project(TetMeshService_tests LANGUAGES CXX)

include("$ENV{OT_CMAKE_DIR}/OTProject.cmake")

ot_initialize_test(TetMeshService_tests TetMeshService)

# Test the SDK used for linking even when Deployment still holds an older Gmsh.
if(WIN32)
    set_tests_properties(TetMeshService_tests PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${GMSH_LIBPATH_PATH}")
endif()