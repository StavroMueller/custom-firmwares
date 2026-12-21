#!/bin/bash
# Cross-build nib for the Paper Pro with reMarkable's ferrari SDK.
#
#   NIB_SDK=/path/to/sdk scripts/build-device.sh [build-dir]
#
# NIB_SDK is the directory the SDK installer was given with -d (it holds
# environment-setup-cortexa53-crypto-remarkable-linux). Get the installer from
# https://developer.remarkable.com/links and match it to the tablet's OS version.
set -euo pipefail
cd "$(dirname "$0")/.."

: "${NIB_SDK:?set NIB_SDK to the installed ferrari SDK directory}"
BUILD="${1:-build-device}"

# The SDK's setup script refuses to run with LD_LIBRARY_PATH set.
unset LD_LIBRARY_PATH
# shellcheck disable=SC1090
source "$NIB_SDK"/environment-setup-*
# It exports CMAKE_TOOLCHAIN_FILE, which cmake picks up from the environment.

cmake -B "$BUILD" -G Ninja -DNIB_DEVICE=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo .
cmake --build "$BUILD"
echo "built: $BUILD/nib-scribble $BUILD/nib-record"
