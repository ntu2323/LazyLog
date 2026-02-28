#!/bin/bash
# Local CORFU test: single shard with 3 replicas (primary + 2 backups)
# Requires: build with -DCORFU=ON
# Usage: ./scripts/run_local_corfu.sh [runtime_secs]

set -e
cd "$(dirname "$0")/.."
BUILD=build
RUNTIME="${1:-10}"

mkdir -p ./data ./data2 ./data3

echo "Starting durability log on 127.0.0.1:31850..."
$BUILD/src/dur_log/dursvr \
  -p dur_log.server_uri=127.0.0.1:31850 \
  -p server.rpc_transport=durlog_rpclib_svr \
  -p leader=true &
DUR_PID=$!

sleep 2

echo "Starting primary shard on 127.0.0.1:31860..."
$BUILD/src/cons_log/storage/shardsvr \
  -p shard.server_uri=127.0.0.1:31860 \
  -p shard.folder_path=./data \
  -p shard.num=1 \
  -p leader=true &
SHARD0_PID=$!

echo "Starting backup shard 1 on 127.0.0.1:31862..."
$BUILD/src/cons_log/storage/shardsvr \
  -p shard.server_uri=127.0.0.1:31862 \
  -p shard.folder_path=./data2 \
  -p shard.num=1 &
SHARD1_PID=$!

echo "Starting backup shard 2 on 127.0.0.1:31864..."
$BUILD/src/cons_log/storage/shardsvr \
  -p shard.server_uri=127.0.0.1:31864 \
  -p shard.folder_path=./data3 \
  -p shard.num=1 &
SHARD2_PID=$!

sleep 3

cleanup() {
  echo "Stopping servers..."
  kill $DUR_PID $SHARD0_PID $SHARD1_PID $SHARD2_PID 2>/dev/null || true
  wait $DUR_PID $SHARD0_PID $SHARD1_PID $SHARD2_PID 2>/dev/null || true
}
trap cleanup EXIT

echo "Running CORFU append benchmark (runtime=${RUNTIME}s)..."
$BUILD/src/client/benchmarking/append_bench \
  -p dur_log.server_uri=127.0.0.1:31850 \
  -p dur_log.primary_uri=127.0.0.1:31850 \
  -p dur_log.client_uri=127.0.0.1:31851 \
  -p shard.primary_uri=127.0.0.1:31860 \
  -p shard.backup_uri=127.0.0.1:31862 \
  -p shard.backup_uri_2=127.0.0.1:31864 \
  -p shard.num=1 \
  -p shard.id_offset=0 \
  -p runtime_secs=$RUNTIME \
  -p threadcount=1

echo "CORFU local test completed successfully."
