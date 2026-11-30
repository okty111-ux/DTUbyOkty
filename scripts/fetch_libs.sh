#!/bin/sh
# Copies the Hoymiles radio library (OpenDTU + the Fusion patches) into lib/.
# Usage: scripts/fetch_libs.sh <folder with the patched OpenDTU tree>
set -e
SRC="$1"
mkdir -p lib
for l in Hoymiles CMT2300a SpiManager ThreadSafeQueue TimeoutHelper Every Frozen; do
  rm -rf "lib/$l"
  cp -r "$SRC/lib/$l" "lib/$l"
done
echo "libraries copied from $SRC"
