#!/usr/bin/env bash
# Actio の C++ 候補を Linux (クラウドのコンテナ) で依存ごとビルドし、CTest まで実行する。
#   scripts/cpp-cloud.sh deps      依存の導入と Portus / Lorica の取得だけを行う
#   scripts/cpp-cloud.sh build     構成とビルド
#   scripts/cpp-cloud.sh test [R]  ビルドしてから CTest (R は ctest -R の正規表現)
#   scripts/cpp-cloud.sh           deps + build + test
# Windows の審査は scripts/test-cpp.mjs が担当する。このスクリプトは本社PCでは使わない。
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
work=${ACTIO_CPP_WORK:-$HOME/.cache/actio-cpp}
# 担当全員が同じ版で確かめるため、取得する版を固定する。上げるときは土台の担当がここを変える。
portus_rev=${PORTUS_REV:-19a7c0296f04}
lorica_rev=${LORICA_REV:-6a7af5d}
# 判定の部品 (非公開の submodule)。中に cpp/ が無ければ、それを使う経路を外してビルドする。
terpsichore=${ACTIO_TERPSICHORE_DIR:-$root/lib/terpsichore}/cpp
build=${ACTIO_CPP_BUILD:-$work/build-$(printf '%s' "$root" | cksum | cut -d' ' -f1)}
export PATH="$work/cmake/bin:$PATH"

fetch() { # name rev
    local dir="$work/src/$1"
    [ -d "$dir/.git" ] || git clone -q "https://github.com/LUDIARS/$1" "$dir"
    git -C "$dir" cat-file -e "$2^{commit}" 2>/dev/null || git -C "$dir" fetch -q origin
    git -C "$dir" checkout -q --detach "$2"
}

deps() {
    mkdir -p "$work/src"
    local missing=()
    for package in libpq-dev libicu-dev libssl-dev ninja-build; do
        dpkg -s "$package" >/dev/null 2>&1 || missing+=("$package")
    done
    if [ ${#missing[@]} -gt 0 ]; then
        apt-get update -qq
        apt-get install -y -qq "${missing[@]}" >/dev/null
    fi
    # Ubuntu 24.04 の CMake は 3.28。CMakeLists.txt は 4.2 以上を求める。
    if ! "$work/cmake/bin/cmake" --version >/dev/null 2>&1; then
        python3 -m venv "$work/cmake"
        "$work/cmake/bin/pip" install -q --disable-pip-version-check 'cmake>=4.2,<5'
    fi
    fetch Portus "$portus_rev"
    fetch Lorica "$lorica_rev"
    cmake -G Ninja -S "$work/src/Lorica" -B "$work/lorica-build" -DLORICA_BUILD_PROTECTION=OFF \
        -DLORICA_BUILD_CONTRACTS=OFF -DLORICA_BUILD_TESTS=OFF "-DCMAKE_INSTALL_PREFIX=$work/prefix" >/dev/null
    cmake --install "$work/lorica-build" >/dev/null
}

build() {
    cmake -G Ninja -S "$root/cpp" -B "$build" -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release \
        "-DPORTUS_SOURCE_DIR=$work/src/Portus/cpp" "-DCMAKE_PREFIX_PATH=$work/prefix" \
        "-DTERPSICHORE_SOURCE_DIR=$terpsichore" >"$work/configure.log" 2>&1 \
        || { cat "$work/configure.log"; exit 1; }
    # 既知の -Wformat-truncation (Portus の augur ヘッダ) が大量に出るので、全文はログに置き失敗時だけ見せる。
    if ! cmake --build "$build" -- -k 0 >"$work/build.log" 2>&1; then
        grep -nE 'error|FAILED|undefined reference' "$work/build.log" | head -60
        echo "build failed: $work/build.log" >&2
        exit 1
    fi
    echo "built: $build"
}

run_tests() {
    ctest --test-dir "$build" --no-tests=error --output-on-failure ${1:+-R "$1"}
}

case "${1:-all}" in
    deps) deps ;;
    build) build ;;
    test) build; run_tests "${2:-}" ;;
    all) deps; build; run_tests ;;
    *) sed -n '2,8p' "$0"; exit 2 ;;
esac
