#!/usr/bin/env bash
set -euo pipefail

# Cross-compile CoNetbook for Windows 7 x86 (Client) and Windows 11 x64 (Host) using MinGW-w64.
# Prerequisites on Ubuntu/Debian:
#   sudo apt-get install gcc-mingw-w64-i686 g++-mingw-w64-i686 gcc-mingw-w64-x86-64 g++-mingw-w64-x86-64

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST_DIR="${ROOT_DIR}/dist"
mkdir -p "${DIST_DIR}/win7-x86-client" "${DIST_DIR}/win11-x64-host"

echo "[1/2] Building Windows 7 x86 Client (CoNetbookClient.exe)..."
i686-w64-mingw32-g++ -std=c++17 -O2 -march=pentium4 -msse2 -mfpmath=sse \
    -D_WIN32_WINNT=0x0601 -static -static-libgcc -static-libstdc++ \
    "${ROOT_DIR}/client/main.cpp" "${ROOT_DIR}/networking/UdpSocket.cpp" \
    -I"${ROOT_DIR}" \
    -lws2_32 -lwinmm -lopengl32 -lgdi32 -luser32 \
    -o "${DIST_DIR}/win7-x86-client/CoNetbookClient.exe"

echo "[2/2] Building Windows 11 x64 Host (CoNetbookHost.exe)..."
x86_64-w64-mingw32-g++ -std=c++17 -O2 \
    -D_WIN32_WINNT=0x0601 -static -static-libgcc -static-libstdc++ \
    "${ROOT_DIR}/host/main.cpp" "${ROOT_DIR}/networking/UdpSocket.cpp" \
    -I"${ROOT_DIR}" \
    -lws2_32 -lwinmm -lgdi32 -luser32 \
    -o "${DIST_DIR}/win11-x64-host/CoNetbookHost.exe"

echo "Done! Portable packages created in:"
echo "  - ${DIST_DIR}/win7-x86-client/CoNetbookClient.exe"
echo "  - ${DIST_DIR}/win11-x64-host/CoNetbookHost.exe"
