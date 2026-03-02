# Change Log

This document lists all files modified since commit `c2428d207dd92a1a520da071f8f194e99cfe8a19` (start of rpclib incorporation), and for each file indicates whether it was **newly created**, **modified**, or **removed**.

---

## Root / scripts

- `CMakeLists.txt` (**existing file, modified**): Switched build dependencies from eRPC/RDMA to rpclib; added `FetchContent` for rpclib; wired rpclib into the top-level build; tweaked RdKafka/OpenSSL handling for portability.
- `README.md` (**existing file, modified**): Documented CORFU local test flow, clone-and-run without eRPC, and new rpclib-based behavior; added notes for Linux/macOS setup and a summary of the RPC changes.
- `gen_rdma_config.py` (**existing file, modified**): Adjusted to generate a stub RDMA config so existing scripts that expect `rdma.prop` continue to work even without actual RDMA.
- `scripts/deps.sh` (**existing file, modified**): Made dependency installation cross-platform (Ubuntu/Debian via `apt`, Fedora/RHEL via `dnf`, macOS via Homebrew); ensured OpenSSL, librdkafka, Boost, gflags, etc., are installed for the rpclib/TCP build.
- `scripts/run_local_corfu.sh` (**new file, created**): Helper to run a single-node CORFU experiment using rpclib-based `dursvr`, `shardsvr`, and `append_bench` over TCP.

## src/

- `src/CMakeLists.txt` (**existing file, modified**): Removed direct eRPC/RDMA wiring; centralized definition of `RPC_SRC`; added rpclib client/server sources for durability log and shard server; ensured `lazylogcli`, `backendcli`, and `shardsvr` all link against the new rpclib transports and common utils.
- `src/app/CMakeLists.txt` (**existing file, modified**): Updated to reflect that the app/kv server target (which depended on eRPC) is no longer built by default in the rpclib-only configuration.
- `src/benchmark/CMakeLists.txt` (**existing file, modified**): Adjusted benchmark targets to link against the rpclib-based client stack and updated dependencies accordingly.
- `src/client/CMakeLists.txt` (**existing file, modified**): Ensured client library and benchmarking binaries link in the rpclib-based transports and not eRPC.
- `src/client/benchmarking/CMakeLists.txt` (**existing file, modified**): Wired `append_bench` and other benchmarking clients to the rpclib-based `lazylogcli` and backend client library.
- `src/client/lazylog_cli.cc` (**existing file, modified**): Reworked client initialization so the durability log client uses `durlog_rpclib_cli` by default; added explicit registration (`EnsureDurabilityLogRPCLibCliRegistered`) and used `RPCFactory` to create rpclib-based transports; updated quorum/all-completed helpers.
- `src/client/lazylog_cli.h` (**existing file, modified**): Updated client interface and helper methods to work with rpclib tokens (`RPCToken`) and rpclib-backed transports; minor API cleanups.

## src/cons_log/

- `src/cons_log/CMakeLists.txt` (**existing file, modified**): Updated to remove eRPC-specific transport from the default build; added rpclib client and server transport sources for the consistency log.
- `src/cons_log/cons_log.cc` (**existing file, modified**): Swapped from eRPC durability-log client to rpclib-based `DurabilityLogRPCLibCli`; ensured the sequencing layer’s interactions with the durability log use rpclib; cleaned up configuration properties (e.g., defaulting to `durlog_rpclib_cli`).
- `src/cons_log/cons_log.h` (**existing file, modified**): Tweaked forward declarations and member layout to reflect rpclib-based transports and updated client types.
- `src/cons_log/cons_log_cli.h` (**existing file, modified**): Updated client-side consistency-log interface to be compatible with the rpclib-based transports and tokens.
- `src/cons_log/cons_log_erpc_cli.cc` (**existing file, removed**): Legacy eRPC consistency-log client; removed as part of the rpclib migration.
- `src/cons_log/cons_log_erpc_cli.h` (**existing file, removed**): Header for the legacy eRPC consistency-log client; removed along with the implementation.
- `src/cons_log/cons_log_rpclib_cli.cc` (**new file, created**): rpclib-based consistency-log client implementation; implements RPC calls to cons_log over TCP via rpclib.
- `src/cons_log/cons_log_rpclib_cli.h` (**new file, created**): Declaration of the rpclib-based consistency-log client, used by the sequencer/cons_svr.
- `src/cons_log/cons_svr.cc` (**existing file, modified**): Changed default server transport to `conslog_rpclib_svr` and used `RPCFactory::CreateSvrRPCTransport`; ensured proper shutdown via `RPCTransport::Stop`.
- `src/cons_log/erpc_cl_transport.cc` (**existing file, removed**): Legacy eRPC client transport implementation; deleted in favor of the rpclib-based transport.
- `src/cons_log/erpc_cl_transport.h` (**existing file, removed**): Header for the legacy eRPC transport; deleted with the implementation.
- `src/cons_log/rpclib_cl_transport.cc` (**new file, created**): rpclib-based client transport for the consistency log; implements the actual RPC calls on top of rpclib.
- `src/cons_log/rpclib_cl_transport.h` (**new file, created**): Header for the rpclib-based consistency-log client transport.

## src/cons_log/storage/

- `src/cons_log/storage/CMakeLists.txt` (**existing file, modified**): Added rpclib shard client/server sources; ensured `backendcli` and `shardsvr` link against `RPC_SRC` and utility sources; removed direct eRPC transport dependencies from the default build.
- `src/cons_log/storage/naive_backend.cc` (**existing file, modified**): Switched to `ShardClientRPCLib` for shard RPCs; integrated with `RPCFactory` and `EnsureShardClientRPCLibRegistered`; adapted async append/read/update paths to use rpclib tokens; added simple polling (`waitForAllShards`) using the new transport.
- `src/cons_log/storage/naive_backend.h` (**existing file, modified**): Declared the rpclib-based backend state (`std::unordered_map<int, std::shared_ptr<ShardClientInterface>> shard_clients_`); added `#include <memory>` and `#include <unordered_map>` for Linux portability.
- `src/cons_log/storage/rpclib_shard_server.cc` (**new file, created**): Implemented a shard server using rpclib; accepts RPCs and forwards to `ShardServer`’s buffer-based handlers; manages server lifecycle via `RPCTransport`.
- `src/cons_log/storage/rpclib_shard_server.h` (**new file, created**): Declaration of `RPCLibShardServer`, the rpclib-based shard server transport.
- `src/cons_log/storage/shard_client.cc` (**existing file, removed**): Legacy shard client implementation (non-rpclib); removed and replaced by the rpclib-specific client.
- `src/cons_log/storage/shard_client.h` (**existing file, removed**): Header for the legacy shard client; removed with the implementation.
- `src/cons_log/storage/shard_client_interface.h` (**new file, created**): Abstraction that the rpclib shard client implements; enables backend code to be transport-agnostic.
- `src/cons_log/storage/shard_client_rpclib.cc` (**new file, created**): Implemented `ShardClientRPCLib`, the rpclib-based shard client; implemented append, replicate, read, and update RPCs over rpclib with an 8MB max message size (to match old eRPC constraints).
- `src/cons_log/storage/shard_client_rpclib.h` (**new file, created**): Header for `ShardClientRPCLib`, plus `EnsureShardClientRPCLibRegistered` hook for `RPCFactory`.
- `src/cons_log/storage/shard_server.cc` (**existing file, modified**): Storage logic and buffer-based handlers used by the rpclib shard server; reworked for rpclib usage and added caching logic; added `std::unordered_map`-based caches and metrics; Linux fix: explicit `#include <unordered_map>`.
- `src/cons_log/storage/shard_server.h` (**existing file, modified**): Declaration of `ShardServer` and its static state (backups map, caches, metrics); expanded to work cleanly with rpclib; Linux fix: added `#include <unordered_map>`.
- `src/cons_log/storage/shard_server_wo_opt.cc` (**existing file, removed**): Non-optimized shard server variant; removed as part of simplifying the rpclib-based storage path.
- `src/cons_log/storage/shard_server_wo_opt.h` (**existing file, removed**): Header for the non-optimized shard server; removed with the implementation.
- `src/cons_log/storage/shard_svr.cc` (**existing file, modified**): Main entrypoint for the shard server binary; now configures `server.rpc_transport=shard_rpclib_svr` by default and uses `RPCFactory::CreateSvrRPCTransport`.
- `src/cons_log/storage/shard_svr_wo_opt.cc` (**existing file, removed**): Entry for the non-optimized shard server; removed alongside the non-optimized implementation.

## src/dur_log/

- `src/dur_log/CMakeLists.txt` (**existing file, modified**): Added rpclib durability-log transport sources to the build; removed eRPC from the default configuration while keeping rpclib variants active.
- `src/dur_log/dur_log.cc` (**existing file, modified**): Internal durability-log logic updated to work with the new rpclib client/server transport configuration; minor refactors around RPC usage.
- `src/dur_log/dur_log_erpc_cli.cc` (**existing file, removed**): Legacy eRPC-based durability-log client; removed in favor of the rpclib client.
- `src/dur_log/dur_log_erpc_cli.h` (**existing file, removed**): Header for the legacy eRPC durability-log client; removed with the implementation.
- `src/dur_log/dur_log_rpclib_cli.cc` (**new file, created**): rpclib-based durability-log client implementation; implements append, read, delete, and metadata RPCs over TCP.
- `src/dur_log/dur_log_rpclib_cli.h` (**new file, created**): Header for `DurabilityLogRPCLibCli`; adds `EnsureDurabilityLogRPCLibCliRegistered` so the client is registered with `RPCFactory`.
- `src/dur_log/dur_svr.cc` (**existing file, modified**): Durability-log server main; now uses `RPCFactory` to create a rpclib server transport (`durlog_rpclib_svr`) and runs until `RPCTransport::Stop()` is invoked.
- `src/dur_log/erpc_dl_transport.cc` (**existing file, removed**): Legacy eRPC durability-log transport implementation; removed as part of the rpclib migration.
- `src/dur_log/erpc_dl_transport.h` (**existing file, removed**): Header for the legacy eRPC durability-log transport; removed with the implementation.
- `src/dur_log/rpclib_dl_transport.cc` (**existing file, modified**): rpclib-based durability-log transport implementation used by `DurabilityLogRPCLibCli` and `dursvr`; adjusted to match the new factory and configuration.
- `src/dur_log/rpclib_dl_transport.h` (**existing file, modified**): Header for rpclib durability-log transport; updated declarations to match the implementation and factory usage.

## src/rpc/

- `src/rpc/CMakeLists.txt` (**existing file, modified**): Ensured `RPC_SRC` is linked into `dursvr` and other relevant targets via rpclib; removed eRPC-only assumptions.
- `src/rpc/erpc_transport.cc` (**existing file, removed**): Legacy eRPC transport implementation; removed now that rpclib is the only supported transport in this branch.
- `src/rpc/erpc_transport.h` (**existing file, removed**): Header for the legacy eRPC transport; removed with the implementation.
- `src/rpc/log_entry.h` (**existing file, modified**): Adjusted log-entry serialization/deserialization helpers to be compatible with rpclib usage and GCC on Linux.
- `src/rpc/rpc_factory.h` (**existing file, modified**): Extended `RPCFactory` to register and create rpclib transports (`durlog_rpclib_cli`, `durlog_rpclib_svr`, `shard_rpclib`, `shard_rpclib_svr`, `conslog_rpclib_svr`); removed references to the eRPC factory entries.
- `src/rpc/transport.h` (**existing file, modified**): Clarified the transport interface; documented `DoProgress` semantics; ensured compatibility with rpclib-based implementations.

## src/utils/

- `src/utils/CMakeLists.txt` (**existing file, modified**): Ensured utility sources (e.g., properties, sequencer, timer) are linked into new rpclib-based binaries (dursvr, shardsvr, backendcli, lazylogcli).
- `src/utils/properties.cc` (**existing file, modified**): Fixed Linux build by explicitly including `<vector>` for `std::vector`; no functional logic change beyond include correction.
- `src/utils/properties.h` (**existing file, modified**): Same as above—added `#include <vector>` and kept the public API unchanged.

## tst/

- `tst/CMakeLists.txt` (**existing file, modified**): Updated test build wiring to account for rpclib-based transports and the updated library layout.

---

## High Level Major Changes

- Durability log
  - Swapped the durability log client and server from eRPC to rpclib by introducing `DurabilityLogRPCLibCli` and `rpclib_dl_transport`, and updating `dur_svr` to use a rpclib server transport.
  - Removed the old eRPC durability-log client/transport and kept the core durability-log logic (`dur_log.cc`) while adapting it to the new transport layer.

- Consistency log 
  - Replaced the eRPC-based consistency-log client with a rpclib-based implementation (`cons_log_rpclib_cli` + `rpclib_cl_transport`), and updated `cons_svr` to run on a rpclib server transport.
  - Simplified the control path so all sequencing-layer communication with the durability log and shards uses `RPCFactory`-created rpclib transports.

- Shard storage
  - Introduced a transport abstraction (`ShardClientInterface`) and a concrete rpclib implementation (`ShardClientRPCLib` + `rpclib_shard_server`), then removed the older shard client/server variants tied to eRPC.
  - Updated `ShardServer` and `shard_svr.cc` to use rpclib-based RPCs and to encapsulate on-disk storage, caching, and replication behind buffer-based handlers.
  - Adjusted the naive backend to speak only to `ShardClientInterface` implementations (defaulting to the rpclib client) and added missing standard-library includes needed for Linux builds.

- RPC core
  - Extended `RPCFactory` and `RPCTransport` to register and create the new rpclib transports for durability log, consistency log, and shard servers, and removed the eRPC transport implementation.
  - Tweaked `log_entry` helpers so that serialization/deserialization works cleanly with rpclib and compiles across compilers.

---

