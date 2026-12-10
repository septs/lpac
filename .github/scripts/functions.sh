#!/bin/bash
# This script is only for GitHub Actions use
set -euo pipefail

KERNEL="$(uname -s)"
MACHINE="$(uname -m)"

export KERNEL MACHINE

export WORKSPACE="${GITHUB_WORKSPACE:-$(pwd)}"
export CMAKE_PRESETS_FILE="$WORKSPACE/.github/CMakePresets.json"

case "$KERNEL" in
Linux)
    KERNEL="linux"
    ;;
Darwin)
    KERNEL="darwin"
    MACHINE="universal"
    ;;
esac

function copy-license {
    local OUTPUT="$1"

    cp -v -R "$WORKSPACE/LICENSES" "$OUTPUT"
    cp -v "$WORKSPACE/REUSE.toml" "$OUTPUT"
}

function copy-curl {
    local NAME="$1" OUTPUT="$2" SAVED_PATH
    SAVED_PATH="$(mktemp)"
    trap 'rm -rf '"$SAVED_PATH" RETURN
    wget -nv "https://curl.se/windows/latest.cgi?p=$NAME" -O "$SAVED_PATH"
    mkdir -p "$OUTPUT/LICENSES"
    unzip -p "$SAVED_PATH" "curl-*-mingw/bin/libcurl-*.dll" >"$OUTPUT/libcurl.dll"
    unzip -p "$SAVED_PATH" "curl-*-mingw/COPYING.txt" >"$OUTPUT/LICENSES/libcurl.txt"
}

function copy-usage {
    local OUTPUT="$1"

    cp -v "$WORKSPACE/docs/USAGE.md" "$OUTPUT/README.md"
}

function create-bundle {
    local BUNDLE_FILE="$1"
    local INPUT_DIR="$2"

    pushd "$INPUT_DIR"
    find . -type f -print0 | sort -z | xargs -0 sha256sum | tee SHA256SUMS.txt
    zip -v -r "$BUNDLE_FILE" ./*
    popd
}

function test-driver-available {
    env LPAC_APDU=stdio LPAC_HTTP=stdio "$DESTDIR/executables/lpac" driver list |
        jq --exit-status '.payload | [isempty(.LPAC_APDU), isempty(.LPAC_HTTP) | not] | all'
}

function cmake {
    if [[ "$*" =~ "--preset" || "$*" =~ "--list-presets" ]]; then
        env cmake "$@" --presets-file "$CMAKE_PRESETS_FILE"
    else
        env cmake "$@"
    fi
}

function preset-inherits-from {
    jq --arg name "$1" --arg inherit "$2" --exit-status \
        '.configurePresets[] | select(.name == $name and .inherits == $inherit)' \
        "$CMAKE_PRESETS_FILE" >/dev/null
}

function is-cross-compile() {
    local NAME="$1"
    preset-inherits-from "$NAME" "mingw" ||
        jq --arg name "$NAME" --exit-status \
            '.configurePresets[] | select(.name == $name) | has("toolchainFile")' \
            "$CMAKE_PRESETS_FILE" >/dev/null
}
