#!/bin/bash
# Runs every manual test script through the console and stores the output in results/.
# Usage (from the project root, after `make campus_cli`):  bash tests/manual/run_all.sh
cd "$(dirname "$0")" || exit 1
mkdir -p results
for script in MT*.txt; do
    id="${script%.txt}"
    ../../campus_cli < "$script" > "results/$id.out" 2>&1
    echo "$id: $(sed -n '1s/^# //p' "$script")"
done
rm -f campus_cli.db
