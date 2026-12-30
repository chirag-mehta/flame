#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
blood test
blood check
blood lint
