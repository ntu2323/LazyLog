set(BACKENDCLI_SRC
    naive_backend.cc
    kafka_backend.cc
    shard_client_rpclib.cc)
if(ERPC_FOUND)
    list(APPEND BACKENDCLI_SRC shard_client.cc)
endif()
add_library(backendcli STATIC ${BACKENDCLI_SRC})

if(ERPC_FOUND)
    add_executable(shardsvr_wo_opt
        shard_svr_wo_opt.cc
        shard_server_wo_opt.cc
        shard_client.cc
        shard_client_rpclib.cc)
    target_link_libraries(shardsvr_wo_opt erpc rpc glog::glog)
endif()

# shard_server.cc always included: provides InitStorageState + Handle* for rpclib server (eRPC parts inside #ifdef)
set(SHARDSVR_SRC
    shard_svr.cc
    shard_server.cc
    shard_client_rpclib.cc
    rpclib_shard_server.cc)
if(ERPC_FOUND)
    list(APPEND SHARDSVR_SRC shard_client.cc)
endif()
add_executable(shardsvr ${SHARDSVR_SRC})

add_executable(basic_be basic_backend.cc)
add_executable(basic_be_read basic_backend_read.cc)

target_link_libraries(backendcli
    PRIVATE rpc
    PUBLIC glog::glog
    PUBLIC cppkafka)
if(ERPC_FOUND)
    target_link_libraries(backendcli PRIVATE erpc)
endif()

target_link_libraries(shardsvr rpc glog::glog)
if(ERPC_FOUND)
    target_link_libraries(shardsvr erpc)
endif()

target_link_libraries(basic_be
    hdr_histogram
    backendcli)

target_link_libraries(basic_be_read
    hdr_histogram
    backendcli) 
