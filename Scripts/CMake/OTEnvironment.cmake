# License:
# Copyright 2026 by OpenTwin
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

include_guard(GLOBAL)

# Centralized environment parsing for OpenTwin subprojects
# Purpose:
#   - Used by OTProject.cmake to help parse include and link setup
#   - Read environment variables set by Scripts/SetupEnvironment.py
#   - Expose parsed values as regular CMake variables
#
# Notes:
#   - Helpers that use ENV{...} expect environment variable names, not CMake variable names.
#   - Variables ending in _PATH are normal CMake variables already parsed from the environment.
#   - Project-specific target wiring should remain in the consuming CMakeLists.txt.

# ============================================================
# helpers
# ============================================================

# ot_get_env_path(<out-var> <env-name>)
#
# Reads environment variable <env-name>, removes surrounding quote characters,
# converts the value to CMake path format, and stores the result in <out-var>
# in the caller scope.
#
# Use for environment variables that represent a single filesystem path.
#
# Example:
#   ot_get_env_path(OT_SYSTEM_ROOT_PATH OT_SYSTEM_ROOT)
function(ot_get_env_path OUT_VAR ENV_NAME)
    if(DEFINED ENV{${ENV_NAME}} AND NOT "$ENV{${ENV_NAME}}" STREQUAL "")
        set(_val "$ENV{${ENV_NAME}}")
        string(REPLACE "\"" "" _val "${_val}")
        file(TO_CMAKE_PATH "${_val}" _val)
        set(${OUT_VAR} "${_val}" PARENT_SCOPE)
    else()
        set(${OUT_VAR} "" PARENT_SCOPE)
    endif()
endfunction()

# ot_get_env_string(<out-var> <env-name>)
#
# Reads environment variable <env-name> as a plain string, removes quote
# characters, and stores the result in <out-var> in the caller scope.
#
# Use for environment variables that are not filesystem paths, e.g. library
# names such as OSG_LIBD or MONGO_C_LIB.
#
# Example:
#   ot_get_env_string(OSG_LIBD_NAME OSG_LIBD)
function(ot_get_env_string OUT_VAR ENV_NAME)
    if(DEFINED ENV{${ENV_NAME}} AND NOT "$ENV{${ENV_NAME}}" STREQUAL "")
        set(_val "$ENV{${ENV_NAME}}")
        string(REPLACE "\"" "" _val "${_val}")
        set(${OUT_VAR} "${_val}" PARENT_SCOPE)
    else()
        set(${OUT_VAR} "" PARENT_SCOPE)
    endif()
endfunction()

# ot_get_env_list(<out-var> <env-name>)
#
# Reads environment variable <env-name> as a semicolon-separated CMake list,
# removes quote characters, and stores the resulting list string in <out-var>
# in the caller scope.
#
# This helper does not normalize path separators.
#
# Example:
#   ot_get_env_list(OT_DEFAULT_SERVICE_LIBD_LIST OT_DEFAULT_SERVICE_LIBD)
function(ot_get_env_list OUT_VAR ENV_NAME)
    if(DEFINED ENV{${ENV_NAME}} AND NOT "$ENV{${ENV_NAME}}" STREQUAL "")
        set(_raw "$ENV{${ENV_NAME}}")
        string(REPLACE "\"" "" _raw "${_raw}")
        set(${OUT_VAR} "${_raw}" PARENT_SCOPE)
    else()
        set(${OUT_VAR} "" PARENT_SCOPE)
    endif()
endfunction()

# ot_get_env_path_list(<out-var> <env-name>)
#
# Reads environment variable <env-name> as a semicolon-separated list of paths,
# removes quote characters, normalizes each entry to CMake path format, and
# stores the resulting list in <out-var> in the caller scope.
#
# Use for environment variables that contain multiple directories.
function(ot_get_env_path_list OUT_VAR ENV_NAME)
    if(DEFINED ENV{${ENV_NAME}} AND NOT "$ENV{${ENV_NAME}}" STREQUAL "")
        set(_raw "$ENV{${ENV_NAME}}")
        string(REPLACE "\"" "" _raw "${_raw}")

        set(_norm "")
        foreach(_p IN LISTS _raw)
            if(NOT _p STREQUAL "")
                file(TO_CMAKE_PATH "${_p}" _p)
                list(APPEND _norm "${_p}")
            endif()
        endforeach()

        set(${OUT_VAR} "${_norm}" PARENT_SCOPE)
    else()
        set(${OUT_VAR} "" PARENT_SCOPE)
    endif()
endfunction()

# ============================================================
# setup checks
# ============================================================
if(OT_PLATFORM_LINUX)
    if(NOT "$ENV{OPENTWIN_DEV_ENV_DEFINED}" STREQUAL "1" OR "$ENV{OT_CLIBD}" MATCHES "windows-")
        if(DEFINED ENV{OPENTWIN_DEV_ROOT} AND NOT "$ENV{OPENTWIN_DEV_ROOT}" STREQUAL "")
            find_program(_ot_python3 NAMES python3)
            if(NOT _ot_python3)
                message(FATAL_ERROR "python3 is required to initialize the Linux OpenTwin environment.")
            endif()
            execute_process(
                COMMAND "${_ot_python3}" -B "$ENV{OPENTWIN_DEV_ROOT}/Scripts/Python/helpers.py" dump-env-json
                RESULT_VARIABLE _ot_env_rc
                OUTPUT_VARIABLE _ot_env_json
                ERROR_VARIABLE _ot_env_err
            )
            if(NOT _ot_env_rc EQUAL 0)
                message(FATAL_ERROR "Failed to load Linux OpenTwin environment (rc=${_ot_env_rc}): ${_ot_env_err}")
            endif()
            string(JSON _ot_env_len LENGTH "${_ot_env_json}")
            if(_ot_env_len GREATER 0)
                math(EXPR _ot_env_last "${_ot_env_len} - 1")
                foreach(_idx RANGE 0 ${_ot_env_last})
                    string(JSON _k MEMBER "${_ot_env_json}" ${_idx})
                    string(JSON _v GET "${_ot_env_json}" "${_k}")
                    set(ENV{${_k}} "${_v}")
                endforeach()
            endif()
            message(STATUS "[OT] Loaded Linux environment from SetupEnvironment.py")
        endif()
    endif()
endif()

if(NOT DEFINED ENV{OPENTWIN_DEV_ENV_DEFINED} OR NOT "$ENV{OPENTWIN_DEV_ENV_DEFINED}" STREQUAL "1")
    message(WARNING
        "OPENTWIN_DEV_ENV_DEFINED is not 1. Did you configure through the OpenTwin build scripts (Scripts/Python)?"
    )
endif()

# ============================================================
# OpenTwin subdir vars from SetupEnvironment.py
# ============================================================
ot_get_env_path(THIRDPARTY_ROOT_PATH              OPENTWIN_THIRDPARTY_ROOT)
ot_get_env_path(OT_INC_PATH                       OT_INC)
ot_get_env_path(OT_CDLLD_PATH                     OT_CDLLD)
ot_get_env_path(OT_CDLLR_PATH                     OT_CDLLR)
ot_get_env_path(OT_CLIBD_PATH                     OT_CLIBD)
ot_get_env_path(OT_CLIBR_PATH                     OT_CLIBR)

# Aliases for libraries whose CMakeLists root var differs from SetupEnvironment.py
ot_get_env_path(OT_CADENTITIES_ROOT_PATH          OT_CADMODELENTITIES_ROOT)
ot_get_env_path(OT_FRONTENDCONNECTORAPI_ROOT_PATH OT_FRONTEND_CONNECTOR_API_ROOT)
ot_get_env_path(OT_FMC_ROOT_PATH                  OT_FILE_MANAGER_CONNECTOR_ROOT)
ot_get_env_path(OT_STUDIOSUITECONNECTOR_ROOT_PATH OT_STUDIO_SUITE_CONNECTOR_ROOT)
ot_get_env_path(OT_LTSPICECONNECTOR_ROOT_PATH     OT_LTSPICE_CONNECTOR_ROOT)
ot_get_env_path(OT_RESULTDATAACCESS_ROOT_PATH     OT_RESULT_DATA_ACCESS_ROOT)

# ============================================================
# third-party env vars read directly by OTProject.cmake
# ============================================================
ot_get_env_path(R_JSON_INCD_PATH                  R_JSON_INCD)
ot_get_env_path(R_JSON_INCR_PATH                  R_JSON_INCR)

ot_get_env_path(OSG_INCD_PATH                     OSG_INCD)
ot_get_env_path(OSG_INCR_PATH                     OSG_INCR)
ot_get_env_string(OSG_LIBD_NAME                   OSG_LIBD)
ot_get_env_string(OSG_LIBR_NAME                   OSG_LIBR)
ot_get_env_path(OSG_LIBPATHD_PATH                 OSG_LIBPATHD)
ot_get_env_path(OSG_LIBPATHR_PATH                 OSG_LIBPATHR)

ot_get_env_path(QWT_LIB_INCD_PATH                 QWT_LIB_INCD)
ot_get_env_path(QWT_LIB_INCR_PATH                 QWT_LIB_INCR)
ot_get_env_string(QWT_LIB_LIBD_NAME               QWT_LIB_LIBD)
ot_get_env_string(QWT_LIB_LIBR_NAME               QWT_LIB_LIBR)
ot_get_env_path(QWT_LIB_LIBPATHD_PATH             QWT_LIB_LIBPATHD)
ot_get_env_path(QWT_LIB_LIBPATHR_PATH             QWT_LIB_LIBPATHR)

ot_get_env_path(QT_ADS_ROOT_PATH                  QT_ADS_ROOT)

ot_get_env_path(GMP_LIBPATHD_PATH                 GMP_LIBPATHD)
ot_get_env_path(GMP_LIBPATHR_PATH                 GMP_LIBPATHR)
ot_get_env_path(BOOST_LIBPATHD_PATH               BOOST_LIBPATHD)
ot_get_env_path(BOOST_LIBPATHR_PATH               BOOST_LIBPATHR)

ot_get_env_path(OC_INCD_PATH                      OC_INCD)
ot_get_env_path(OC_INCR_PATH                      OC_INCR)
ot_get_env_path(OC_LIBPATHD_PATH                  OC_LIBPATHD)
ot_get_env_path(OC_LIBPATHR_PATH                  OC_LIBPATHR)
ot_get_env_list(OC_LIBS_LIST                      CFG_OC_LIBS)

ot_get_env_path(EMBREE_LIBPATHD_PATH              EMBREE_LIBPATHD)
ot_get_env_path(EMBREE_LIBPATHR_PATH              EMBREE_LIBPATHR)

ot_get_env_path(GMSH_INC_PATH                     GMSH_ROOT_INC)
ot_get_env_path(GMSH_LIBPATH_PATH                 GMSH_ROOT_BIN)

ot_get_env_path(NGSPICE_ROOT_PATH                 NGSPICE_ROOT)
ot_get_env_path(NGSPICE_LIBPATHD_PATH             NGSPICE_LIBPATHD)
ot_get_env_path(NGSPICE_LIBPATHR_PATH             NGSPICE_LIBPATHR)

ot_get_env_path(VTK_ROOT_PATH                     VTK_ROOT)
ot_get_env_path(VTK_LIB_PATH                      VTK_LIB)
ot_get_env_string(VTK_INC_RAW                     VTK_INC)
ot_get_env_list(VTK_LIBLIST_DEBUG_LIST            VTK_LIBLIST_DEBUG)
ot_get_env_list(VTK_LIBLIST_RELEASE_LIST          VTK_LIBLIST_RELEASE)

# VTK_INC uses MSBuild-style $(VTK_ROOT) placeholders; expand them to the real
# path and normalize each entry to a CMake include list.
set(VTK_INC_LIST "")
if(NOT "${VTK_INC_RAW}" STREQUAL "" AND NOT "${VTK_ROOT_PATH}" STREQUAL "")
    string(REPLACE "$(VTK_ROOT)" "${VTK_ROOT_PATH}" _vtk_inc_expanded "${VTK_INC_RAW}")
    foreach(_vtk_p IN LISTS _vtk_inc_expanded)
        if(NOT "${_vtk_p}" STREQUAL "")
            file(TO_CMAKE_PATH "${_vtk_p}" _vtk_p)
            list(APPEND VTK_INC_LIST "${_vtk_p}")
        endif()
    endforeach()
endif()

ot_get_env_path(OT_PYTHON_INC_PATH                OT_PYTHON_INC)
ot_get_env_path(OT_PYTHON_LIBPATH_PATH            OT_PYTHON_LIBPATH)
ot_get_env_path(OT_PYTHON_NUMPY_INC_PATH          OT_PYTHON_NUMPY_INC)
ot_get_env_path(OT_PYTHON_ROOT_LEGACY_PATH        OT_PYTHON_ROOT_LEGACY)
ot_get_env_path(OT_PYTHON_INC_LEGACY_PATH         OT_PYTHON_INC_LEGACY)
