add_library(backendcli STATIC
    naive_backend.cc
    kafka_backend.cc
    shard_client_rpclib.cc)
target_sources(backendcli PRIVATE ${RPC_SRC} ${UTILS_SRC})
add_executable(shardsvr
    shard_svr.cc
    shard_server.cc
    shard_client_rpclib.cc
    rpclib_shard_server.cc)
target_sources(shardsvr PRIVATE ${RPC_SRC} ${UTILS_SRC})
add_executable(basic_be basic_backend.cc)
add_executable(basic_be_read basic_backend_read.cc)

target_link_libraries(backendcli PRIVATE rpc OpenSSL::SSL OpenSSL::Crypto PUBLIC glog::glog PUBLIC cppkafka)
target_link_libraries(shardsvr rpc glog::glog)

target_link_libraries(basic_be
    hdr_histogram
    backendcli)

target_link_libraries(basic_be_read
    hdr_histogram
    backendcli) 
