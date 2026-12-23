#!/usr/bin/env bash
# Build a P2Pool release binary: curl, libuv and libzmq from the submodules, linked statically. Run it in a clean clone
# made with --recursive. The steps are upstream's (scripts/release); this one uses the system's own compiler.
#
#   bash scripts/build-release.sh linux-x64        on Alpine Linux: a fully static binary for any Linux
#   bash scripts/build-release.sh windows-x64      on Linux, with g++-mingw-w64-x86-64-posix
#   bash scripts/build-release.sh macos-arm64      on a Mac with Apple silicon
#   bash scripts/build-release.sh macos-x64        on a Mac
#
# Writes build/p2pool (or p2pool.exe). JOBS=n sets the number of parallel jobs.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD
JOBS=${JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu)}
COMMON=(-DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5)
FLAGS="-ffunction-sections -fdata-sections"
LIBS=() POOL=() ZMQ=() LIB_FLAGS=""
case "${1:-}" in
  linux-x64) FLAGS="$FLAGS -Wl,-s -Wl,--gc-sections"; POOL=(-DSTATIC_BINARY=ON -DARCH_ID=x86_64) ;;
  windows-x64)
    FLAGS="$FLAGS -Wl,-s -Wl,--gc-sections"
    COMMON+=(-DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix
      -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres
      -DCMAKE_FIND_ROOT_PATH=/usr/x86_64-w64-mingw32 -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER)
    LIB_FLAGS="-D_WIN32_WINNT=0x0601"   # Windows 7 or newer (p2pool sets this itself)
    LIBS=(-DCURL_TARGET_WINDOWS_VERSION=0x0601) ZMQ=(-DPOLLER=epoll -DZMQ_HAVE_IPC=OFF)
    POOL=(-DSTATIC_BINARY=ON -DOPENSSL_NO_ASM=ON -DWITH_LTO=OFF -DARCH_ID=x86_64) ;;
  macos-arm64) COMMON+=(-DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0)
    POOL=(-DSTATIC_LIBS=ON -DWITH_LTO=OFF -DARCH_ID=aarch64) ;;
  macos-x64) COMMON+=(-DCMAKE_OSX_ARCHITECTURES=x86_64 -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15)
    POOL=(-DSTATIC_LIBS=ON -DWITH_LTO=OFF -DARCH_ID=x86_64) ;;
  *) sed -n '2,11p' "$0"; exit 2 ;;
esac
[ -f external/src/curl/CMakeLists.txt ] || { echo "Submodules are missing: git submodule update --init --recursive" >&2; exit 1; }

echo "== curl"
cd "$ROOT/external/src/curl"
cmake . "${COMMON[@]}" -DCMAKE_C_FLAGS="-Os $FLAGS $LIB_FLAGS" ${LIBS[@]+"${LIBS[@]}"} \
  -DCURL_DROP_UNUSED=ON -DCURL_DISABLE_TYPECHECK=ON -DCURL_DISABLE_OPENSSL_AUTO_LOAD_CONFIG=ON \
  -DCURL_DISABLE_SHA512_256=ON -DPICKY_COMPILER=OFF -DBUILD_CURL_EXE=OFF -DBUILD_SHARED_LIBS=OFF \
  -DCURL_DISABLE_INSTALL=ON -DCURL_ENABLE_EXPORT_TARGET=OFF -DCURL_DISABLE_HEADERS_API=ON \
  -DCURL_DISABLE_BINDLOCAL=ON -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF \
  -DCURL_ZLIB=OFF -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF -DCURL_DISABLE_ALTSVC=ON -DCURL_DISABLE_COOKIES=ON \
  -DCURL_DISABLE_DOH=ON -DCURL_DISABLE_GETOPTIONS=ON -DCURL_DISABLE_HSTS=ON -DCURL_DISABLE_LIBCURL_OPTION=ON \
  -DCURL_DISABLE_MIME=ON -DCURL_DISABLE_NETRC=ON -DCURL_DISABLE_NTLM=ON -DCURL_DISABLE_PARSEDATE=ON \
  -DCURL_DISABLE_PROGRESS_METER=ON -DCURL_DISABLE_SHUFFLE_DNS=ON -DCURL_DISABLE_VERBOSE_STRINGS=ON -DHTTP_ONLY=ON \
  -DCURL_ENABLE_SSL=OFF -DUSE_LIBIDN2=OFF -DCURL_USE_LIBPSL=OFF -DCURL_USE_LIBSSH2=OFF -DENABLE_UNIX_SOCKETS=OFF \
  -DBUILD_TESTING=OFF -DUSE_NGHTTP2=OFF -DBUILD_EXAMPLES=OFF -DP2POOL_BORINGSSL=ON -DCURL_DISABLE_SRP=ON \
  -DCURL_DISABLE_AWS=ON -DCURL_DISABLE_BASIC_AUTH=ON -DCURL_DISABLE_BEARER_AUTH=ON -DCURL_DISABLE_KERBEROS_AUTH=ON \
  -DCURL_DISABLE_NEGOTIATE_AUTH=ON -DOPENSSL_INCLUDE_DIR=../grpc/third_party/boringssl-with-bazel/include
make -j"$JOBS"

echo "== libuv"
cmake -S "$ROOT/external/src/libuv" -B "$ROOT/external/src/libuv/build" "${COMMON[@]}" -DCMAKE_C_FLAGS="-Os $FLAGS $LIB_FLAGS" \
  -DBUILD_TESTING=OFF -DLIBUV_BUILD_SHARED=OFF -DENABLE_CLANG_TIDY=OFF
make -j"$JOBS" -C "$ROOT/external/src/libuv/build"

echo "== libzmq"
cmake -S "$ROOT/external/src/libzmq" -B "$ROOT/external/src/libzmq/build" "${COMMON[@]}" -DCMAKE_C_FLAGS="-Os $FLAGS $LIB_FLAGS" \
  -DCMAKE_CXX_FLAGS="-Os $FLAGS $LIB_FLAGS" -DWITH_LIBSODIUM=OFF -DWITH_LIBBSD=OFF -DBUILD_TESTS=OFF -DWITH_DOCS=OFF \
  -DENABLE_DRAFTS=OFF -DBUILD_SHARED=OFF ${ZMQ[@]+"${ZMQ[@]}"}
make -j"$JOBS" -C "$ROOT/external/src/libzmq/build"

echo "== p2pool"
cmake -S "$ROOT" -B "$ROOT/build" "${COMMON[@]}" -DCMAKE_C_FLAGS="$FLAGS" -DCMAKE_CXX_FLAGS="$FLAGS" "${POOL[@]}"
make -j"$JOBS" -C "$ROOT/build" p2pool
ls -l "$ROOT"/build/p2pool*
