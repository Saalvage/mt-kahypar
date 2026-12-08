cmake_minimum_required(VERSION 3.16)
list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake/modules)

add_definitions(-w)

project(KaHyPar CXX C)
set(PROJECT_VENDOR "Tobias Heuer")
set(PROJECT_CONTACT "tobias.heuer@kit.edu")
set(PROJECT_URL "https://github.com/kittobi1992/mt-kahypar")
set(PROJECT_DESCRIPTION "Mt-KaHyPar: Multi-Threaded Karlsruhe Hypergraph Partitioning")
set(PROJECT_VERSION "1.0.0")

include_directories(${PROJECT_SOURCE_DIR})

find_package(Threads REQUIRED)
message(STATUS "Found Threads: ${CMAKE_THREAD_LIBS_INIT}")

#ensure that gmock is built before tests are executed
add_subdirectory(external_tools/googletest EXCLUDE_FROM_ALL)
include_directories(SYSTEM ${gtest_SOURCE_DIR}/include ${gtest_SOURCE_DIR})
include_directories(SYSTEM ${gtest_SOURCE_DIR}/../googlemock/include ${gtest_SOURCE_DIR}/../googlemock/)

#include KaHyPar
include_directories(external_tools/kahypar)

option(KAHYPAR_USE_MINIMAL_BOOST
  "Download boost automatically and compile required libraries." OFF)

option(KAHYPAR_USE_GCOV
  "Compile and run tests with gcov for coverage analysis." OFF)

option(KAHYPAR_DISABLE_ASSERTIONS
  "Disable KaHyPar's internal assertions." OFF)

option(KAHYPAR_USE_STANDARD_ASSERTIONS
  "Use standard C++ asserts instead of custom assertions." OFF)

option(KAHYPAR_ENABLE_HEAVY_PREPROCESSING_ASSERTIONS
  "Enable heavy assertions in preprocessing phase." OFF)

option(KAHYPAR_ENABLE_HEAVY_COARSENING_ASSERTIONS
  "Enable heavy assertions in coarsening phase." OFF)

option(KAHYPAR_ENABLE_HEAVY_INITIAL_PARTITIONING_ASSERTIONS
  "Enable heavy assertions in initial partitioning phase." OFF)

option(KAHYPAR_ENABLE_HEAVY_REFINEMENT_ASSERTIONS
  "Enable heavy assertions in refinement phase." OFF)

option(KAHYPAR_USE_64_BIT_IDS
  "Enables 64-bit vertex and hyperedge IDs." OFF)

option(KAHYPAR_ENABLE_EXPERIMENTAL_FEATURES
  "Enables experimental and non-evaluated features." OFF)

option(KAHYPAR_TRAVIS_BUILD
  "Indicate that this build is executed on Travis CI." OFF)

option(KAHYPAR_ENABLE_SANITIZERS
  "Compile debug binaries with address/leak sanitizer (-fsanitize=address) and
   undefined behavior sanitizer (-fsanitize=undefined). Disabling this removes
   both sanitizers (and the leak sanitizer, which is part of -fsanitize=address
   on Linux) and also speeds up debug builds considerably." ON)

option(KAHYPAR_DISABLE_HWLOC
  "Build Mt-KaHyPar without the hwloc library (e.g. when hwloc is not available on the
   target system). Hardware topology queries are then replaced by a single synthetic
   NUMA node spanning all logical CPUs." OFF)

option(KAHYPAR_DOWNLOAD_TBB
  "Download and build a compatible (classic) TBB library automatically. This codebase uses the
   deprecated task-scheduler API (tbb::task) which was removed in modern oneAPI TBB (>= 2021).
   When enabled, a classic oneTBB release that still provides this API is downloaded and built
   with the current toolchain. When disabled, an installed TBB is searched via find_package(TBB)."
  ON)

if(KAHYPAR_DISABLE_ASSERTIONS)
  add_compile_definitions(KAHYPAR_DISABLE_ASSERTIONS)
endif(KAHYPAR_DISABLE_ASSERTIONS)

if(KAHYPAR_USE_STANDARD_ASSERTIONS)
  add_compile_definitions(KAHYPAR_USE_STANDARD_ASSERTIONS)
endif(KAHYPAR_USE_STANDARD_ASSERTIONS)

if(KAHYPAR_ENABLE_HEAVY_PREPROCESSING_ASSERTIONS)
  add_compile_definitions(KAHYPAR_ENABLE_HEAVY_PREPROCESSING_ASSERTIONS)
endif(KAHYPAR_ENABLE_HEAVY_PREPROCESSING_ASSERTIONS)

if(KAHYPAR_ENABLE_HEAVY_COARSENING_ASSERTIONS)
  add_compile_definitions(KAHYPAR_ENABLE_HEAVY_COARSENING_ASSERTIONS)
endif(KAHYPAR_ENABLE_HEAVY_COARSENING_ASSERTIONS)

if(KAHYPAR_ENABLE_HEAVY_INITIAL_PARTITIONING_ASSERTIONS)
  add_compile_definitions(KAHYPAR_ENABLE_HEAVY_INITIAL_PARTITIONING_ASSERTIONS)
endif(KAHYPAR_ENABLE_HEAVY_INITIAL_PARTITIONING_ASSERTIONS)

if(KAHYPAR_ENABLE_HEAVY_REFINEMENT_ASSERTIONS)
  add_compile_definitions(KAHYPAR_ENABLE_HEAVY_REFINEMENT_ASSERTIONS)
endif(KAHYPAR_ENABLE_HEAVY_REFINEMENT_ASSERTIONS)

if(KAHYPAR_USE_64_BIT_IDS)
  add_compile_definitions(KAHYPAR_USE_64_BIT_IDS)
endif(KAHYPAR_USE_64_BIT_IDS)

if(KAHYPAR_ENABLE_EXPERIMENTAL_FEATURES)
  add_compile_definitions(KAHYPAR_ENABLE_EXPERIMENTAL_FEATURES)
endif(KAHYPAR_ENABLE_EXPERIMENTAL_FEATURES)

if(KAHYPAR_TRAVIS_BUILD)
  add_compile_definitions(KAHYPAR_TRAVIS_BUILD)
endif(KAHYPAR_TRAVIS_BUILD)

if(KAHYPAR_DISABLE_HWLOC)
  add_compile_definitions(KAHYPAR_DISABLE_HWLOC)
endif(KAHYPAR_DISABLE_HWLOC)

if(KAHYPAR_USE_MINIMAL_BOOST)
  include(FetchContent)
  FetchContent_Declare(boost
    URL https://downloads.sourceforge.net/project/boost/boost/1.56.0/boost_1_56_0.tar.bz2
  )
  FetchContent_GetProperties(boost)
  if(NOT boost_POPULATED)
    FetchContent_Populate(boost)
  endif()

  include_directories(SYSTEM ${boost_SOURCE_DIR})

  # Glob program_options sources from the populated boost tree. This glob runs at configure time
  # and therefore requires the boost sources to already be extracted (FetchContent_Populate above
  # guarantees this, as opposed to the previous ExternalProject_Add based approach).
  file(GLOB MINI_BOOST_SOURCES ${boost_SOURCE_DIR}/libs/program_options/src/*.cpp)
  if(NOT MINI_BOOST_SOURCES)
    message(FATAL_ERROR "KAHYPAR_USE_MINIMAL_BOOST=ON but Boost program_options sources were not found in ${boost_SOURCE_DIR}")
  endif()

  add_library(mini_boost STATIC ${MINI_BOOST_SOURCES})
  set_target_properties(mini_boost PROPERTIES LINKER_LANGUAGE CXX)
  set(Boost_LIBRARIES mini_boost)
else()
  set(BOOST_MIN_VERSION "1.48.0")
  find_package(Boost ${BOOST_MIN_VERSION} COMPONENTS program_options REQUIRED)
  if(Boost_FOUND)
    include_directories(SYSTEM ${Boost_INCLUDE_DIRS})
    message(STATUS "Boost Include: ${Boost_INCLUDE_DIR}")
    message(STATUS "Boost Library Dirs: ${Boost_LIBRARY_DIRS}")
    message(STATUS "Boost Libraries: ${Boost_LIBRARIES}")
    if(WIN32)
      add_definitions(-DBOOST_ALL_NO_LIB)
      add_definitions(-DBOOST_PROGRAM_OPTIONS_DYN_LINK=1)
    endif()

  endif()
endif()

if(KAHYPAR_USE_GCOV)

  include(CodeCoverage)
  setup_target_for_coverage(${PROJECT_NAME}_coverage tests coverage)

  # find programs
  find_program(GENHTML genhtml)
  find_program(LCOV lcov)

  if(NOT LCOV OR NOT GENHTML)
    message(SEND_ERROR "Coverage analysis requires lcov and genhtml.")
  endif()

  # add coverage anaylsis compile and link flags
  set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fprofile-arcs -ftest-coverage")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fprofile-arcs -ftest-coverage")
  set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -lgcov")

  # add cached variable containing parameters for lcov/genhtml
  set(LCOV_FLAGS "" CACHE STRING "parameters for lcov")
  set(GENHTML_FLAGS --legend --no-branch-coverage
    CACHE STRING "parameters for genhtml")
  set(COVERAGE_LCOV_EXCLUDES "external_tools/*" )

  # custom target to run before tests
  add_custom_target(lcov-reset
    COMMAND ${LCOV} -q --directory ${CMAKE_BINARY_DIR} --zerocounters
    COMMENT "Resetting code coverage counters")

  # custom lcov target to run tests
  add_custom_target(lcov-runtests
    COMMAND make
    DEPENDS lcov-reset
    COMMENT "Running all unit tests")

  # get git version description
  execute_process(COMMAND git describe --tags
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
    OUTPUT_VARIABLE GITDESC
    OUTPUT_STRIP_TRAILING_WHITESPACE)

  # command sequence to gather, clean and generate HTML coverage report
  add_custom_target(lcov-html
    COMMAND ${LCOV} -q --directory . --capture --output-file lcov.info
    COMMAND ${LCOV} -q --remove lcov.info '/usr/*' '*/extlib/*' ${LCOV_FLAGS} --output-file lcov-clean.info
    COMMAND ${GENHTML} -q -o coverage --title "KaHyPar ${GITDESC}" --prefix ${PROJECT_SOURCE_DIR} ${GENHTML_FLAGS} lcov-clean.info
    DEPENDS lcov-runtests
    COMMENT "Capturing code coverage counters and create HTML coverage report"
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

  # top-level target to run tests and generate coverage report
  add_custom_target(test-coverage
    COMMENT "Generate HTML coverage report"
    DEPENDS lcov-html)

endif(KAHYPAR_USE_GCOV)

if(NOT CMAKE_BUILD_TYPE)
  set( CMAKE_BUILD_TYPE Debug CACHE STRING
       "Choose the type of build, options are: Debug Release, RelWithDebInfo"
       FORCE )
endif()

#find TBB
if(KAHYPAR_DOWNLOAD_TBB)
  # This codebase relies on the classic task-scheduler API (tbb::task, allocate_root(),
  # allocate_continuation(), spawn_root_and_wait(), ...) which was removed in oneAPI TBB 2021.
  # We therefore download a classic oneTBB release (v2020.3 - the last one that provided this
  # API) and build it with the current compiler. The classic oneTBB release is built via its own
  # Makefile (it has no CMake build system). The CXXFLAGS=-Wno-changes-meaning flag is required to
  # build it with GCC >= 13 which otherwise treats the -Wchanges-meaning diagnostics as errors.
  set(KAHYPAR_TBB_VERSION "v2020.3")

  include(FetchContent)
  FetchContent_Declare(onetbb
    GIT_REPOSITORY https://github.com/uxlfoundation/oneTBB.git
    GIT_TAG        ${KAHYPAR_TBB_VERSION})
  FetchContent_GetProperties(onetbb)
  if(NOT onetbb_POPULATED)
    FetchContent_Populate(onetbb)
  endif()

  set(TBB_SOURCE_DIR ${onetbb_SOURCE_DIR})
  set(TBB_BUILD_DIR  ${CMAKE_BINARY_DIR}/onetbb_build)
  set(TBB_BUILD_PREFIX kp)
  set(TBB_LIBRARY_DIRS ${TBB_BUILD_DIR}/${TBB_BUILD_PREFIX}_release)
  set(TBB_INCLUDE_DIRS ${TBB_SOURCE_DIR}/include)

  # Integrity check of the populated TBB source. FetchContent silently reuses an already
  # populated source directory even if the declared GIT_TAG changed, and interrupted
  # downloads/checkouts can leave a corrupted tree behind. Either case leads to very
  # confusing compile errors inside the TBB headers (e.g. 'expected type-specifier before
  # 'split'' in tbb_stddef.h), so verify up front that this really is classic TBB v2020.3.
  if(NOT EXISTS "${TBB_INCLUDE_DIRS}/tbb/tbb_stddef.h")
    message(FATAL_ERROR
      "KAHYPAR_DOWNLOAD_TBB: ${TBB_INCLUDE_DIRS}/tbb/tbb_stddef.h is missing. The downloaded "
      "oneTBB source in ${TBB_SOURCE_DIR} is incomplete or corrupted. Remove the directories "
      "'_deps/onetbb-src', '_deps/onetbb-subbuild' and 'onetbb_build' in the build directory "
      "and reconfigure to re-download TBB ${KAHYPAR_TBB_VERSION}.")
  endif()
  file(READ "${TBB_INCLUDE_DIRS}/tbb/tbb_stddef.h" _tbb_stddef_content)
  # v2020.3 reports TBB_INTERFACE_VERSION 11103 and still provides the classic task API
  # (tbb::task, declared together with tbb::split in tbb_stddef.h).
  set(TBB_EXPECTED_INTERFACE_VERSION "11103")
  set(_tbb_class_split_found FALSE)
  if(_tbb_stddef_content MATCHES "class split")
    set(_tbb_class_split_found TRUE)
  endif()
  string(REGEX MATCH "#define TBB_INTERFACE_VERSION ([0-9]+)" _tbb_iface_match "${_tbb_stddef_content}")
  if(NOT CMAKE_MATCH_1 STREQUAL TBB_EXPECTED_INTERFACE_VERSION OR NOT _tbb_class_split_found)
    message(FATAL_ERROR
      "KAHYPAR_DOWNLOAD_TBB: The TBB sources in ${TBB_SOURCE_DIR} are not oneTBB "
      "${KAHYPAR_TBB_VERSION} (found TBB_INTERFACE_VERSION='${CMAKE_MATCH_1}', expected "
      "${TBB_EXPECTED_INTERFACE_VERSION}, classic task API present: ${_tbb_class_split_found}). "
      "A stale or corrupted checkout causes obscure compile errors in the TBB headers. Remove the "
      "directories '_deps/onetbb-src', '_deps/onetbb-subbuild' and 'onetbb_build' in the build "
      "directory and reconfigure to re-download TBB ${KAHYPAR_TBB_VERSION}.")
  endif()
  unset(_tbb_stddef_content)
  unset(_tbb_class_split_found)

  # Compile-probe the downloaded headers with the project compiler. A TBB source tree that is
  # present but broken (interrupted download/checkout, stale caches, local modifications, a
  # second TBB leaking into the include path) otherwise only surfaces as obscure compile errors
  # deep inside the TBB headers (e.g. "expected type-specifier before 'split'" in tbb_stddef.h).
  include(CheckCXXSourceCompiles)
  unset(TBB_CLASSIC_SOURCE_USABLE CACHE)
  set(CMAKE_REQUIRED_INCLUDES ${TBB_INCLUDE_DIRS})
  check_cxx_source_compiles(
    "#include <tbb/tbb_stddef.h>
     #if TBB_INTERFACE_VERSION != 11103
     #error unexpected TBB_INTERFACE_VERSION (expected 11103 = oneTBB v2020.3)
     #endif
     tbb::split classic_split_probe;
     int main() { return 0; }"
    TBB_CLASSIC_SOURCE_USABLE)
  unset(CMAKE_REQUIRED_INCLUDES)
  if(NOT TBB_CLASSIC_SOURCE_USABLE)
    message(FATAL_ERROR
      "KAHYPAR_DOWNLOAD_TBB: The downloaded oneTBB headers in ${TBB_INCLUDE_DIRS} do not compile "
      "with the project compiler (${CMAKE_CXX_COMPILER}). The source tree in ${TBB_SOURCE_DIR} is "
      "broken or was tampered with (interrupted download/checkout, stale file caches), or another "
      "TBB installation is leaking into the compile environment. Remove the directories "
      "'_deps/onetbb-src', '_deps/onetbb-subbuild' and 'onetbb_build' in the build directory and "
      "reconfigure. If the problem persists, check the environment for a second TBB "
      "(CPATH/CPLUS_INCLUDE_PATH, 'module list', Intel oneAPI setvars.sh, /usr/include/tbb).")
  endif()

  find_program(TBB_MAKE_PROGRAM make)
  if(NOT TBB_MAKE_PROGRAM)
    message(FATAL_ERROR "KAHYPAR_DOWNLOAD_TBB=On requires 'make' to build the downloaded TBB.")
  endif()

  include(ProcessorCount)
  ProcessorCount(TBB_BUILD_JOBS)
  if(NOT TBB_BUILD_JOBS OR TBB_BUILD_JOBS EQUAL 0)
    set(TBB_BUILD_JOBS 1)
  endif()

  # Build once and cache the result. Re-running cmake must not rebuild TBB from scratch.
  # The TBB Makefiles build with 'g++' from PATH by default; pass the compiler selected by
  # CMake explicitly so that TBB is built with the same toolchain as the rest of the project
  # (clusters often have an outdated g++ in PATH). The 'compiler=gcc' flavor selects the
  # GCC-compatible build rules, which also apply to Clang.
  set(TBB_MAKE_ARGS compiler=gcc tbb tbbmalloc
    tbb_build_dir=${TBB_BUILD_DIR} tbb_build_prefix=${TBB_BUILD_PREFIX})
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    list(APPEND TBB_MAKE_ARGS CXX=${CMAKE_CXX_COMPILER})
  endif()
  list(APPEND TBB_MAKE_ARGS CXXFLAGS=-Wno-changes-meaning)

  if(NOT EXISTS "${TBB_LIBRARY_DIRS}/libtbb.so")
    message(STATUS "Building downloaded oneTBB ${KAHYPAR_TBB_VERSION} with the current toolchain")
    execute_process(
      COMMAND ${TBB_MAKE_PROGRAM} -j${TBB_BUILD_JOBS} ${TBB_MAKE_ARGS}
      WORKING_DIRECTORY ${TBB_SOURCE_DIR}
      RESULT_VARIABLE TBB_BUILD_RESULT)

    if(NOT EXISTS "${TBB_LIBRARY_DIRS}/libtbb.so")
      message(FATAL_ERROR
        "KAHYPAR_DOWNLOAD_TBB: Failed to build the downloaded oneTBB (result=${TBB_BUILD_RESULT}). "
        "Remove the build directory and reconfigure, or set -DKAHYPAR_DOWNLOAD_TBB=OFF and install "
        "a classic TBB 2020 compatible library on your system.")
    endif()
  endif()

  file(GLOB TBB_LIBRARIES
    "${TBB_LIBRARY_DIRS}/libtbb.so"
    "${TBB_LIBRARY_DIRS}/libtbbmalloc.so"
    "${TBB_LIBRARY_DIRS}/libtbbmalloc_proxy.so")
  MESSAGE(STATUS "Found TBB library: inc=${TBB_INCLUDE_DIRS}, lib=${TBB_LIBRARIES}")
else()
  find_package(TBB REQUIRED)
  MESSAGE(STATUS "Found TBB library: inc=${TBB_INCLUDE_DIRS}, lib=${TBB_LIBRARIES}")
endif()

# ---------------------------------------------------------------------------
# TBB include guard
#
# Guarantee that the selected TBB always wins over any other TBB that may leak into the
# compile environment (a system TBB, a Spack/module-provided oneAPI TBB injected through
# CXXFLAGS/CPATH by 'spack build-env' or environment modules, an Intel oneAPI installation).
# Mixing oneAPI TBB (>= 2021) headers with the classic TBB headers used here in a single
# translation unit breaks the parse of the classic headers (oneAPI's
# tbb::detail::d0::split in an inline namespace vs. the classic tbb::split), which surfaces
# as "error: expected type-specifier before 'split'" in tbb/tbb_stddef.h:434.
#
# Verified GCC search order (GCC 13):  -I (left to right)  >  CPATH  >  -isystem  >
# CPLUS_INCLUDE_PATH/C_INCLUDE_PATH  >  system dirs. Hence a single first-position
# '-I<our TBB>' beats every environment vector.
#
# 1) Remove any foreign TBB '-I' / '-isystem' flags that a Spack environment or module
#    system injected into the cached compiler flags (CXXFLAGS env var at configure time).
function(_kp_scrub_foreign_tbb_flags _out_var _flags _keep_dir)
  separate_arguments(_kp_items NATIVE_COMMAND "${_flags}")
  set(_kp_out "")
  set(_kp_prefix "")
  set(_kp_inc_dir "")
  set(_kp_keep_next FALSE)
  foreach(_kp_item IN LISTS _kp_items)
    if(_kp_keep_next)
      set(_kp_keep_next FALSE)
      set(_kp_inc_dir "${_kp_item}")
    elseif(_kp_item STREQUAL "-I" OR _kp_item STREQUAL "-isystem")
      set(_kp_keep_next TRUE)
      set(_kp_prefix "${_kp_item} ")
      set(_kp_inc_dir "")
      continue()
    elseif(_kp_item MATCHES "^-isystem")
      string(SUBSTRING "${_kp_item}" 8 -1 _kp_inc_dir)
      set(_kp_prefix "-isystem ")
    elseif(_kp_item MATCHES "^-I")
      string(SUBSTRING "${_kp_item}" 2 -1 _kp_inc_dir)
      set(_kp_prefix "-I")
    else()
      list(APPEND _kp_out "${_kp_item}")
      continue()
    endif()
    if(_kp_inc_dir MATCHES "tbb" AND NOT _kp_inc_dir STREQUAL "${_keep_dir}")
      message(STATUS "TBB include guard: removing foreign TBB include flag '${_kp_prefix}${_kp_inc_dir}' from ${_out_var}")
      set(_kp_prefix "")
      set(_kp_inc_dir "")
      continue()
    endif()
    list(APPEND _kp_out "${_kp_prefix}${_kp_inc_dir}")
    set(_kp_prefix "")
    set(_kp_inc_dir "")
  endforeach()
  list(JOIN _kp_out " " _kp_result)
  set(${_out_var} "${_kp_result}" PARENT_SCOPE)
endfunction()
_kp_scrub_foreign_tbb_flags(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}" "${TBB_INCLUDE_DIRS}")
_kp_scrub_foreign_tbb_flags(CMAKE_C_FLAGS "${CMAKE_C_FLAGS}" "${TBB_INCLUDE_DIRS}")
foreach(_kp_env_var CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH)
  if(DEFINED ENV{${_kp_env_var}} AND ENV{${_kp_env_var}} MATCHES "tbb")
    message(STATUS "TBB include guard: note - environment variable ${_kp_env_var} contains a 'tbb' entry ('$ENV{${_kp_env_var}}'). This is harmless: the '-I${TBB_INCLUDE_DIRS}' flag below is searched first.")
  endif()
endforeach()
# 2) Pin the selected TBB to the very front of the include path:
#    - include_directories(BEFORE ...) puts the directory at the front of all CMake-generated
#      include paths.
#    - Prepending "-I<dir>" to CMAKE_CXX_FLAGS puts it in front of any remaining flags that
#      were injected through the environment (CXXFLAGS), because those end up at the very
#      front of the compiler command line. GCC searches -I directories left to right, so the
#      first matching directory wins.
include_directories(BEFORE SYSTEM ${TBB_INCLUDE_DIRS})
set(CMAKE_CXX_FLAGS "-I${TBB_INCLUDE_DIRS} ${CMAKE_CXX_FLAGS}")
set(CMAKE_C_FLAGS "-I${TBB_INCLUDE_DIRS} ${CMAKE_C_FLAGS}")
message(STATUS "TBB include guard: '${TBB_INCLUDE_DIRS}' is pinned to the front of the include path (selected TBB wins over any other TBB in the environment)")
link_libraries(${TBB_LIBRARIES})
# Ensure the linker can resolve the -ltbb / -ltbbmalloc_proxy flags below and that the resulting
# binaries find the freshly built TBB at runtime.
link_directories(${TBB_LIBRARY_DIRS})
if(KAHYPAR_DOWNLOAD_TBB AND TBB_LIBRARY_DIRS)
  # Also make sure the linker picks the freshly built TBB library over any -L flag injected
  # through the environment (LDFLAGS), for the same reason as above.
  set(CMAKE_EXE_LINKER_FLAGS "-L${TBB_LIBRARY_DIRS} ${CMAKE_EXE_LINKER_FLAGS}")
  set(CMAKE_SHARED_LINKER_FLAGS "-L${TBB_LIBRARY_DIRS} ${CMAKE_SHARED_LINKER_FLAGS}")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wl,-rpath,${TBB_LIBRARY_DIRS}")
endif()

# find LIBNUMA
FIND_PATH(NUMA_INCLUDE_DIR NAME numa.h
  HINTS $ENV{HOME}/local/include /opt/local/include /usr/local/include /usr/include)

FIND_LIBRARY(NUMA_LIBRARY NAME numa
  HINTS $ENV{HOME}/local/lib64 $ENV{HOME}/local/lib /usr/local/lib64 /usr/local/lib /opt/local/lib64 /opt/local/lib /usr/lib64 /usr/lib
)

IF (NUMA_INCLUDE_DIR AND NUMA_LIBRARY)
    SET(NUMA_FOUND TRUE)
    MESSAGE(STATUS "Found numa library: inc=${NUMA_INCLUDE_DIR}, lib=${NUMA_LIBRARY}")
    include_directories(${NUMA_INCLUDE_DIR})
    link_libraries(${NUMA_LIBRARY})
ELSE ()
    SET(NUMA_FOUND FALSE)
    MESSAGE(STATUS "WARNING: Numa library not found.")
    MESSAGE(STATUS "Try: 'sudo yum install numactl numactl-devel' (or sudo apt-get install libnuma libnuma-dev)")
ENDIF ()

# find HWLOC
if(NOT KAHYPAR_DISABLE_HWLOC)
  FIND_PATH(HWLOCK_INCLUDE_DIR NAME hwloc.h
    HINTS $ENV{HOME}/local/include /opt/local/include /usr/local/include /usr/include)

  FIND_LIBRARY(HWLOCK_LIBRARY NAME hwloc
    HINTS $ENV{HOME}/local/lib64 $ENV{HOME}/local/lib /usr/local/lib64 /usr/local/lib /opt/local/lib64 /opt/local/lib /usr/lib64 /usr/lib
  )

  IF (HWLOCK_INCLUDE_DIR AND HWLOCK_LIBRARY)
      SET(HWLOCK_FOUND TRUE)
      MESSAGE(STATUS "Found hwlock library: inc=${HWLOCK_INCLUDE_DIR}, lib=${HWLOCK_LIBRARY}")
      include_directories(${HWLOCK_INCLUDE_DIR})
      link_libraries(${HWLOCK_LIBRARY})
  ELSE ()
      SET(HWLOCK_FOUND FALSE)
      MESSAGE(STATUS "WARNING: hwlock library not found.")
  ENDIF ()
else()
  SET(HWLOCK_FOUND FALSE)
  MESSAGE(STATUS "KAHYPAR_DISABLE_HWLOC=On - building without the hwloc library (hwloc topology is stubbed).")
endif()

# TODO: Add git revision

if(NOT MSVC)
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -W -Wall -Wextra ")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wunused ")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wuninitialized")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wfatal-errors")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wcast-qual")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Woverloaded-virtual")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wredundant-decls")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Winit-self")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pedantic")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DPARANOID ")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-unused-function")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pthread")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -std=c++17")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -ltbb")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -ltbbmalloc_proxy")

  # lld is way faster than ld. If you have it, use it!
  find_program(LLD_BIN lld)
  if (LLD_BIN)
    message(STATUS "Found and will use LLVM linker " ${LLD_BIN})
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fuse-ld=lld")
  else()
    message(STATUS "Default linker")
  endif()

  include(CheckSSE4_2)
  if( BUILTIN_POPCNT )
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -msse4.2")
  endif()

  include(CheckCXXCompilerFlag)
  check_cxx_compiler_flag(-mcrc32 KAHYPAR_HAS_CRC32)
  if(KAHYPAR_HAS_CRC32)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -mcrc32")
  endif()


  set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g3")
  if(KAHYPAR_ENABLE_SANITIZERS)
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -fsanitize=undefined -fno-omit-frame-pointer")
    set(CMAKE_LINKER_FLAGS_DEBUG "${CMAKE_LINKER_FLAGS_DEBUG} -fno-omit-frame-pointer")
  endif()
  set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -mtune=native -march=native")
  set(CMAKE_LINKER_FLAGS_DEBUG "${CMAKE_LINKER_FLAGS_DEBUG} -fno-omit-frame-pointer")
  set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O3 -mtune=native -march=native -g3 ")

  if(KAHYPAR_ENABLE_SANITIZERS AND NOT KAHYPAR_CI_BUILD)
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -fsanitize=address")
    set(CMAKE_LINKER_FLAGS_DEBUG "${CMAKE_LINKER_FLAGS_DEBUG} -fsanitize=address")
  endif()

  if(ENABLE_PROFILE MATCHES ON)
    message(STATUS "Profiling activated")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -DENABLE_PROFILE")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -g3 -DENABLE_PROFILE -fno-omit-frame-pointer")
    set(PROFILE_FLAGS "-lprofiler")
  endif()
elseif(MSVC)
  message(STATUS "MSVC not supported")
endif()

add_custom_target(AnalyzeModifiedSources  perl "${PROJECT_SOURCE_DIR}/codestyle/analyze-source.pl" "-w")
add_custom_target(AnalyzeAllSources  perl "${PROJECT_SOURCE_DIR}/codestyle/analyze-source.pl" "-aw")

message(STATUS "CMAKE_CXX_FLAGS: ${CMAKE_CXX_FLAGS}")
message(STATUS "CMAKE_CXX_FLAGS_RELEASE: ${CMAKE_CXX_FLAGS_RELEASE}")
message(STATUS "CMAKE_CXX_FLAGS_DEBUG: ${CMAKE_CXX_FLAGS_DEBUG}")

include(gmock)
enable_testing()

add_subdirectory(mt-kahypar/application)
add_subdirectory(tools)
add_subdirectory(lib)
add_subdirectory(tests)

# This adds the source files. It's important that this happens after the compile targets have been added
add_subdirectory(mt-kahypar)

add_custom_target(MtKaHyPar
  COMMAND $(MAKE) MtKaHyParFast
  COMMAND $(MAKE) MtKaHyParStrong
  COMMAND $(MAKE) MtKaHyParGraph)

add_custom_target(mt_kahypar_tests
  COMMAND $(MAKE) mt_kahypar_fast_tests
  COMMAND $(MAKE) mt_kahypar_strong_tests
  COMMAND $(MAKE) mt_kahypar_graph_tests)