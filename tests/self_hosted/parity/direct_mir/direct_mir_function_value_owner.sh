#!/usr/bin/env bash
# A routine calls a function it was given, on C as on LLVM. The parameter's
# type fixes the arguments and the result; types that are not one machine
# value are refused.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-function-value tests/self_hosted/parity/fixture/function_value
