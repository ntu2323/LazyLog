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
import concurrent.futures
import importlib.util
import os
import subprocess
import sys
import tempfile
import time
from typing import Dict

import deploy_vm

_SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
_CORFU_BUILD_SCRIPT = os.path.join(_SCRIPT_DIR, "corfu_build_script.sh")
_SSH_KEY_PLACEHOLDER = "___LAZYLOG_SSH_PRIVATE_KEY___"


def _ssh_common_opts() -> list[str]:
    return ["-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null"]


def _scp_build_script(local_path: str, ssh_user: str, ssh_key: str | None, host_ip: str) -> None:
    cmd = ["scp", *_ssh_common_opts()]
    if ssh_key:
        cmd.extend(["-i", ssh_key])
    cmd.extend([local_path, f"{ssh_user}@{host_ip}:~/build_script"])
    subprocess.run(cmd, check=True, capture_output=True, text=True)


def _load_rendered_build_script(ssh_private_key: str) -> str:
    if not os.path.isfile(_CORFU_BUILD_SCRIPT):
        sys.exit(f"Missing {_CORFU_BUILD_SCRIPT}")
    with open(_CORFU_BUILD_SCRIPT, encoding="utf-8") as f:
        template = f.read()
    if _SSH_KEY_PLACEHOLDER not in template:
        sys.exit(f"{_CORFU_BUILD_SCRIPT} must contain placeholder {_SSH_KEY_PLACEHOLDER}")
    return template.replace(_SSH_KEY_PLACEHOLDER, ssh_private_key)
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


def _wait_for_ssh(
    host: str,
    ssh_user: str,
    ssh_key: str | None,
    timeout_sec: int = 120,
    interval_sec: int = 5,
) -> bool:
    """Return True once SSH to host succeeds, False if timeout is reached."""
    deadline = time.monotonic() + timeout_sec
    ssh_base = [
        "ssh",
        "-o",
        "StrictHostKeyChecking=no",
        "-o",
        "UserKnownHostsFile=/dev/null",
        "-o",
        "ConnectTimeout=5",
        f"{ssh_user}@{host}",
        "exit",
        "0",
    ]
    if ssh_key:
        ssh_base = ssh_base[:1] + ["-i", ssh_key] + ssh_base[1:]
    while time.monotonic() < deadline:
        r = subprocess.run(ssh_base, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if r.returncode == 0:
            return True
        time.sleep(interval_sec)
    return False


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

    # Wait for SSH to be available on all VMs (GCE reports "running" before sshd is up).
    print("\nWaiting for SSH to become available on all VMs (up to 2 min per host)...")
    ssh_timeout = 120
    ssh_interval = 5
    with concurrent.futures.ThreadPoolExecutor(max_workers=len(roles)) as ex:
        futures = {
            ex.submit(
                _wait_for_ssh,
                hosts[role],
                args.ssh_user,
                args.ssh_key or None,
                ssh_timeout,
                ssh_interval,
            ): role
            for role in roles
        }
        for fut in concurrent.futures.as_completed(futures):
            role = futures[fut]
            try:
                if not fut.result():
                    sys.exit(
                        f"SSH to {role} ({hosts[role]}) did not become available within {ssh_timeout}s. "
                        "Check the VM and firewall (port 22)."
                    )
            except Exception as e:
                sys.exit(f"Error waiting for SSH to {role} ({hosts[role]}): {e}")
    print("  All VMs are reachable via SSH.")

    # Build on each VM: clone (or reuse) the repo and build CORFU targets remotely.
    print(
        "\nSetting up LazyLog-Artifact and building CORFU binaries on each VM "
        "(this runs git clone / deps.sh / cmake / make remotely, in parallel)."
    )

    # Render corfu_build_script.sh (inject deploy key), copy to each VM as ~/build_script, then run it.
    rendered = _load_rendered_build_script(ssh_private_key)
    with tempfile.NamedTemporaryFile(mode="w", delete=False, suffix=".sh", encoding="utf-8") as tf:
        tf.write(rendered)
        local_script = tf.name

    print("\nCopying corfu_build_script.sh to each VM as ~/build_script ...")
    try:

        def _scp_one(role_ip: tuple[str, str]) -> None:
            role, ip = role_ip
            _scp_build_script(local_script, args.ssh_user, args.ssh_key or None, ip)

        with concurrent.futures.ThreadPoolExecutor(max_workers=len(roles)) as ex:
            list(ex.map(_scp_one, [(r, hosts[r]) for r in roles]))
    except subprocess.CalledProcessError as e:
        os.unlink(local_script)
        sys.exit(
            f"scp to ~/build_script failed:\n"
            f"stdout:\n{e.stdout}\nstderr:\n{e.stderr}"
        )
    finally:
        try:
            os.unlink(local_script)
        except OSError:
            pass

    # Launch remote build on all roles concurrently (runs ~/build_script).
    procs: list[tuple[str, str, subprocess.Popen]] = []
    for role in roles:
        ip = hosts[role]
        ssh_target = f"{args.ssh_user}@{ip}"
        ssh_cmd = ["ssh", *_ssh_common_opts()]
        if args.ssh_key:
            ssh_cmd.extend(["-i", args.ssh_key])
        ssh_cmd.append(ssh_target)

        full_cmd = ssh_cmd + ["bash ~/build_script"]
        print(f"  [{role}] running ~/build_script on {ip} (started in background) ...")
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

