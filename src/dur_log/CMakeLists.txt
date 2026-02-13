set(DUR_LOG_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/dur_log.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/dur_log_mock.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/dur_svr.cc)

if(ERPC_FOUND)
    list(APPEND DUR_LOG_SRC ${CMAKE_CURRENT_SOURCE_DIR}/erpc_dl_transport.cc)
else()
    list(APPEND DUR_LOG_SRC ${CMAKE_CURRENT_SOURCE_DIR}/rpclib_dl_transport.cc)
endif()

add_executable(dursvr ${DUR_LOG_SRC})

target_link_libraries(dursvr
    absl::flat_hash_map
    glog::glog)

if(ERPC_FOUND)
    target_link_libraries(dursvr erpc lazylogcli)
else()
    target_link_libraries(dursvr rpc)
endif()
