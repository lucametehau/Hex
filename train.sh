#!/usr/bin/env bash
# ./train.sh [positions] [threads] [nodes] [test_positions]
# ./train.sh --data <data.bin> <test.bin>
set -euo pipefail

fail() {
    echo "$1" >&2
    exit 1
}

if [[ ${1:-} == --data ]]; then
    (( $# == 3 )) || fail "Usage: $0 --data <data.bin> <test.bin>"
    train_data=$(realpath -e "$2")
    test_data=$(realpath -e "$3")
    [[ ! $train_data -ef $test_data ]] || fail "Use independent test games."
    for file in "$train_data" "$test_data"; do
        bytes=$(stat -c %s "$file")
        (( bytes > 0 && bytes % 172 == 0 )) || fail "Incomplete data in $file"
    done
else
    (( $# <= 4 )) || fail "Usage: $0 [positions] [threads] [nodes] [test_positions]"
    for arg in "$@"; do
        [[ $arg =~ ^[1-9][0-9]*$ ]] || fail "Expected a positive integer, got '$arg'"
    done
    positions=${1:-10000000}
    threads=${2:-8}
    nodes=${3:-3500}
    test_positions=${4:-100000}
    # After four book moves, the root and its 165 children must fit below the node limit.
    (( nodes > 166 )) || fail "Datagen needs at least 167 nodes to expand the root."
    train_data=data.bin
    test_data=test.bin
fi

hex=$(cd "$(dirname "$0")" && pwd)
workspace=$(dirname "$hex")
bullet="$workspace/bullet"
[[ -f $bullet/examples/hex_policy.rs ]] || fail "Missing Bullet's examples/hex_policy.rs"
network=hex-policy-64.nn

# Datagen appends to its thread files, so always start in a fresh directory.
mkdir -p "$workspace/runs"
run=$(mktemp -d "$workspace/runs/$(date +%Y%m%d-%H%M%S)-XXXXXX")
echo "Run directory: $run"
echo "Training on $train_data, testing on $test_data" | tee "$run/results.txt"

# Build a private copy of the tools for this run.
mkdir "$run/build"
cd "$hex"
cp --parents Makefile src/*/*.cpp src/*/*.h "$run/build"
cd "$run"
make -C build shuffle test_network

cargo build --manifest-path "$bullet/Cargo.toml" --target-dir "$bullet/target" \
    --release --locked -p bullet-trainer --features cuda --example hex_policy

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
if [[ ${1:-} != --data ]]; then
    echo "Training $positions, testing $test_positions, threads $threads, nodes $nodes" | tee -a results.txt
    make -C build datagen
    generate "$train_data" "$positions"
    generate "$test_data" "$test_positions"
fi
./build/shuffle "$train_data" data_shuffled.bin
[[ $(stat -c %s "$train_data") == $(stat -c %s data_shuffled.bin) ]] || fail "Shuffle changed the file size"

"$bullet/target/release/examples/hex_policy" data_shuffled.bin "$network" | tee training.log

for file in data_shuffled.bin "$test_data"; do
    echo "$file" | tee -a results.txt
    ./build/test_network "$file" "$network" | tee -a results.txt
done

echo "Saved $run/$network"
