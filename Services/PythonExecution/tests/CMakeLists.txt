cmake_minimum_required(VERSION 3.20)
project(PythonExecution_tests LANGUAGES CXX)

include("$ENV{OT_CMAKE_DIR}/OTProject.cmake")

ot_initialize_test(PythonExecution_tests PythonExecution)

if(MSVC)
    set(pythonExecutionDllDirectories "$ENV{OT_PYTHON_BIN}/Release;$ENV{OT_ALL_DLLR}")
    list(REVERSE pythonExecutionDllDirectories)
    foreach(dllDirectory IN LISTS pythonExecutionDllDirectories)
        if(NOT dllDirectory STREQUAL "")
            set_property(TEST PythonExecution_tests APPEND PROPERTY ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:${dllDirectory}")
        endif()
    endforeach()
endif()
