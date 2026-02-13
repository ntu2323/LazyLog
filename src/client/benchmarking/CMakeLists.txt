add_executable(read_bench read_bench.cc)
add_executable(mixed_bench mixed_bench.cc)
add_executable(append_bench append_bench.cc)

target_link_libraries(mixed_bench
    lazylogcli
    hdr_histogram
    backendcli)

target_link_libraries(read_bench
    lazylogcli
    hdr_histogram
    backendcli)

target_link_libraries(append_bench
    lazylogcli
    hdr_histogram
    backendcli)

