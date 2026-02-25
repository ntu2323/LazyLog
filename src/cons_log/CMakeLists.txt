set(CONS_LOG_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/cons_log.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/cons_svr.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/rpclib_cl_transport.cc)

if(ERPC_FOUND)
    list(APPEND CONS_LOG_SRC ${CMAKE_CURRENT_SOURCE_DIR}/erpc_cl_transport.cc)
endif()

add_executable(conssvr ${CONS_LOG_SRC})

target_link_libraries(conssvr
    glog::glog
    lazylogcli
    backendcli
    rpc)

if(ERPC_FOUND)
    target_link_libraries(conssvr erpc)
endif()

add_subdirectory(storage)
