#
# Copyright (C) 2022-2023 David Hampton
#
# See the file LICENSE_FSF for licensing information.
#

#
# Catch running cmake in the wrong directory.
#
if(NOT SUPER_VERSION)
  message(FATAL_ERROR "You must run cmake from the parent of this directory.")
endif()

#
# Can use cmake features introduced in 3.20.  Super-project has already
# validated the higher version required for android.
#
cmake_minimum_required(VERSION 3.20)

#
# Validate parameters
#
foreach(_param IN ITEMS SUPER_SOURCE_DIR SUPER_VERSION)
  if(${_param} STREQUAL "")
    message(FATAL_ERROR "${_param} is a required parameter")
  endif()
endforeach()

if(NOT DEFINED LIBS_INSTALL_PREFIX OR LIBS_INSTALL_PREFIX STREQUAL "")
  set(LIBS_INSTALL_PREFIX ${CMAKE_INSTALL_PREFIX})
endif()

#
# Where to find MythTV provided modules
#
# From the sources:
list(APPEND CMAKE_MODULE_PATH "${SUPER_SOURCE_DIR}/cmake")
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

#
# Set CMake features
#
include(SetCmakePolicies NO_POLICY_SCOPE)
set(BUILD_SHARED_LIBS YES)
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

#
# Read user options (part 1).  On android, several of these options affect the
# initialization performed by the project function.
#
include(MythOptions)
message(STATUS "Including user overrides ${MYTH_USER_OVERRIDES1}")
include(${MYTH_USER_OVERRIDES1} OPTIONAL)

#
# Declare the main MythTV project
#
project(
  MythTV
  VERSION ${SUPER_VERSION}
  LANGUAGES C CXX
  DESCRIPTION
    "MythTV is a Free Open Source software digital video recorder (DVR) project."
  HOMEPAGE_URL https://www.mythtv.org)
include(VersionInformation)

#
# Read user options (part 2)
#
message(STATUS "Including user overrides ${MYTH_USER_OVERRIDES2}")
include(${MYTH_USER_OVERRIDES2} OPTIONAL)
if(NOT MYTH_RUN_PREFIX)
  set(MYTH_RUN_PREFIX ${CMAKE_INSTALL_PREFIX})
endif()

#
# Inject code from cmake provided modules
#
include(CMakePushCheckState)
include(CTest)
list(APPEND CMAKE_CTEST_ARGUMENTS "--output-on-failure")
include(CheckTypeSize)
include(GNUInstallDirs)

#
# Inject code from mythtv provided modules
#
include(GetLinuxInfo)
include(FedoraGlsLangHack)

#
# Find/Print host system information. LSB information used in configuring the
# libraries required by Vulkan support.
#
include("BuildSystem${CMAKE_HOST_SYSTEM_NAME}" OPTIONAL)

# For debugging
include(CMakePrintHelpers)

#
# Set search paths
#
include(SetSearchPaths)

#
# Perform platform specific customizations.
#
if(CMAKE_CROSSCOMPILING)
  set(_CROSS "Cross")
endif()
include(platform/${CMAKE_SYSTEM_NAME}${_CROSS}Customization OPTIONAL)

include(UpdatePkgConfig)

#
# Find required commands.
#
# Make is required by the python bindings.
#
find_program(MAKE_EXECUTABLE NAMES gmake make REQUIRED)
message(STATUS "Found ${MAKE_EXECUTABLE}")

#
# Set up for static analysis
#
include(StaticAnalysis)

#
# Check compiler and installed header files
#
include(SetCompilerOptions)
include(MythCheckIncludes)
include(MythFindFFmpeg)
include(CheckExternalLibraries)
include(MythCheckBindings)
include(MythFindPackages)

#
# Probe optional AI commercial detection runtimes (OpenVINO / ONNX Runtime)
# before libs/ and programs/ so both libmythtv and mythcommflag share the result.
#
option(ENABLE_AI_COMMFLAG "Enable ONNX Runtime / OpenVINO commercial detection" ON)
set(AI_COMMFLAG_RUNTIMES "")
set(AI_COMMFLAG_MISSING "")
if(ENABLE_BACKEND AND ENABLE_AI_COMMFLAG)
  set(_ov_pkg "openvino")
  set(_ov_dep "tbb, pugixml")
  set(_ort_pkg "libonnxruntime")
  if(EXISTS "/etc/os-release")
    file(READ "/etc/os-release" _os_rel)
    string(TOLOWER "${_os_rel}" _os_rel)
    if(_os_rel MATCHES "(fedora|rhel|centos|rocky|almalinux|suse)")
      set(_ov_pkg "openvino-devel")
      set(_ov_dep "tbb-devel, pugixml-devel")
      set(_ort_pkg "onnxruntime-devel")
    elseif(_os_rel MATCHES "(debian|ubuntu|raspbian)")
      set(_ov_pkg "libopenvino-dev")
      set(_ov_dep "libtbb-dev, libpugixml-dev")
      set(_ort_pkg "libonnxruntime-dev")
    endif()
  endif()

  include(CheckCXXSourceCompiles)
  pkg_check_modules(OPENVINO QUIET IMPORTED_TARGET openvino)
  if(TARGET PkgConfig::OPENVINO)
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_LIBRARIES PkgConfig::OPENVINO)
    check_cxx_source_compiles(
      "#include <openvino/openvino.hpp>\nint main() { ov::Core c; return 0; }"
      OPENVINO_LINKS_OK)
    cmake_pop_check_state()
    if(OPENVINO_LINKS_OK)
      add_compile_definitions(USING_OPENVINO)
      list(APPEND AI_COMMFLAG_RUNTIMES "OpenVINO")
      add_build_config(TRUE "openvino")
    else()
      list(APPEND AI_COMMFLAG_MISSING "openvino link deps (${_ov_dep})")
    endif()
  else()
    list(APPEND AI_COMMFLAG_MISSING "${_ov_pkg}")
  endif()

  pkg_check_modules(ONNXRUNTIME QUIET IMPORTED_TARGET libonnxruntime)
  if(TARGET PkgConfig::ONNXRUNTIME)
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_LIBRARIES PkgConfig::ONNXRUNTIME)
    check_cxx_source_compiles(
      "#include <onnxruntime_cxx_api.h>\nint main() { return OrtGetApiBase() ? 0 : 1; }"
      ONNXRUNTIME_LINKS_OK)
    cmake_pop_check_state()
    if(ONNXRUNTIME_LINKS_OK)
      add_compile_definitions(USING_ONNXRUNTIME)
      list(APPEND AI_COMMFLAG_RUNTIMES "ONNX Runtime")
      add_build_config(TRUE "libonnxruntime")
    else()
      list(APPEND AI_COMMFLAG_MISSING "${_ort_pkg} (link failed)")
    endif()
  else()
    find_path(
      ONNXRUNTIME_INCLUDE_DIR onnxruntime_cxx_api.h
      PATH_SUFFIXES onnxruntime onnxruntime/core/session)
    find_library(ONNXRUNTIME_LIBRARY NAMES onnxruntime)
    if(ONNXRUNTIME_INCLUDE_DIR AND ONNXRUNTIME_LIBRARY)
      add_compile_definitions(USING_ONNXRUNTIME)
      list(APPEND AI_COMMFLAG_RUNTIMES "ONNX Runtime")
      add_build_config(TRUE "libonnxruntime")
    else()
      list(APPEND AI_COMMFLAG_MISSING "${_ort_pkg}")
    endif()
  endif()
elseif(NOT ENABLE_AI_COMMFLAG)
  list(APPEND AI_COMMFLAG_MISSING "disabled (-DENABLE_AI_COMMFLAG=OFF)")
endif()

# Debian policy requires that shared libraries be installed without executable
# permission.  Fedora policy requires that shared libraries be installed with
# the executable permission.
#
# Tell CMake to ignore the Debian policy and set the executable bits on all
# libraries.
set(CMAKE_INSTALL_SO_NO_EXE OFF)

# Qt changes target build names. Reset them.
include(ResetTargetSuffixes)
reset_target_suffixes(${MYTH_VERSIONED_EXTENSIONS})

include(PrintProperties)

#
# These directories should each have their own config.h file.  These are mainly
# external code, with some small customizations to integrate it into MythTV.
# Note: directories under external that contain no customization have already
# been built by the superpackage.
#
add_subdirectory(external)

#
# Find all the libs created by installed external projects
#
link_directories(${CMAKE_INSTALL_FULL_LIBDIR})
if(NOT LIBS_INSTALL_PREFIX STREQUAL CMAKE_INSTALL_PREFIX)
  link_directories(${LIBS_INSTALL_PREFIX}/lib)
endif()

# FreeBSD hack. Make sure that the include directories populated by the
# superpackage show up before FreeBSD's default /usr/local directory.  This
# ensures that the proper versions of ffmpeg and exiv2 will be found while
# building MythTV.  Same for other BSD based distributions.
if(CMAKE_SYSTEM_NAME MATCHES "BSD" OR CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  include_directories(BEFORE ${CMAKE_INSTALL_FULL_INCLUDEDIR})
  include_directories(BEFORE ${CMAKE_INSTALL_FULL_INCLUDEDIR}/mythtv)
endif()

#
# Debugging
#
if(0)
  include(DumpAllVariables)
  dump_cmake_variables()
endif()

#
# Finish the MYTH_BUILD_CONFIG variable here. It will be written to a file when
# the libs/libmythbase directory is processed.
#
add_build_config(ENABLE_BACKEND "backend")
add_build_config(ENABLE_FRONTEND "frontend")
list(
  SORT MYTHTV_BUILD_CONFIG_LIST
  COMPARE STRING
  CASE INSENSITIVE)
list(PREPEND MYTHTV_BUILD_CONFIG_LIST ${CMAKE_SYSTEM_NAME} ${CMAKE_BUILD_TYPE})
list(REMOVE_DUPLICATES MYTHTV_BUILD_CONFIG_LIST)
list(JOIN MYTHTV_BUILD_CONFIG_LIST " " MYTH_BUILD_CONFIG)
string(TOLOWER ${MYTH_BUILD_CONFIG} MYTH_BUILD_CONFIG)

# Setup run path (RPATH) support.  This tells the loader where to look for
# libraries.  Setting the paths relative to $ORIGIN (or @loader_path on OSX)
# tells the loader to look in the directory containing the executable, so the
# below paths will look in <blah>/bin, <blah>/lib, and <blah>/lib64 to find
# library files.
if(APPLE)
  set(base @loader_path)
else()
  set(base $ORIGIN)
endif()
set(CMAKE_INSTALL_RPATH ${base} ${base}/../lib ${base}/../lib64)

#
# Check the ENABLE_FRONTEND/BACKEND options.
#
if(ENABLE_FRONTEND)
  set(CONFIG_FRONTEND TRUE)
else()
  message(
    WARNING
      "Disabling the frontend is only intended to aid porting.  THIS WILL BREAK THINGS.  You are on your own now."
  )
endif()

if(ENABLE_BACKEND)
  set(CONFIG_BACKEND TRUE)
  # The CONFIG_IPTV flag should always be set when building a backend.
  set(CONFIG_IPTV TRUE)
else()
  message(
    WARNING
      "Disabling the backend is only intended to aid porting.  THIS WILL BREAK THINGS.  You are on your own now."
  )
endif()

#
# Need to build libmythmpeg2 on all platforms.  The original "configure" build
# system has an exception for windows builds, which use an external mpeg2
# library.
#
set(CONFIG_LIBMPEG2EXTERNAL OFF)

#
# Include all the MythTV specific directories.
#
add_subdirectory(docs)
add_subdirectory(html)
include(InstallI18n)
add_subdirectory(libs)
add_subdirectory(locales)
add_subdirectory(programs)
add_subdirectory(themes)

# Include the bindings directory at the end because it needs to add itself to an
# existing target. Dong so ensures that all the necessary python/perl setup
# processing occurs prior to trying to install the fines.
add_subdirectory(bindings)

#
# Consolidate setting common library properties
#
set_target_properties(
  myth
  mythbase
  mythmetadata
  mythmpeg2
  mythprotoserver
  mythtv
  mythui
  mythupnp
  PROPERTIES SOVERSION ${CMAKE_PROJECT_VERSION_MAJOR}
             VERSION
             ${CMAKE_PROJECT_VERSION_MAJOR}.${CMAKE_PROJECT_VERSION_MINOR})
if(TARGET mythfreemheg)
  set_target_properties(
    mythfreemheg
    PROPERTIES SOVERSION ${CMAKE_PROJECT_VERSION_MAJOR}
               VERSION
               ${CMAKE_PROJECT_VERSION_MAJOR}.${CMAKE_PROJECT_VERSION_MINOR})
endif()

#
# Dump build status information, ala the "configure" script.
#
include(PrintConfig)
