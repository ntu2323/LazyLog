set(CONS_LOG_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/cons_log.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/cons_svr.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/erpc_cl_transport.cc)

add_executable(conssvr ${CONS_LOG_SRC})

target_link_libraries(conssvr
    erpc
    glog::glog
    lazylogcli
    backendcli)

add_subdirectory(storage)
