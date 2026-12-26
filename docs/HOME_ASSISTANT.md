# Home Assistant

> Tested with Home Assistant Container 2026.12 on x86-64. `make try-home-assistant` runs this guide in a throwaway
> Home Assistant with a fake water heater.

Home Assistant runs the program once a minute, and an automation switches the appliance.

## 1. Install the binary

Home Assistant OS and Container run commands inside an Alpine container, so they need the static binary:

```sh
make build-static                        # Intel or AMD
make build-static PLATFORM=linux/arm64   # Raspberry Pi
```

Copy `build/static/spot-switch` to `/config/bin/spot-switch` and make it executable. Building for the other
architecture needs QEMU support in Docker.

The window follows the time zone of the container, not the one in the settings of Home Assistant. With Home Assistant
Container, start it with your zone, such as `-e TZ=Europe/Helsinki`; otherwise 22:00 means 22:00 UTC. With Home
Assistant OS, run `date` in the container to check.

## 2. Add a sensor

In `configuration.yaml`:

```yaml
command_line:
  - sensor:
      name: Water heater plan
      unique_id: spot_switch_water_heater
      command: >-
        XDG_CACHE_HOME=/config/.cache /config/bin/spot-switch
        cheapest --area FI --hours 3 --from 22:00 --to 07:00 || [ $? -eq 3 ]
      value_template: "{{ value_json.state }}"
      json_attributes: [price, unit, next_change]
      scan_interval: 60
      command_timeout: 45
```

`|| [ $? -eq 3 ]` keeps Home Assistant from logging an error when the answer is `unknown`.

## 3. Switch the appliance

```yaml
automation:
  - alias: Water heater follows the electricity price
    triggers:
      - trigger: state
        entity_id: sensor.water_heater_plan
        to: ["on", "off"]
      - trigger: homeassistant
        event: start
    conditions:
      - condition: state
        entity_id: sensor.water_heater_plan
        state: ["on", "off"]
    actions:
      - action: "switch.turn_{{ states('sensor.water_heater_plan') }}"
        target:
          entity_id: switch.water_heater
```

The start trigger matters: the sensor gets its first answer before automations listen, so without it the appliance
would not follow the plan after a restart until the next change.

On `unknown` nothing happens, so the appliance stays as it is. Add an automation for `unknown` if you want it on or
off instead. Do not let this be the only protection for anything that is dangerous when left on.
