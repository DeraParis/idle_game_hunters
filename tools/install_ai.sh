#!/bin/sh
# Installs the AI in IA/engine: the model (1.3 GB) and llama.cpp, built from its source. Both have a
# fixed version and are checked. Needs curl, cmake, a C++ compiler and bwrap (package bubblewrap).
set -eu
cd "$(dirname "$0")/.."
engine="$PWD/IA/engine"
model_url="https://huggingface.co/unsloth/Qwen3.5-2B-GGUF/resolve/f6d5376be1edb4d416d56da11e5397a961aca8ae/Qwen3.5-2B-Q4_K_M.gguf"
model_sum="aaf42c8b7c3cab2bf3d69c355048d4a0ee9973d48f16c731c0520ee914699223"
llama_version="1.2.0"
llama_sum="37b7738ab4410424bc0534720c39b9cfd0157f2ee99f971b2428f512c386f895"

command -v bwrap >/dev/null || { echo "bwrap is missing: without it, the AI would not be locked in its folder"; exit 1; }
mkdir -p "$engine"

if [ ! -f "$engine/model.gguf" ]; then
    curl -L --fail --retry 8 --retry-delay 3 --retry-all-errors -C - -o "$engine/model.gguf.part" "$model_url"
    echo "$model_sum  $engine/model.gguf.part" | sha256sum -c -
    mv "$engine/model.gguf.part" "$engine/model.gguf"
fi

if [ ! -f "$engine/lib/libllama.a" ]; then
    work="$(mktemp -d)"
    trap 'rm -rf "$work"' EXIT
    curl -L --fail --retry 8 --retry-delay 3 --retry-all-errors -o "$work/llama.tar.gz" "https://github.com/ggml-org/llama.cpp/archive/refs/tags/v$llama_version.tar.gz"
    echo "$llama_sum  $work/llama.tar.gz" | sha256sum -c -
    tar xzf "$work/llama.tar.gz" -C "$work"
    cmake -S "$work/llama.cpp-$llama_version" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF \
        -DLLAMA_BUILD_COMMON=OFF -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_TOOLS=OFF -DLLAMA_BUILD_EXAMPLES=OFF \
        -DLLAMA_BUILD_SERVER=OFF -DLLAMA_BUILD_APP=OFF -DLLAMA_OPENSSL=OFF -DGGML_NATIVE=ON -DGGML_OPENMP=OFF \
        -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_PREFIX="$work/out"
    cmake --build "$work/build" --parallel
    cmake --install "$work/build"
    cp -r "$work/out/include" "$engine/"
    cp -r "$work/out/lib" "$engine/"
    cp "$work/llama.cpp-$llama_version/LICENSE" "$engine/llama.cpp-LICENSE.txt"
fi
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel

echo "The AI reads its rules once (about a minute)..."
set --
for library in ld-linux-x86-64.so.2 libc.so.6 libm.so.6 libstdc++.so.6 libgcc_s.so.1; do
    for place in /lib64 /lib/x86_64-linux-gnu; do
        if [ -e "$place/$library" ]; then set -- "$@" --ro-bind "$place/$library" "$place/$library"; fi
    done
done
bwrap --unshare-all --die-with-parent --new-session --clearenv --cap-drop ALL "$@" --bind "$PWD/IA" /IA \
    --ro-bind "$engine" /IA/engine --chdir /IA /IA/engine/companion /IA --learn
echo "The AI is installed. It starts with the game."
