#!/bin/sh
# Shows that the real price sources still answer in the format that the providers read.
set -eu

binary=$1
XDG_CACHE_HOME=$(mktemp -d)
export XDG_CACHE_HOME
trap 'rm -r "$XDG_CACHE_HOME"' EXIT

for area in FI SE1 SE2 SE3 SE4; do
	"$binary" --area "$area"
done
