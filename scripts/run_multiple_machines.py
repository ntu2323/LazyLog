"""
Provision a small GCP cluster and run CORFU/LazyLog experiments on it.

This script is deliberately simpler than the original Tiga tooling. It:
- Creates N GCE instances (or reuses existing ones with a given prefix),
- Installs dependencies and builds LazyLog with CORFU enabled on each VM,
- Runs a CORFU append benchmark on each VM (using run_local_corfu.sh).

Prerequisites:
- `gcloud` CLI installed and authenticated for the project in `gcp_secrets.py`.
- SSH access to instances using the username/key in `gcp_secrets.py`.
"""

import argparse
import time
from typing import List

import gcp_secrets
import gcp_tools


LAZYLOG_REPO = "https://github.com/ntu2323/LazyLog.git"


def provision_instances(prefix: str, count: int, zone: str | None = None) -> tuple[List[str], List[str]]:
    """
    Ensure `count` instances with names `{prefix}-{i}` exist and return (names, ips).

    If some instances already exist, they are reused.
    """
    zone = zone or gcp_secrets.DEFAULT_ZONE

    existing_names, existing_ips = gcp_tools.get_ips_by_name(prefix, zones=zone)
    existing_set = set(existing_names)

    target_names = [f"{prefix}-{i}" for i in range(count)]

    # Create missing instances
    for name in target_names:
        if name in existing_set:
            continue
        print(f"[provision] Creating instance {name} in {zone}")
        gcp_tools.create_instance(name, zone=zone)

    # Wait a bit for instances to boot and get IPs
    print("[provision] Waiting for instances to become ready...")
    time.sleep(30)

    # Re-query IPs
    names, ips = gcp_tools.get_ips_by_name(prefix, zones=zone)
    name_to_ip = dict(zip(names, ips))
    ordered_ips = [name_to_ip[n] for n in target_names]
    return target_names, ordered_ips


def remote_setup_and_build(ip: str, runtime_secs: int) -> None:
    """
    On a single VM:
    - Clone LazyLog (if not present),
    - Install deps,
    - Build with CORFU=ON,
    - Run a local CORFU benchmark.
    """
    print(f"[setup] Configuring LazyLog on {ip}")
    # Clone repo if missing
    clone_cmd = f"""
        set -e
        if [ ! -d LazyLog-Artifact ]; then
          git clone {LAZYLOG_REPO} --recursive
        fi
    """
    gcp_tools.ssh_command(ip, clone_cmd)

    # Install dependencies and build
    build_cmd = f"""
        set -e
        cd LazyLog-Artifact
        sudo apt-get update
        sudo apt-get install -y build-essential git
        cd scripts && bash deps.sh && cd ..
        cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCORFU=ON
        cmake --build build --target dursvr shardsvr append_bench -j
        ./scripts/run_local_corfu.sh {runtime_secs}
    """
    gcp_tools.ssh_command(ip, build_cmd)


def main() -> None:
    parser = argparse.ArgumentParser(description="Provision GCP VMs and run CORFU/LazyLog.")
    parser.add_argument(
        "--prefix",
        type=str,
        default="lazylog-corfu-node",
        help="Instance name prefix (instances will be prefix-0, prefix-1, ...).",
    )
    parser.add_argument(
        "--count",
        type=int,
        default=1,
        help="Number of instances to provision.",
    )
    parser.add_argument(
        "--zone",
        type=str,
        default=gcp_secrets.DEFAULT_ZONE,
        help="GCP zone for the instances.",
    )
    parser.add_argument(
        "--runtime-secs",
        type=int,
        default=10,
        help="Runtime (seconds) to pass to run_local_corfu.sh on each VM.",
    )
    parser.add_argument(
        "--no-create",
        action="store_true",
        help="Do not create instances, only reuse existing ones with the given prefix.",
    )
    args = parser.parse_args()

    prefix = args.prefix
    zone = args.zone

    if args.no_create:
        print(f"[main] Reusing existing instances with prefix '{prefix}' in zone {zone}")
        names, ips = gcp_tools.get_ips_by_name(prefix, zones=zone)
        if not names:
            raise SystemExit(f"No instances found with prefix '{prefix}' in zone {zone}")
    else:
        names, ips = provision_instances(prefix, args.count, zone=zone)

    print("[main] Instances:")
    for name, ip in zip(names, ips):
        print(f"  {name}\t{ip}")

    # Setup and run CORFU locally on each VM (in sequence for simplicity)
    for ip in ips:
        remote_setup_and_build(ip, args.runtime_secs)


if __name__ == "__main__":
    main()

