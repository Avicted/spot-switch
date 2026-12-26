#!/bin/sh
# Black-box tests against a prepared price cache, without network.
set -eu

binary=$1
XDG_CACHE_HOME=$(mktemp -d)
export XDG_CACHE_HOME TZ=UTC
trap 'rm -r "$XDG_CACHE_HOME"' EXIT

write_day_of_prices() {
	mkdir -p "$XDG_CACHE_HOME/spot-switch"
	midnight=1798243200 # 2026-12-26T00:00:00Z
	{
		echo "next-fetch 0"
		for slot in $(seq 0 95); do
			price=9000
			if [ "$slot" -ge 8 ] && [ "$slot" -lt 12 ]; then price=1500; fi
			echo "$((midnight + slot * 900)) $price"
		done
	} >"$XDG_CACHE_HOME/spot-switch/FI.txt"
}

expect() {
	expected_status=$1
	expected_output=$2
	shift 2
	status=0
	output=$("$binary" "$@" 2>/dev/null) || status=$?
	if [ "$status" != "$expected_status" ] || [ "$output" != "$expected_output" ]; then
		printf 'FAIL: %s\n  expected %s: %s\n  actual   %s: %s\n' \
			"$*" "$expected_status" "$expected_output" "$status" "$output"
		exit 1
	fi
}

answer() {
	printf '{"state":"%s","area":"FI","price":%s,"unit":"c/kWh","vat_included":true,"next_change":%s}' "$1" "$2" "$3"
}

write_day_of_prices
at_night='--at 2026-12-26T02:10:00Z'
at_noon='--at 2026-12-26T12:00:00Z'
next_day='--at 2026-12-27T12:00:00Z'

# shellcheck disable=SC2086
{
	expect 0 "$(answer on 1.500 '"2026-12-26T03:00:00Z"')" cheapest --offline --area FI --hours 1 $at_night
	expect 0 "$(answer on 1.500 '"2026-12-26T03:00:00Z"')" run --offline --area FI --hours 1 $at_night
	expect 0 "$(answer on 1.500 '"2026-12-26T03:00:00Z"')" below --offline --area FI --price 5 $at_night
	expect 0 "$(answer on 1.500 '"2026-12-26T03:00:00Z"')" --offline --area FI cheapest --hours 1 $at_night
	expect 0 "$(answer off 9.000 null)" below --offline --area FI --price 5 $at_noon
	expect 0 "$(answer off 9.000 null)" run --offline --area FI --hours 1 --from 22:00 --to 07:00 $at_noon
	expect 0 '{"area":"FI","price":1.500,"unit":"c/kWh","vat_included":true}' --offline --area FI $at_night
	expect 3 '{"area":"FI","price":null,"unit":"c/kWh","vat_included":true}' --offline --area FI $next_day
	expect 3 "$(answer unknown null null)" cheapest --offline --area FI --hours 1 $next_day
}

expect 2 ""
expect 2 "" --area FI --hours 1
expect 2 "" run --area FI --hours 1 --price 5
expect 2 "" cheapest --area FI --hours 1 --at tomorrow
expect 2 "" below --area FI --price cheap
expect 2 "" --area FI --colour
expect 2 "" cheapest run --area FI --hours 1
expect 2 "" sideways --area FI --hours 1
expect 2 "" cheapest --hours 1
expect 2 "" cheapest --area XX --hours 1
expect 2 "" cheapest --area FI
expect 2 "" cheapest --area FI --hours 1.1
expect 2 "" cheapest --area FI --hours nan
expect 2 "" cheapest --area FI --hours 3 --from 22:00 --to 23:00
expect 2 "" cheapest --area FI --hours 1 --from 22:10
expect 2 "" below --area FI
expect 2 "" below --area FI --price 5 --hours 1

echo damaged >"$XDG_CACHE_HOME/spot-switch/FI.txt"
expect 3 "$(answer unknown null null)" below --offline --area FI --price 5
for damage in 'next-fetch soon' 'next-fetch 0\nx 1' 'next-fetch 0\n0 x' 'next-fetch 0\n1 1'; do
	printf '%b\n' "$damage" >"$XDG_CACHE_HOME/spot-switch/FI.txt"
	expect 3 "$(answer unknown null null)" below --offline --area FI --price 5
done

"$binary" --help | grep -q '^Usage: spot-switch'
"$binary" --version | grep -q "^spot-switch $(cat VERSION)$"

# Every fetch fails at a proxy that does not exist; the attempt is remembered, so the next run stays quiet.
export https_proxy=http://127.0.0.1:1
expect 3 "$(answer unknown null null)" below --area FI --price 5
[ -z "$("$binary" --area FI 2>&1 >/dev/null)" ]
(
	unset XDG_CACHE_HOME
	HOME=$(mktemp -d)
	export HOME
	"$binary" --area SE3 >/dev/null 2>&1 || true
	[ -s "$HOME/.cache/spot-switch/SE3.txt" ]
	rm -r "$HOME"
)
XDG_CACHE_HOME=/dev/null "$binary" --area FI 2>&1 >/dev/null | grep -q 'cannot write the price cache'

echo "command line tests passed"
