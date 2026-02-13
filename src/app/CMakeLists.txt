add_executable(kvsvr ll_kv.cc)

target_link_libraries(kvsvr
    erpc
    lazylogcli
    backendcli
    absl::flat_hash_map)
