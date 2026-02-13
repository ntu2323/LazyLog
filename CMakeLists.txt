cmake_minimum_required(VERSION 3.14)

project(LazyLog)

# glog v0.6.0 uses an old CMake policy; allow compatibility so FetchContent succeeds
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "Min policy version for subprojects (glog)")

set(CMAKE_CXX_STANDARD 17)
set(ABSL_PROPAGATE_CXX_STD ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pthread")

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

# eRPC optional: if missing, only dursvr (rpclib) is built for clone-and-run
if(NOT ERPC_DIR)
    set(ERPC_DIR ${CMAKE_SOURCE_DIR}/../eRPC CACHE PATH "Path to eRPC source")
endif()
if(EXISTS "${ERPC_DIR}/build/liberpc.a")
    set(ERPC_FOUND TRUE CACHE BOOL "eRPC library found")
    add_compile_definitions(LAZYLOG_HAVE_ERPC)
    add_library(erpc STATIC IMPORTED GLOBAL)
    set_target_properties(erpc PROPERTIES
        IMPORTED_LOCATION "${ERPC_DIR}/build/liberpc.a"
        INTERFACE_INCLUDE_DIRECTORIES "${ERPC_DIR}/src;${ERPC_DIR}/third_party/asio/include")
    message(STATUS "eRPC found at ${ERPC_DIR}; building full stack (lazylogcli, conssvr, etc.)")
else()
    set(ERPC_FOUND FALSE CACHE BOOL "eRPC library not found")
    message(STATUS "eRPC not found at ${ERPC_DIR}/build/liberpc.a; building dursvr only (rpclib)")
endif()

find_package(Threads REQUIRED)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/cppkafka/include)
if(ERPC_FOUND)
    include_directories(
        ${ERPC_DIR}/src
        ${ERPC_DIR}/third_party/asio/include)
endif()

add_subdirectory(abseil-cpp)
add_subdirectory(HdrHistogram_c)
# RDMA removed - no add_subdirectory(RDMA)

add_subdirectory(cppkafka)
add_subdirectory(src)
add_subdirectory(tst)
