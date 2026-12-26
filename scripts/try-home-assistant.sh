#!/bin/sh
# Runs the YAML from docs/HOME_ASSISTANT.md, as written, in a Home Assistant that is deleted when it stops.
# RULE replaces the rule of the guide, for example RULE='below --area FI --price 1000' to see it switch on.
set -eu

image=ghcr.io/home-assistant/home-assistant:2026.12.3@sha256:fa89e5dd48140095bf5294949a4c8fdf5fd1bcf25bd2ef5b94638a68a140bbae
port=${PORT:-8123}
rule_in_guide='cheapest --area FI --hours 3 --from 22:00 --to 07:00'
config=build/home-assistant-$port

mkdir -p "$config/bin"
cp build/static/spot-switch "$config/bin/spot-switch"
{
	awk '/^```yaml/ { inside = 1; next } /^```/ { inside = 0 } inside' docs/HOME_ASSISTANT.md |
		sed "s/$rule_in_guide/${RULE:-$rule_in_guide}/"
	cat <<'YAML'
homeassistant:
  time_zone: Europe/Helsinki
frontend:
history:
logbook:
recorder:
  commit_interval: 1
input_boolean:
  fake_relay:
    name: Fake relay
template:
  - switch:
      - name: Water heater
        unique_id: fake_water_heater
        state: "{{ is_state('input_boolean.fake_relay', 'on') }}"
        turn_on:
          action: input_boolean.turn_on
          target:
            entity_id: input_boolean.fake_relay
        turn_off:
          action: input_boolean.turn_off
          target:
            entity_id: input_boolean.fake_relay
YAML
} >"$config/configuration.yaml"

echo "Open http://localhost:$port in a minute. Ctrl+C stops and deletes this Home Assistant."
exec docker run --rm -e TZ=Europe/Helsinki --name "spot-switch-home-assistant-$port" -p "127.0.0.1:$port:8123" \
	--tmpfs /config -v "$PWD/$config/configuration.yaml:/config/configuration.yaml:ro" \
	-v "$PWD/$config/bin:/config/bin:ro" "$image"
