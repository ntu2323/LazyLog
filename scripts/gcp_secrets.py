"""
GCP secrets and configuration for automation scripts.

IMPORTANT:
- This file is meant to be edited locally and SHOULD NOT be committed with
  real credentials to a public repository.
- Treat any API keys or service account keys referenced here as secrets.
"""

# Core project configuration
PROJECT_ID = "your-gcp-project-id"
DEFAULT_REGION = "us-central1"
DEFAULT_ZONE = "us-central1-a"

# Image to use for LazyLog / CORFU experiments
# A good default is Ubuntu 22.04 LTS.
IMAGE_FAMILY = "ubuntu-2204-lts"
IMAGE_PROJECT = "ubuntu-os-cloud"

# Default machine type for CORFU nodes
MACHINE_TYPE = "e2-standard-4"

# Optional: service account email to attach to instances
SERVICE_ACCOUNT_EMAIL = "your-service-account@your-gcp-project-id.iam.gserviceaccount.com"

# Optional: path to a JSON key for the service account.
# The scripts themselves do not read this file; it is here as a convenient
# place to document where the key lives, and you can use it with:
#   gcloud auth activate-service-account --key-file SERVICE_ACCOUNT_KEY_FILE
SERVICE_ACCOUNT_KEY_FILE = "/path/to/service-account-key.json"

# SSH configuration used by run_multiple_machines.py
SSH_USERNAME = "your-ssh-username"
SSH_PRIVATE_KEY = "/path/to/ssh_private_key"  # e.g. ~/.ssh/id_rsa

# Optional network/subnet names if you want to override defaults
NETWORK = "default"
SUBNET = None  # e.g. "default" or a custom subnet name

