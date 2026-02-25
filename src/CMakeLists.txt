# RPC core sources (shared by dursvr, conssvr, lazylogcli, backendcli, shardsvr)
set(RPC_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/rpc/log_entry.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/rpc/transport.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/rpc/rpc_factory.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/rpc/rpc_token.cc)

# dur_log first (creates dursvr); rpc adds RPC_SRC to dursvr
add_subdirectory(dur_log)
add_subdirectory(rpc)
add_subdirectory(utils)

# Full client stack (rpclib only)
set(LAZYLOGCLI_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/dur_log/dur_log_rpclib_cli.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/cons_log/cons_log_rpclib_cli.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/client/lazylog_cli.cc)
add_library(lazylogcli STATIC ${LAZYLOGCLI_SRC})
target_sources(lazylogcli PRIVATE ${RPC_SRC} ${UTILS_SRC})
target_link_libraries(lazylogcli PRIVATE rpc PUBLIC glog::glog)

add_subdirectory(client)
add_subdirectory(cons_log)
add_subdirectory(benchmark)
# app (kvsvr) required eRPC; disabled for rpclib-only build
# add_subdirectory(app)

option(CORFU "Enable CORFU" OFF)
if(CORFU)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DCORFU")
endif(CORFU)

# Stub rdma.prop for scripts that still pass -P cfg/rdma.prop (no RDMA code)
add_custom_target(gen_net_config ALL
    DEPENDS ${CMAKE_SOURCE_DIR}/cfg/rdma.prop)
add_custom_command(
    OUTPUT ${CMAKE_SOURCE_DIR}/cfg/rdma.prop
    COMMAND python ${CMAKE_SOURCE_DIR}/gen_rdma_config.py ${CMAKE_SOURCE_DIR}/cfg/rdma.prop
    DEPENDS ${CMAKE_SOURCE_DIR}/gen_rdma_config.py)
add_custom_command(
    TARGET gen_net_config
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/cfg/rdma.prop
        ${CMAKE_SOURCE_DIR}/cfg_3_way/rdma.prop)