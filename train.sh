#!/usr/bin/env bash
# ./train.sh [positions] [threads] [nodes] [test_positions]
set -euo pipefail

positions=${1:-10000000}
threads=${2:-8}
nodes=${3:-3500}
test_positions=${4:-100000}

fail() {
    echo "$1" >&2
    exit 1
}

(( $# <= 4 )) || fail "Usage: $0 [positions] [threads] [nodes] [test_positions]"
for arg in "$@"; do
    [[ $arg =~ ^[1-9][0-9]*$ ]] || fail "Expected a positive integer, got '$arg'"
done
# After four book moves, the root and its 165 children must fit below the node limit.
(( nodes > 166 )) || fail "Datagen needs at least 167 nodes to expand the root."

hex=$(cd "$(dirname "$0")" && pwd)
workspace=$(dirname "$hex")
bullet="$workspace/bullet"
hidden=$(sed -nE 's/^const HIDDEN_SIZE: usize = ([0-9]+);$/\1/p' "$bullet/examples/hex.rs")
[[ -n $hidden ]] || fail "Could not read HIDDEN_SIZE from Bullet's hex.rs"
network="hex-$hidden.nn"

# Datagen appends to its thread files, so always start in a fresh directory.
mkdir -p "$workspace/runs"
run=$(mktemp -d "$workspace/runs/$(date +%Y%m%d-%H%M%S)-XXXXXX")
echo "Run directory: $run"
echo "Training $positions, testing $test_positions, threads $threads, nodes $nodes" | tee "$run/results.txt"

# Build the original datagen and shuffle. Adjust only the evaluator's private copy.
mkdir "$run/build"
cd "$hex"
cp --parents Makefile src/*/*.cpp src/*/*.h "$run/build"
cd "$run"
make -C build datagen shuffle
header=build/src/network/network.h
sed -i -E "s/^constexpr int HIDDEN_SIZE = [0-9]+;/constexpr int HIDDEN_SIZE = $hidden;/" "$header"
grep -Fxq "constexpr int HIDDEN_SIZE = $hidden;" "$header" || fail "Could not set evaluator width"
make -C build test_network

cargo build --manifest-path "$bullet/Cargo.toml" --target-dir "$bullet/target" \
    --release --locked -p bullet-trainer --features cuda --example hex

generate() {
    local file=$1 target=$2 bytes
    echo "Generating $target positions for $file"
    ./build/hex-datagen "$target" "$threads" "$nodes" |
        awk -v RS='[\r\n]' '/^Generated / && $2 > 0 { printf "\r%s", $0; fflush() }'

    cat data_thread_*.bin > "$file"
    bytes=$(stat -c %s "$file")
    (( bytes % 172 == 0 && bytes / 172 >= target )) || fail "Incomplete data in $file"
    rm -- data_thread_*.bin
    printf '\n%s contains %d positions\n' "$file" "$((bytes / 172))"
}

# Use independent games for testing. Shuffle only the training positions.
generate data.bin "$positions"
generate test.bin "$test_positions"
./build/shuffle data.bin data_shuffled.bin
[[ $(stat -c %s data.bin) == $(stat -c %s data_shuffled.bin) ]] || fail "Shuffle changed the file size"

"$bullet/target/release/examples/hex" data_shuffled.bin "$network" | tee training.log

for file in data_shuffled.bin test.bin; do
    echo "$file" | tee -a results.txt
    ./build/test_network "$file" "$network" | tee -a results.txt
done

echo "Saved $run/$network"
