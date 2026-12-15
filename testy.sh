#!/bin/bash
set -e
exec "$(dirname "$(realpath "$0")")/firmware/rox_diag/testy.sh"
