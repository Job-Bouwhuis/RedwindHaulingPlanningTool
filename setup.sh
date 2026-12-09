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

printf 'Configuring Redwind Contract Planner...\n'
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

printf 'Building Redwind Contract Planner...\n'
cmake --build "${BUILD_DIR}" --parallel

printf 'Installing to %s...\n' "${INSTALL_PREFIX}"
cmake --install "${BUILD_DIR}"

DESKTOP_SOURCE="${INSTALL_PREFIX}/share/applications/redwind-contract-planner.desktop"
XDG_DATA_HOME="${XDG_DATA_HOME:-${HOME}/.local/share}"
APPLICATIONS_DIR="${XDG_DATA_HOME}/applications"
DESKTOP_TARGET="${APPLICATIONS_DIR}/redwind-contract-planner.desktop"

if [[ ! -f "${DESKTOP_SOURCE}" ]]; then
    printf 'The installed desktop entry was not found at %s.\n' "${DESKTOP_SOURCE}" >&2
    exit 1
fi
if [[ "${XDG_DATA_HOME}" != /* ]]; then
    printf 'XDG_DATA_HOME must be an absolute path.\n' >&2
    exit 1
fi

mkdir -p "${APPLICATIONS_DIR}"
if [[ "${DESKTOP_SOURCE}" != "${DESKTOP_TARGET}" ]]; then
    cp "${DESKTOP_SOURCE}" "${DESKTOP_TARGET}"
fi
chmod 644 "${DESKTOP_TARGET}"
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${APPLICATIONS_DIR}" || true
fi
if command -v kbuildsycoca6 >/dev/null 2>&1; then
    kbuildsycoca6 --noincremental || printf 'KDE launcher cache refresh failed; log out and back in to refresh it.\n' >&2
elif command -v kbuildsycoca5 >/dev/null 2>&1; then
    kbuildsycoca5 --noincremental || printf 'KDE launcher cache refresh failed; log out and back in to refresh it.\n' >&2
fi

printf '\nInstallation complete.\n'
printf 'Launch from your desktop application menu or run:\n'
printf '  %s/bin/redwind_contract_planner\n' "${INSTALL_PREFIX}"
printf 'Desktop launcher installed at:\n'
printf '  %s\n' "${DESKTOP_TARGET}"
