# Dependencies for LazyLog - cross-platform (Linux/Ubuntu and macOS)
set -e

case "$(uname -s)" in
  Linux*)
    if [ -f /etc/debian_version ]; then
      echo "Installing dependencies via apt (Debian/Ubuntu)..."
      sudo apt-get update
      # build-essential provides g++, make, etc.
      sudo apt-get install -y \
        build-essential \
        git \
        libnuma-dev \
        librdkafka-dev \
        libboost-all-dev \
        libssl-dev \
        libcrypto++-dev \
        libgflags-dev \
        cmake
    elif [ -f /etc/redhat-release ] || [ -f /etc/fedora-release ]; then
      echo "Installing dependencies via dnf (Fedora/RHEL)..."
      # gcc-c++ provides g++, and make is needed for builds.
      sudo dnf install -y \
        gcc-c++ \
        make \
        git \
        numactl-devel \
        librdkafka-devel \
        boost-devel \
        openssl-devel \
        cryptopp-devel \
        gflags-devel \
        cmake
    else
      echo "Unsupported Linux distribution. Please install manually: librdkafka-dev, libboost-all-dev, libssl-dev, libgflags-dev, cmake"
      exit 1
    fi
    ;;
  Darwin*)
    echo "Installing dependencies via Homebrew (macOS)..."
    if ! command -v brew &>/dev/null; then
      echo "Homebrew not found. Install from https://brew.sh"
      exit 1
    fi
    brew install \
      rdkafka \
      boost \
      openssl \
      gflags \
      cmake
    # Note: libnuma (numactl) is Linux-only; macOS does not use NUMA.
    # libcrypto++ optional; OpenSSL provides crypto for this build.
    echo ""
    echo "macOS: If CMake fails to find packages, try:"
    echo "  cmake -S . -B build -DCMAKE_PREFIX_PATH=\"\$(brew --prefix)\" ..."
    ;;
  *)
    echo "Unsupported OS: $(uname -s). Please install dependencies manually."
    exit 1
    ;;
esac

echo "Dependencies installed successfully."
