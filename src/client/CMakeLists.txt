target_sources(lazylogcli PRIVATE lazylog_cli.cc)
add_executable(basic_cli basic_client.cc)

target_link_libraries(basic_cli
    lazylogcli
    backendcli)

add_subdirectory(benchmarking)
