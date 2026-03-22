#!/usr/bin/env python3
"""
Remote CORFU run: same as run_local_corfu.sh but each component runs on a separate host.

Requires: LazyLog built with -DCORFU=ON on every host; SSH access to all hosts.

Usage:
  python scripts/run_remote_corfu.py --hosts DUR_HOST,SHARD0_HOST,SHARD1_HOST,SHARD2_HOST,CLIENT_HOST [--runtime 10]
  # Or specify hosts separately:
  python scripts/run_remote_corfu.py --dur DUR --shard0 S0 --shard1 S1 --shard2 S2 --client CLIENT

Each host must have the repo built under the same path (default on each VM: ~/LazyLog-Artifact). Override with --remote-repo if needed. Do not rely on LAZYLOG_REPO from your laptop — that path is local only.
"""

import argparse
import os
import signal
import subprocess
import sys
import time

# Optional static host mapping for GCP / remote runs.
# Fill this dictionary with external IPs (or hostnames) for each role.
# Example (paste from create_remote_corfu_cluster.py output):
# HOSTS = {
#     "dur": "X.X.X.X",
#     "shard0": "Y.Y.Y.Y",
#     "shard1": "Z.Z.Z.Z",
#     "shard2": "A.A.A.A",
#     "client": "B.B.B.B",
# }
HOSTS: dict[str, str] = {}

# Ports (must match run_local_corfu.sh)
DUR_PORT = 31850
SHARD0_PORT = 31860
SHARD1_PORT = 31862
SHARD2_PORT = 31864
CLIENT_PORT = 31851


def ssh_cmd(
    host: str,
    command: str,
    ssh_user: str,
    ssh_key: str | None,
    wait: bool = True,
    echo: bool = False,
) -> subprocess.Popen | None:
    """Run command on host via SSH. If wait=False, return the Popen; else wait and return None."""
    base = ["ssh", "-o", "StrictHostKeyChecking=no", "-o", "ConnectTimeout=10"]
    if ssh_key:
        base.extend(["-i", ssh_key])
    target = f"{ssh_user}@{host}" if ssh_user else host
    full = base + [target, command]
    p = subprocess.Popen(full, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if wait:
        out, err = p.communicate()
        if p.returncode != 0:
            raise RuntimeError(f"SSH {host}: {err or out or 'non-zero exit'}")
        if echo:
            if out:
                print(out, end="")
            if err:
                print(err, end="", file=sys.stderr)
        return None
    return p


def remote_run_background(host: str, command: str, ssh_user: str, ssh_key: str | None) -> None:
    """Start command in background on remote host (nohup; stdout/stderr to ~/output.txt).

    The full command is run under ``bash -c "..."`` so ``nohup`` applies to the whole
    ``cd && server`` pipeline. (Plain ``nohup cd ... && binary`` only nohups ``cd``, not the server.)
    """
    escaped = command.replace('"', '\\"')
    remote_cmd = f'nohup bash -c "{escaped}" </dev/null >>$HOME/output.txt 2>&1 &'
    ssh_cmd(host, remote_cmd, ssh_user, ssh_key, wait=True)


def remote_kill(host: str, binary_name: str, ssh_user: str, ssh_key: str | None) -> None:
    """Kill processes with given binary name on remote host."""
    ssh_cmd(host, f"pkill -f '{binary_name}' || true", ssh_user, ssh_key, wait=True)


def main() -> None:
    ap = argparse.ArgumentParser(
        description="Run minimal CORFU (dur + 3 shards + client) on remote hosts.\n"
                    "You can either:\n"
                    "  - Pass hosts via --hosts / per-role flags, or\n"
                    "  - Populate the HOSTS dict at the top of this file."
    )
    ap.add_argument("--runtime", type=int, default=10, help="Benchmark runtime in seconds (default 10)")
    ap.add_argument(
        "--server-warmup",
        type=int,
        default=20,
        help="Seconds to wait after all servers start before running the client (default 20). "
             "Increase if you see RPC timeouts while servers are still initializing.",
    )
    ap.add_argument("--repo-path", type=str, default=os.environ.get("LAZYLOG_REPO", ""),
                    help="Local path on this machine only (e.g. LAZYLOG_REPO). Not used for SSH paths.")
    ap.add_argument("--remote-repo", type=str, default="",
                    help="Path to LazyLog-Artifact on each remote host (default: $HOME/LazyLog-Artifact on the VM).")
    ap.add_argument("--ssh-user", type=str, default=os.environ.get("SSH_USER", ""),
                    help="SSH username (or set SSH_USER)")
    ap.add_argument("--ssh-key", type=str, default=os.environ.get("SSH_KEY_FILE", ""),
                    help="Path to SSH private key (or set SSH_KEY_FILE)")
    ap.add_argument("--hosts", type=str,
                    help="Comma-separated: DUR_HOST,SHARD0_HOST,SHARD1_HOST,SHARD2_HOST,CLIENT_HOST")
    ap.add_argument("--dur-host", type=str, default="", help="Durability log server host")
    ap.add_argument("--shard0-host", type=str, default="", help="Primary shard host")
    ap.add_argument("--shard1-host", type=str, default="", help="Backup shard 1 host")
    ap.add_argument("--shard2-host", type=str, default="", help="Backup shard 2 host")
    ap.add_argument("--client-host", type=str, default="", help="Client (append_bench) host")
    args = ap.parse_args()

    # Host selection priority:
    #  1) --hosts
    #  2) all per-role flags
    #  3) HOSTS dict at top of file
    if args.hosts:
        hosts = [h.strip() for h in args.hosts.split(",")]
        if len(hosts) != 5:
            ap.error("--hosts must be exactly 5 comma-separated hostnames: DUR,SHARD0,SHARD1,SHARD2,CLIENT")
        dur_host, shard0_host, shard1_host, shard2_host, client_host = hosts
    elif args.dur_host and args.shard0_host and args.shard1_host and args.shard2_host and args.client_host:
        dur_host = args.dur_host
        shard0_host = args.shard0_host
        shard1_host = args.shard1_host
        shard2_host = args.shard2_host
        client_host = args.client_host
    else:
        required_keys = ["dur", "shard0", "shard1", "shard2", "client"]
        missing = [k for k in required_keys if k not in HOSTS]
        if missing:
            ap.error(
                "No hosts specified via CLI and HOSTS dict is incomplete.\n"
                f"Missing keys in HOSTS: {', '.join(missing)}.\n"
                "Populate HOSTS at the top of run_remote_corfu.py (e.g. by pasting the dict from "
                "create_remote_corfu_cluster.py) or pass hosts via CLI."
            )
        dur_host = HOSTS["dur"]
        shard0_host = HOSTS["shard0"]
        shard1_host = HOSTS["shard1"]
        shard2_host = HOSTS["shard2"]
        client_host = HOSTS["client"]

    if not args.ssh_user:
        sys.exit("Set --ssh-user or SSH_USER environment variable.")

    # Never use local --repo-path / LAZYLOG_REPO for remote "cd" (e.g. /Users/... breaks on Linux VMs).
    repo = args.remote_repo or "${HOME}/LazyLog-Artifact"
    build = f"{repo}/build"

    def b(path: str) -> str:
        return f"{build}/{path}"

    def cleanup() -> None:
        print("Stopping remote servers...")
        for host, name in [
            (dur_host, "dursvr"),
            (shard0_host, "shardsvr"),
            (shard1_host, "shardsvr"),
            (shard2_host, "shardsvr"),
        ]:
            try:
                remote_kill(host, name, args.ssh_user, args.ssh_key or None)
            except Exception as e:
                print(f"Warning: {host} cleanup: {e}", file=sys.stderr)

    def on_signal(*_) -> None:
        cleanup()
        sys.exit(130)

    signal.signal(signal.SIGINT, on_signal)
    signal.signal(signal.SIGTERM, on_signal)

    try:
        # 1) Start durability log server on dur_host
        print(f"Starting durability log on {dur_host}:{DUR_PORT}...")
        remote_run_background(
            dur_host,
            f"cd {repo} && {b('src/dur_log/dursvr')} "
            f"-p dur_log.server_uri={dur_host}:{DUR_PORT} "
            f"-p server.rpc_transport=durlog_rpclib_svr -p leader=true",
            args.ssh_user, args.ssh_key or None
        )
        time.sleep(3)

        # 2) Start primary shard on shard0_host
        print(f"Starting primary shard on {shard0_host}:{SHARD0_PORT}...")
        remote_run_background(
            shard0_host,
            f"cd {repo} && mkdir -p data && {b('src/cons_log/storage/shardsvr')} "
            f"-p shard.server_uri={shard0_host}:{SHARD0_PORT} -p shard.folder_path=./data "
            f"-p shard.num=1 -p leader=true",
            args.ssh_user, args.ssh_key or None
        )
        # 3) Start backup shards on shard1_host, shard2_host
        print(f"Starting backup shard 1 on {shard1_host}:{SHARD1_PORT}...")
        remote_run_background(
            shard1_host,
            f"cd {repo} && mkdir -p data2 && {b('src/cons_log/storage/shardsvr')} "
            f"-p shard.server_uri={shard1_host}:{SHARD1_PORT} -p shard.folder_path=./data2 -p shard.num=1",
            args.ssh_user, args.ssh_key or None
        )
        print(f"Starting backup shard 2 on {shard2_host}:{SHARD2_PORT}...")
        remote_run_background(
            shard2_host,
            f"cd {repo} && mkdir -p data3 && {b('src/cons_log/storage/shardsvr')} "
            f"-p shard.server_uri={shard2_host}:{SHARD2_PORT} -p shard.folder_path=./data3 -p shard.num=1",
            args.ssh_user, args.ssh_key or None
        )
        print(
            f"Waiting {args.server_warmup}s for servers to be ready before client "
            f"(override with --server-warmup)..."
        )
        time.sleep(args.server_warmup)

        # 4) Run append benchmark on client_host (foreground).
        # Also append client stdout/stderr to ~/output.txt on the client (same as servers use).
        print(f"Running CORFU append benchmark on {client_host} (runtime={args.runtime}s)...")
        client_cmd = (
            "set -o pipefail; "
            f"cd {repo} && {b('src/client/benchmarking/append_bench')} "
            f"-p dur_log.server_uri={dur_host}:{DUR_PORT} "
            f"-p dur_log.primary_uri={dur_host}:{DUR_PORT} "
            f"-p dur_log.client_uri={client_host}:{CLIENT_PORT} "
            f"-p shard.primary_uri={shard0_host}:{SHARD0_PORT} "
            f"-p shard.backup_uri={shard1_host}:{SHARD1_PORT} "
            f"-p shard.backup_uri_2={shard2_host}:{SHARD2_PORT} "
            f"-p shard.num=1 -p shard.id_offset=0 "
            f"-p runtime_secs={args.runtime} -p threadcount=1 "
            "2>&1 | tee -a $HOME/output.txt"
        )
        ssh_cmd(
            client_host,
            client_cmd,
            args.ssh_user,
            args.ssh_key or None,
            wait=True,
            echo=True,
        )
        print("CORFU remote run completed successfully.")
        print("\nRole to host mapping used in this run:")
        print(f"  dur log server : {dur_host}")
        print(f"  shard0 server  : {shard0_host}")
        print(f"  shard1 server  : {shard1_host}")
        print(f"  shard2 server  : {shard2_host}")
        print(f"  client machine : {client_host}")
    finally:
        cleanup()


if __name__ == "__main__":
    main()
