#!/usr/bin/env bash
set -euo pipefail

SOURCE_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${BUILD_DIR:-${SOURCE_DIR}/build/linux-release}"
INSTALL_PREFIX="${INSTALL_PREFIX:-${HOME}/.local}"
BUILD_TYPE="${BUILD_TYPE:-Release}"

if [[ "$(uname -s)" != "Linux" ]]; then
    printf 'setup.sh supports Linux only.\n' >&2
    exit 1
fi

if [[ "${EUID}" -eq 0 ]]; then
    printf 'Run setup.sh as your normal user; it installs under ~/.local and does not need root.\n' >&2
    exit 1
fi

if ! command -v cmake >/dev/null 2>&1; then
    printf 'CMake 3.21 or newer is required. Install CMake and try again.\n' >&2
    exit 1
fi

if [[ "${INSTALL_PREFIX}" != /* ]]; then
    printf 'INSTALL_PREFIX must be an absolute path.\n' >&2
    exit 1
fi

printf 'Configuring Pyro Logistics Planner...\n'
if ! cmake -S "${SOURCE_DIR}" -B "${BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" \
    -DCMAKE_INSTALL_PREFIX="${INSTALL_PREFIX}" \
    -DBUILD_TESTING=OFF; then
    printf '\nConfiguration failed. Install a C++20 compiler, CMake 3.21+, and Qt 6 Core/Widgets development files.\n' >&2
    printf 'Examples: Debian/Ubuntu: sudo apt install cmake g++ qt6-base-dev\n' >&2
    printf '          Fedora: sudo dnf install cmake gcc-c++ qt6-qtbase-devel\n' >&2
    printf '          Arch: sudo pacman -S cmake base-devel qt6-base\n' >&2
    printf 'Install the prerequisites, then rerun ./setup.sh.\n' >&2
    exit 1
fi

printf 'Building Pyro Logistics Planner...\n'
cmake --build "${BUILD_DIR}" --parallel

printf 'Installing to %s...\n' "${INSTALL_PREFIX}"
cmake --install "${BUILD_DIR}"

printf '\nInstallation complete.\n'
printf 'Launch from your desktop application menu or run:\n'
printf '  %s/bin/pyro_logistics_planner\n' "${INSTALL_PREFIX}"
