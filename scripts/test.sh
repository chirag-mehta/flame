#!/bin/bash
# Runs the tests, the checker and the linter.
set -euo pipefail
cd "$(dirname "$0")/.."
blood test
blood check
blood lint
