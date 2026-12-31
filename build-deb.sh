#!/bin/sh
# Makes the package for Debian, Ubuntu, Linux Mint and similar systems, in build-release.
# Arguments go to CMake, which remembers them for the next time, for example:
#   ./build-deb.sh -DRASTRALO_MAINTAINER="Name <address>"
set -e
cd "$(dirname "$0")"

cmake -S source -B build-release -DCMAKE_BUILD_TYPE=Release -DRASTRALO_BUILD_TESTS=OFF "$@"
cmake --build build-release -j "$(nproc)"
(cd build-release && cpack)

package=$(ls -t build-release/rastralo_*.deb | head -n 1)
echo
echo "To install it: sudo apt install \"$PWD/$package\""
