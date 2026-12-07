#!/bin/sh
set -eu
test "$1" -ge 1 && test "$1" -le 8
docker run --rm -v "$PWD:/workspace" -w /workspace --user "$(id -u):$(id -g)" echogrid-c031:lab \
 make -j6 -C firmware -f Makefile -f ../tools/diag/kernel.mk BUILD_DIR=build/diag"$1" EXP="$1" REV="$(git log -1 --pretty=format:%h --abbrev=8 -- firmware Makefile tools/diag)" all
