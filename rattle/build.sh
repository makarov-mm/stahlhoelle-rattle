#!/usr/bin/env bash
# Builds the worker and installs it in the game's directory: bin/Release, or the one given.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
game=${1:-$root/bin/Release}
mkdir -p "$game"
game=$(cd "$game" && pwd)
cd "${RATTLE_ROOT:-$HOME/rattle/rattle}"
bazel build --package_path="%workspace%:$root/rattle" --jobs=4 --noshow_progress //stahl:stahl_plan
cmp bazel-bin/stahl/stahl_plan bazel-bin/stahl/stahl_plan.verdict
install -m 755 bazel-bin/stahl/stahl_plan "$game/stahl_plan"
# The worker contains parts of Rattle's library.
install -m 644 LICENSE "$game/stahl_plan-LICENSE.txt"
install -m 644 NOTICE "$game/stahl_plan-NOTICE.txt"
