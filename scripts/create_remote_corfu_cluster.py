#!/usr/bin/env python3
"""
Create a minimal CORFU cluster in GCP: one VM for each role used by run_remote_corfu.py.

Roles:
  - dur    : durability log server
  - shard0 : primary shard
  - shard1 : backup shard 1
  - shard2 : backup shard 2
  - client : append benchmark client

This script uses deploy_vm.create_vm() to create the instances and prints:
  - a summary table of role -> instance name -> external IP
  - a Python dictionary you can copy-paste
  - a --hosts argument string you can pass to run_remote_corfu.py
"""

import argparse
import importlib.util
import os
import subprocess
import sys
from typing import Dict

import deploy_vm

_SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
_GCP_SECRETS_PATH = os.path.join(_SCRIPT_DIR, "secrets", "gcp_secrets.py")


def _load_gcp_secrets():
    if not os.path.isfile(_GCP_SECRETS_PATH):
        sys.exit(
            "Missing scripts/secrets/gcp_secrets.py. Create it with at least:\n"
            "  SSH_PRIVATE_KEY = \"...\""
        )
    spec = importlib.util.spec_from_file_location("gcp_secrets", _GCP_SECRETS_PATH)
    gcp_secrets = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(gcp_secrets)  # type: ignore[arg-type]
    return gcp_secrets


gcp_secrets = _load_gcp_secrets()


DEFAULT_ROLE_NAMES = {
    "dur": "lazylog-dur",
    "shard0": "lazylog-shard0",
    "shard1": "lazylog-shard1",
    "shard2": "lazylog-shard2",
    "client": "lazylog-client",
}


def create_cluster(name_prefix: str | None = None) -> Dict[str, str]:
    """Create one VM per CORFU role and return role -> external IP mapping."""
    roles = ["dur", "shard0", "shard1", "shard2", "client"]
    hosts: Dict[str, str] = {}

    for role in roles:
        if name_prefix:
            instance_name = f"{name_prefix}-{role}"
        else:
            instance_name = DEFAULT_ROLE_NAMES[role]

        print(f"Creating VM '{instance_name}' for role '{role}'...")
        ip = deploy_vm.create_vm(instance_name=instance_name)
        if not ip:
            raise SystemExit(
                f"Failed to obtain external IP for role '{role}' (instance '{instance_name}'). "
                "Check your GCP network / external IP configuration."
            )
        hosts[role] = ip

    return hosts


def main() -> None:
    ap = argparse.ArgumentParser(
        description=(
            "Create GCP VMs for a remote CORFU run, install dependencies, clone the LazyLog "
            "repo on each VM, build CORFU binaries there, and print role->IP mapping."
        )
    )
    ap.add_argument(
        "--name-prefix",
        type=str,
        default="lazylog",
        help="Prefix for instance names, e.g. PREFIX-dur, PREFIX-shard0 (default: lazylog).",
    )
    ap.add_argument(
        "--ssh-user",
        type=str,
        default=os.environ.get("SSH_USER", ""),
        help="SSH username for ssh to the VMs (or set SSH_USER).",
    )
    ap.add_argument(
        "--ssh-key",
        type=str,
        default=os.environ.get("SSH_KEY_FILE", ""),
        help="Path to SSH private key for ssh (or set SSH_KEY_FILE).",
    )
    args = ap.parse_args()

    if not args.ssh_user:
        sys.exit("Set --ssh-user or SSH_USER to allow ssh to each VM.")

    ssh_private_key = getattr(gcp_secrets, "SSH_PRIVATE_KEY", "").strip()
    if not ssh_private_key:
        sys.exit(
            "SSH_PRIVATE_KEY is missing or empty in scripts/secrets/gcp_secrets.py.\n"
            "Add an SSH key that has access to git@github.com:ntu2323/LazyLog.git."
        )

    hosts = create_cluster(name_prefix=args.name_prefix)

    roles = ["dur", "shard0", "shard1", "shard2", "client"]

    print("\nCreated CORFU cluster:")
    print("  Role    Instance name                External IP")
    print("  ----    -------------                -----------")
    for role in roles:
        inst = f"{args.name_prefix}-{role}"
        print(f"  {role:<7} {inst:<28} {hosts[role]}")

    # Build on each VM: clone (or reuse) the repo and build CORFU targets remotely.
    print(
        "\nSetting up LazyLog-Artifact and building CORFU binaries on each VM "
        "(this runs git clone / deps.sh / cmake / make remotely, in parallel)."
    )

    # Launch remote setup/build on all roles concurrently.
    procs: list[tuple[str, str, subprocess.Popen]] = []
    for role in roles:
        ip = hosts[role]
        ssh_target = f"{args.ssh_user}@{ip}"
        ssh_cmd = [
            "ssh",
            "-o",
            "StrictHostKeyChecking=no",
            "-o",
            "UserKnownHostsFile=/dev/null",
        ]
        if args.ssh_key:
            ssh_cmd.extend(["-i", args.ssh_key])
        ssh_cmd.append(ssh_target)

        remote_script = (
            "set -euo pipefail; "
            "mkdir -p ~/.ssh; chmod 700 ~/.ssh; "
            "cat > ~/.ssh/id_ed25519 << 'EOF_SSH_KEY'\n"
            f"{ssh_private_key}\n"
            "EOF_SSH_KEY\n"
            "chmod 600 ~/.ssh/id_ed25519; "
            "ssh-keyscan github.com >> ~/.ssh/known_hosts 2>/dev/null || true; "
            "if [ -d ~/LazyLog-Artifact ]; then "
            "  cd ~/LazyLog-Artifact; "
            "  git fetch --all || true; "
            "else "
            "  git clone git@github.com:ntu2323/LazyLog.git ~/LazyLog-Artifact; "
            "  cd ~/LazyLog-Artifact; "
            "fi; "
            "git submodule update --init --recursive; "
            "bash scripts/deps.sh; "
            "cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCORFU=ON; "
            "cmake --build build --target dursvr shardsvr append_bench -j"
        )

        full_cmd = ssh_cmd + [remote_script]
        print(f"  [{role}] cloning/building on {ip} (started in background) ...")
        try:
            p = subprocess.Popen(full_cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        except Exception as e:
            sys.exit(f"ssh build failed to start for role '{role}' ({ip}): {e}")
        procs.append((role, ip, p))

    # Wait for all builds and collect errors.
    any_fail = False
    for role, ip, p in procs:
        out, err = p.communicate()
        if p.returncode != 0:
            any_fail = True
            print(
                f"\nRemote setup/build FAILED for role '{role}' ({ip}):\n"
                f"stdout:\n{out}\n"
                f"stderr:\n{err}",
                file=sys.stderr,
            )

    if any_fail:
        sys.exit("One or more remote builds failed. See errors above.")

    print("\nSuccessfully prepared LazyLog-Artifact and built CORFU binaries on all VMs.")

    # Python dict the user can copy-paste into run_remote_corfu.py as HOSTS
    print("\nPython dict for run_remote_corfu.py (paste into the HOSTS variable):")
    print("HOSTS = {")
    for role in roles:
        print(f"    \"{role}\": \"{hosts[role]}\",")
    print("}")

    # Convenience --hosts string for run_remote_corfu.py
    hosts_arg = ",".join(
        [
            hosts["dur"],
            hosts["shard0"],
            hosts["shard1"],
            hosts["shard2"],
            hosts["client"],
        ]
    )
    print("\nTo run CORFU on these machines:")
    print("  # From the scripts/ directory, with SSH_USER set or use --ssh-user here and in run_remote_corfu.py")
    print(f"  python3 run_remote_corfu.py --hosts {hosts_arg} --ssh-user {args.ssh_user}")


if __name__ == "__main__":
    main()

