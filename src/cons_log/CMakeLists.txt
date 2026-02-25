add_executable(conssvr
    ${CMAKE_CURRENT_SOURCE_DIR}/cons_log.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/cons_svr.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/rpclib_cl_transport.cc)
target_sources(conssvr PRIVATE ${RPC_SRC} ${UTILS_SRC})
target_link_libraries(conssvr glog::glog lazylogcli backendcli rpc OpenSSL::SSL OpenSSL::Crypto)

add_subdirectory(storage)
