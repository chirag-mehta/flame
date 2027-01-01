#!/bin/bash
# For working on Flame: installs what you have here, but only if the tests pass.
set -euo pipefail
cd "$(dirname "$0")/.."
scripts/test.sh
./install.sh --build
