#!/bin/sh
set -eu
cd firmware/build
arm-none-eabi-size -A firmware.elf
arm-none-eabi-nm -S --size-sort --radix=d firmware.elf | tail -20
arm-none-eabi-nm -S --size-sort --radix=d firmware.elf | grep ' [BbDd] ' | tail -20
arm-none-eabi-size *.o | sort -nrk4 | head -20
cat *.su | sort -nrk2
