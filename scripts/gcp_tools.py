"""
Lightweight GCP helper functions for CORFU/LazyLog experiments.

This module is intentionally thin and shell-based so that it can be used
without the Python GCP SDK, relying instead on the `gcloud` CLI and the
configuration in `gcp_secrets.py`.

All functions assume that:
- `gcloud` is installed and authenticated (e.g., via `gcloud auth login`
  or `gcloud auth activate-service-account`).
- The PROJECT and default region/zone are set either in gcloud's config
  or provided via `gcp_secrets.py`.
"""

import os
import subprocess
from subprocess import PIPE, Popen
from typing import Iterable, List, Tuple

import gcp_secrets


def _run(cmd: str) -> Tuple[int, str, str]:
    """Run a shell command, returning (returncode, stdout, stderr)."""
    proc = Popen(cmd, stdout=PIPE, stderr=PIPE, shell=True, text=True)
    out, err = proc.communicate()
    return proc.returncode, out, err


def create_instance(
    instance_name: str,
    *,
    image_family: str | None = None,
    image_project: str | None = None,
    machine_type: str | None = None,
    zone: str | None = None,
    network: str | None = None,
    subnet: str | None = None,
    disk_size_gb: int = 100,
    require_external_ip: bool = True,
) -> None:
    """
    Create a single GCE instance suitable for running LazyLog / CORFU.

    This uses `gcloud compute instances create` under the hood.
    """
    image_family = image_family or gcp_secrets.IMAGE_FAMILY
    image_project = image_project or gcp_secrets.IMAGE_PROJECT
    machine_type = machine_type or gcp_secrets.MACHINE_TYPE
    zone = zone or gcp_secrets.DEFAULT_ZONE
    network = network or gcp_secrets.NETWORK

    network_flags: list[str] = [f"--network={network}"]
    if subnet:
        network_flags.append(f"--subnet={subnet}")
    if not require_external_ip:
        network_flags.append("--no-address")

    scopes = "--scopes=https://www.googleapis.com/auth/cloud-platform"

    pieces = [
        "gcloud beta compute instances create",
        instance_name,
        f"--project {gcp_secrets.PROJECT_ID}",
        f"--zone {zone}",
        f"--machine-type {machine_type}",
        f"--image-family {image_family}",
        f"--image-project {image_project}",
        f"--boot-disk-size {disk_size_gb}GB",
        scopes,
        " ".join(network_flags),
    ]
    if gcp_secrets.SERVICE_ACCOUNT_EMAIL:
        pieces.append(f"--service-account {gcp_secrets.SERVICE_ACCOUNT_EMAIL}")

    cmd = " ".join(pieces)
    code, out, err = _run(cmd)
    if code != 0:
        raise RuntimeError(f"Failed to create instance {instance_name}:\n{out}\n{err}")


def delete_instances(instance_names: Iterable[str], zone: str | None = None) -> None:
    """Delete multiple instances."""
    names = list(instance_names)
    if not names:
        return
    zone = zone or gcp_secrets.DEFAULT_ZONE
    cmd = (
        "gcloud -q compute instances delete {names} --project {project} --zone {zone}"
        .format(names=" ".join(names), project=gcp_secrets.PROJECT_ID, zone=zone)
    )
    code, out, err = _run(cmd)
    if code != 0:
        raise RuntimeError(f"Failed to delete instances {names}:\n{out}\n{err}")


def start_instances(instance_names: Iterable[str], zone: str | None = None) -> None:
    """Start multiple instances."""
    names = list(instance_names)
    if not names:
        return
    zone = zone or gcp_secrets.DEFAULT_ZONE
    cmd = (
        "gcloud compute instances start {names} --project {project} --zone {zone}"
        .format(names=" ".join(names), project=gcp_secrets.PROJECT_ID, zone=zone)
    )
    code, out, err = _run(cmd)
    if code != 0:
        raise RuntimeError(f"Failed to start instances {names}:\n{out}\n{err}")


def stop_instances(instance_names: Iterable[str], zone: str | None = None) -> None:
    """Stop multiple instances."""
    names = list(instance_names)
    if not names:
        return
    zone = zone or gcp_secrets.DEFAULT_ZONE
    cmd = (
        "gcloud compute instances stop {names} --project {project} --zone {zone}"
        .format(names=" ".join(names), project=gcp_secrets.PROJECT_ID, zone=zone)
    )
    code, out, err = _run(cmd)
    if code != 0:
        raise RuntimeError(f"Failed to stop instances {names}:\n{out}\n{err}")


def get_ips_by_name(prefix: str, zones: str | None = None) -> tuple[list[str], list[str]]:
    """
    Return (instance_names, internal_ips) for instances whose names contain `prefix`.

    `zones` can be a comma-separated list of zones or None (defaults to DEFAULT_ZONE).
    """
    zones = zones or gcp_secrets.DEFAULT_ZONE
    cmd = (
        "gcloud compute instances list "
        f"--project {gcp_secrets.PROJECT_ID} "
        f"--zones {zones}"
    )
    code, out, err = _run(cmd)
    if code != 0:
        raise RuntimeError(f"Failed to list instances:\n{out}\n{err}")

    names: List[str] = []
    ips: List[str] = []
    lines = out.splitlines()
    for line in lines:
        if not line or prefix not in line:
            continue
        tokens = line.split()
        # NAME ZONE MACHINE_TYPE PREEMPTIBLE INTERNAL_IP EXTERNAL_IP STATUS
        if len(tokens) < 5:
            continue
        name = tokens[0]
        internal_ip = tokens[4]
        names.append(name)
        ips.append(internal_ip)

    # Sort by name for stability
    if names:
        names, ips = zip(*sorted(zip(names, ips)))
        return list(names), list(ips)
    return [], []


def ssh_command(ip: str, command: str, *, username: str | None = None, extra_ssh_flags: list[str] | None = None) -> int:
    """
    Run a command on a VM via ssh.

    This uses the SSH key and username from `gcp_secrets.py` by default.
    Returns the command's exit code.
    """
    username = username or gcp_secrets.SSH_USERNAME
    extra_ssh_flags = extra_ssh_flags or []

    ssh_base = [
        "ssh",
        "-i",
        gcp_secrets.SSH_PRIVATE_KEY,
        "-o",
        "StrictHostKeyChecking=no",
    ] + extra_ssh_flags

    ssh_target = f"{username}@{ip}"
    full_cmd = ssh_base + [ssh_target, command]
    return subprocess.call(full_cmd)


def scp_to(ip: str, local_path: str, remote_path: str, *, username: str | None = None) -> int:
    """Copy a file or directory to a VM via scp."""
    username = username or gcp_secrets.SSH_USERNAME
    scp_cmd = [
        "scp",
        "-i",
        gcp_secrets.SSH_PRIVATE_KEY,
        "-o",
        "StrictHostKeyChecking=no",
        "-r",
        local_path,
        f"{username}@{ip}:{remote_path}",
    ]
    return subprocess.call(scp_cmd)


def scp_from(ip: str, remote_path: str, local_path: str, *, username: str | None = None) -> int:
    """Copy a file or directory from a VM via scp."""
    username = username or gcp_secrets.SSH_USERNAME
    scp_cmd = [
        "scp",
        "-i",
        gcp_secrets.SSH_PRIVATE_KEY,
        "-o",
        "StrictHostKeyChecking=no",
        "-r",
        f"{username}@{ip}:{remote_path}",
        local_path,
    ]
    return subprocess.call(scp_cmd)

