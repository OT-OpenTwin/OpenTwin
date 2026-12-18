cmake_minimum_required(VERSION 3.20)
project(OpenEMSService_tests LANGUAGES CXX)

include("$ENV{OT_CMAKE_DIR}/OTProject.cmake")

ot_initialize_test(OpenEMSService_tests OpenEMSService)

# Only the integration tests read the generated fields with the frontend's VTK reader.
_ot_apply_all_deps(OpenEMSService_tests OpenEMSService_tests "VTK")
