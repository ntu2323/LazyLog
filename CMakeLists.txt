cmake_minimum_required(VERSION 3.14)

project(LazyLog)

# On macOS with Homebrew, help find_package locate OpenSSL, Boost, RdKafka
if(APPLE)
  if(EXISTS "/opt/homebrew")
    list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew")
    if(NOT RdKafka_ROOT)
      set(RdKafka_ROOT "/opt/homebrew")
    endif()
    if(NOT Boost_ROOT)
      set(Boost_ROOT "/opt/homebrew")
    endif()
  elseif(EXISTS "/usr/local")
    list(APPEND CMAKE_PREFIX_PATH "/usr/local")
    if(NOT RdKafka_ROOT)
      set(RdKafka_ROOT "/usr/local")
    endif()
    if(NOT Boost_ROOT)
      set(Boost_ROOT "/usr/local")
    endif()
  endif()
endif()

# glog v0.6.0 uses an old CMake policy; allow compatibility so FetchContent succeeds
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "Min policy version for subprojects (glog)")

set(CMAKE_CXX_STANDARD 17)
set(ABSL_PROPAGATE_CXX_STD ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pthread")
# std::shared_mutex requires macOS 10.12+; set deployment target on Apple
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.14" CACHE STRING "Minimum macOS version")
endif()

include(FetchContent)

FetchContent_Declare(
    glog
    GIT_REPOSITORY https://github.com/google/glog.git
    GIT_TAG v0.6.0
)
FetchContent_MakeAvailable(glog)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG release-1.12.1
)
FetchContent_MakeAvailable(googletest)

# rpclib: always fetch so dursvr can build without eRPC (clone-and-run)
FetchContent_Declare(
    rpclib
    GIT_REPOSITORY https://github.com/rpclib/rpclib.git
    GIT_TAG v2.3.0
)
set(RPCLIB_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(RPCLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(RPCLIB_CXX_STANDARD 11 CACHE STRING "" FORCE)
FetchContent_MakeAvailable(rpclib)

# RPC: rpclib only (eRPC removed)
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/cppkafka/include)
message(STATUS "Building with rpclib only (no eRPC)")

add_subdirectory(abseil-cpp)
add_subdirectory(HdrHistogram_c)
# RDMA removed - no add_subdirectory(RDMA)

add_subdirectory(cppkafka)
# Override RdKafka::rdkafka to use OpenSSL targets so linker finds ssl/crypto (e.g. on macOS).
# Keeps cppkafka/ upstream unmodified.
if(TARGET RdKafka::rdkafka AND OpenSSL_FOUND)
  if(UNIX AND NOT APPLE)
    set_target_properties(RdKafka::rdkafka PROPERTIES
      INTERFACE_LINK_LIBRARIES "pthread;rt;OpenSSL::SSL;OpenSSL::Crypto;dl;z")
  else()
    set_target_properties(RdKafka::rdkafka PROPERTIES
      INTERFACE_LINK_LIBRARIES "pthread;OpenSSL::SSL;OpenSSL::Crypto;dl;z")
  endif()
endif()
add_subdirectory(src)
add_subdirectory(tst)
