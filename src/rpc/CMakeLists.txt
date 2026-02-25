# RPC_SRC is defined in src/CMakeLists.txt; only dursvr exists when this runs
target_sources(dursvr PRIVATE ${RPC_SRC})
