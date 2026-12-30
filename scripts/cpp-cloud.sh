#!/usr/bin/env bash
# Actio の C++ 候補を Linux (クラウドのコンテナ) で依存ごとビルドし、CTest まで実行する。
#   scripts/cpp-cloud.sh deps      依存の導入と Portus / Lorica の取得だけを行う
#   scripts/cpp-cloud.sh build     構成とビルド
#   scripts/cpp-cloud.sh test [R]  ビルドしてから CTest (R は ctest -R の正規表現)
#   scripts/cpp-cloud.sh golden [組...]  Node 版の応答の記録 (cpp/golden) と C++ 版を比べる。--update で記録を直す
#   scripts/cpp-cloud.sh package   正規の部品を含む Linux 候補を試験し、作業場所にアーカイブを作る
#   scripts/cpp-cloud.sh           deps + build + test
# Windows の審査は scripts/check.cmake が担当する。このスクリプトは本社PCでは使わない。
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
work=${ACTIO_CPP_WORK:-$HOME/.cache/actio-cpp}
# 担当全員が同じ版で確かめるため、取得する版を固定する。上げるときは土台の担当がここを変える。
portus_rev=${PORTUS_REV:-32659970a4f9}
lorica_rev=${LORICA_REV:-bf6e494bb709}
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
        -DLORICA_BUILD_CONTRACTS=ON -DLORICA_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$work/prefix" >/dev/null
    cmake --build "$work/lorica-build" >/dev/null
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
    if [ -n "${1:-}" ]; then
        ctest --test-dir "$build" --no-tests=error --output-on-failure -R "$1"
        return
    fi
    # 必須の通信試験は名前ごとに実行し、欠落・無効化・スキップも失敗とする。
    local name report
    local required=(actio_service_link actio_v4_ipc actio_delegation_link actio_area_plansupport_delegation
                    actio_health_response actio_area_platform_admin actio_ui)
    python3 "$root/cpp/tests/backend_health.py" "$build/actio_backend"
    for name in "${required[@]}"; do
        report="$build/$name.xml"
        ctest --test-dir "$build" --no-tests=error -V -R "^${name}$" --output-junit "$report"
        python3 - "$name" "$report" <<'PYTHON'
import sys
import xml.etree.ElementTree as xml

name, report = sys.argv[1:]
cases = xml.parse(report).findall("testcase")
if len(cases) != 1 or cases[0].get("name") != name or cases[0].get("status") != "run" or any(
    cases[0].find(tag) is not None for tag in ("skipped", "failure", "error")
):
    sys.exit(f"{name} did not pass")
PYTHON
    done
    ctest --test-dir "$build" --no-tests=error --output-on-failure \
        -E "^($(IFS='|'; echo "${required[*]}"))$"
}

# 使い捨ての PostgreSQL を 127.0.0.1 に立て、終わったら消す。記録は記録した日の答えなので、使うプログラム全部の時計をその日に合わせる。
golden() {
    local options=() folders=("$root/cpp/golden") data bin status=0
    [ "${1:-}" = --update ] && { options+=(--update); shift; }
    [ -d "$terpsichore/golden" ] && folders+=("$terpsichore/golden")
    bin=${POSTGRES_BIN:-$(ls -d /usr/lib/postgresql/*/bin | sort -V | tail -1)}
    data=$(mktemp -d)
    local as=()
    if [ "$(id -u)" = 0 ]; then chown postgres "$data"; as=(setpriv --reuid=postgres --regid=postgres --clear-groups); fi
    # postgres の利用者は、ビルドの場所を読めないことがある。
    local clock; clock=$(mktemp --suffix=.so)
    install -m 644 "$build/libactio_clock.so" "$clock"
    local clocked=(env "LD_PRELOAD=$clock" "ACTIO_CLOCK_SHIFT=$(( $(date -d 2026-12-23T13:00:00Z +%s) - $(date +%s) ))")
    local port=$((40000 + $$ % 20000))
    (cd / && "${as[@]}" "$bin/initdb" -D "$data" -U postgres -A trust -E UTF8 --locale=C.UTF-8 --no-sync >/dev/null
     "${as[@]}" "${clocked[@]}" "$bin/pg_ctl" -D "$data" -w -l "$data/log" -o "-p $port -k $data -c listen_addresses=127.0.0.1 -c fsync=off" start >/dev/null)
    "${clocked[@]}" ACTIO_GOLDEN_DATABASE_URL="postgres://postgres@127.0.0.1:$port/postgres" "$build/actio_golden" "${options[@]}" \
        "$build/actio_backend" "$root/cpp/sql" "${folders[@]}" ${1:+-- "$@"} || status=$?
    (cd / && "${as[@]}" "$bin/pg_ctl" -D "$data" -m immediate stop >/dev/null)
    rm -rf "${data:?}" "${clock:?}"
    return $status
}

# Only a full, pinned checkout may produce a deployment candidate. Never publish it from this script.
check_sources() {
    local expected actual dirty pair
    expected=$(git -C "$root" rev-parse HEAD:lib/terpsichore)
    if [ ! -f "$terpsichore/CMakeLists.txt" ] || [ "$(git -C "$terpsichore" rev-parse HEAD)" != "$expected" ]; then
        echo "Terpsichore checkout required at $expected" >&2
        return 1
    fi
    for pair in "$work/src/Portus:32659970a4f9f148aab6de10033bbf2ea40adcc7" \
                "$work/src/Lorica:bf6e494bb709b9c567e1f73c40968e35553dffe1" \
                "$terpsichore:$expected" "$root:$revision"; do
        actual=$(git -C "${pair%:*}" rev-parse HEAD)
        dirty=$(git -C "${pair%:*}" status --porcelain)
        if [ "$actual" != "${pair##*:}" ] || [ -n "$dirty" ]; then
            echo "Expected clean checkout at ${pair##*:}" >&2
            return 1
        fi
    done
}

package() (
    local revision stage name
    revision=$(git -C "$root" rev-parse HEAD)
    check_sources
    build
    local transport="$build/_deps/celeritas-src"
    if [ "$(git -C "$transport" rev-parse HEAD)" != 5d125355e3b22c751a99a2fb29b551ed59417d58 ] ||
       [ -n "$(git -C "$transport" status --porcelain)" ] ||
       ! grep -qx 'FETCHCONTENT_SOURCE_DIR_CELERITAS:PATH=' "$build/CMakeCache.txt"; then
        echo "Unexpected Celeritas checkout" >&2
        exit 1
    fi
    run_tests
    golden
    check_sources
    stage=$(mktemp -d)
    trap 'rm -rf -- "$stage"' EXIT
    cmake --install "$build" --config Release --prefix "$stage"
    python3 "$root/cpp/tests/backend_health.py" "$stage/bin/actio_backend"
    name="actio-$revision-linux-$(uname -m).tar.gz"
    (
        cd "$stage"
        echo "$revision" >REVISION
        find bin REVISION -type f -print0 | sort -z | xargs -0 sha256sum >SHA256SUMS
        tar -czf "$name" bin REVISION SHA256SUMS
    )
    mv "$stage/$name" "$work/$name"
    sha256sum "$work/$name"
)

case "${1:-all}" in
    deps) deps ;;
    build) build ;;
    test) build; run_tests "${2:-}" ;;
    golden) build; golden "${@:2}" ;;
    package) package ;;
    all) deps; build; run_tests ;;
    *) sed -n '2,10p' "$0"; exit 2 ;;
esac
