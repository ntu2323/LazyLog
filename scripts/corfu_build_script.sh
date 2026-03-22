#!/usr/bin/env bash
# Deploy key placeholder is replaced by create_remote_corfu_cluster.py before upload.
# Run on the VM as: bash ~/build_script

if [ -z "${BASH_VERSION:-}" ]; then
  exec /usr/bin/env bash "$0" "$@"
fi

set -euo pipefail

LOGFILE="${HOME}/lazylog_remote_cluster_build.log"
exec > >(tee -a "$LOGFILE") 2>&1

echo "=== lazylog cluster remote build started at $(date -Iseconds) ==="
echo "=== log: $LOGFILE ==="

mkdir -p ~/.ssh
chmod 700 ~/.ssh
cat > ~/.ssh/id_ed25519 << 'EOF_SSH_KEY'
___LAZYLOG_SSH_PRIVATE_KEY___
EOF_SSH_KEY
chmod 600 ~/.ssh/id_ed25519

ssh-keyscan github.com >> ~/.ssh/known_hosts 2>/dev/null || true

export DEBIAN_FRONTEND=noninteractive
sudo apt-get update -qq && sudo apt-get install -y -qq git

if [ -d "${HOME}/LazyLog-Artifact" ]; then
  cd "${HOME}/LazyLog-Artifact"
  git fetch --all || true
else
  git clone git@github.com:ntu2323/LazyLog.git "${HOME}/LazyLog-Artifact"
  cd "${HOME}/LazyLog-Artifact"
fi

git submodule update --init --recursive
bash scripts/deps.sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCORFU=ON
cmake --build build --target dursvr shardsvr append_bench -j

echo "=== lazylog cluster remote build finished at $(date -Iseconds) ==="
