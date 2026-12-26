#!/bin/sh
set -eu

range="$1..$2"
pattern='^(build|chore|ci|docs|feat|fix|perf|refactor|revert|style|test)(\([a-z0-9-]+\))?!?: .+'

subjects=$(git log --no-merges --format=%s "$range")
if [ -n "$subjects" ] && printf '%s\n' "$subjects" | grep -vE "$pattern"; then
	echo "The subjects above do not follow Conventional Commits" >&2
	exit 1
fi
