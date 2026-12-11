#!/bin/sh
set -eu
rev=$(git log -1 --pretty=format:%h --abbrev=8 -- firmware Makefile tools/qdiag)
docker run --rm -v "$PWD:/workspace" -w /workspace --user "$(id -u):$(id -g)" echogrid-c031:lab sh -ec '
rev=$1
shift
for n do
    case "$n" in [1-9]|1[0-6]) ;; *) exit 2;; esac
    make -j3 -C firmware -f Makefile -f ../tools/qdiag/probe.mk BUILD_DIR=build/check CASE="$n" REV="$rev" all
    mkdir -p "firmware/build/diag$n"
    cp firmware/build/check/firmware.elf firmware/build/check/firmware.map firmware/build/check/model.hex firmware/build/check/firmware.hex "firmware/build/diag$n/"
done' build "$rev" "$@"
