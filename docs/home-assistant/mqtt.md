# Home Assistant over MQTT — the panel's side

The panel speaks MQTT to the house in two directions, and needs one broker:

- **states** — Home Assistant's `mqtt_statestream` publishes every entity's state, which the panel follows;
- **commands** — the panel publishes `popka/<domain>/<object>/set` (`ON` / `OFF`); a small automation turns that into the
  entity's service call, because Home Assistant has no generic "run a service" MQTT topic for entities it already knows.

## 1. Home Assistant: publish the states

`configuration.yaml`:

```yaml
mqtt_statestream:
  base_topic: homeassistant
  publish_attributes: true
  publish_timestamps: false
  include:
    domains:
      - fan
      - light
      - switch
```

Reload (`Developer tools → YAML → Reload all`, or restart). Each entity then has two topics:

```
homeassistant/fan/ac_fan/state        on | off
homeassistant/fan/ac_fan/attributes   {"percentage": 70, "friendly_name": "AC Fan", …}
```

`include` keeps it to what the panel needs — without it every entity in the house is published.

## 2. Home Assistant: the panel's commands

```yaml
automation:
  - alias: "Popka panel: commands"
    id: popka_panel_commands
    trigger:
      - platform: mqtt
        topic: "popka/+/+/set"
    variables:
      domain: "{{ trigger.topic.split('/')[1] }}"
      object: "{{ trigger.topic.split('/')[2] }}"
      target: "{{ trigger.topic.split('/')[1] ~ '.' ~ trigger.topic.split('/')[2] }}"
    action:
      - choose:
          - conditions: "{{ domain == 'fan' and trigger.payload == 'ON' }}"
            sequence:
              - service: fan.turn_on
                target: { entity_id: "{{ target }}" }
          - conditions: "{{ domain == 'fan' and trigger.payload == 'OFF' }}"
            sequence:
              - service: fan.turn_off
                target: { entity_id: "{{ target }}" }
          - conditions: "{{ domain == 'light' and trigger.payload == 'ON' }}"
            sequence:
              - service: light.turn_on
                target: { entity_id: "{{ target }}" }
          - conditions: "{{ domain == 'light' and trigger.payload == 'OFF' }}"
            sequence:
              - service: light.turn_off
                target: { entity_id: "{{ target }}" }
          - conditions: "{{ domain == 'switch' }}"
            sequence:
              - service: "switch.turn_{{ 'on' if trigger.payload == 'ON' else 'off' }}"
                target: { entity_id: "{{ target }}" }
```

A percentage (a fan's speed) is the next command topic — `popka/<domain>/<object>/set` with a number, and
`fan.set_percentage` in the same automation.

## 3. The panel: the broker and the entities

`studio/secrets/mqtt.json` (this Mac only, not in git; the editor writes it into the build as `mqtt_net.h`):

```json
{
  "host": "homeassistant.local",
  "port": 1883,
  "user": "popka",
  "password": "…",
  "prefix": "homeassistant",
  "entities": ["fan.ac_fan"]
}
```

The editor force-enables Wi-Fi for a build with a broker. The firmware joins the network picked in the editor and keeps
it, then connects and follows the entities.

## 4. Trying it without the screen

The serial console has the `ha` command:

```
ha                     the broker, the entities and their state
ha add fan.ac_fan      follow it (state and attributes)
ha on fan.ac_fan       publish ON  → the automation → fan.turn_on
ha off fan.ac_fan      publish OFF
ha pub some/topic hi   a raw publish, to try a topic by hand
```

The log lines to look for:

```
ha: wifi joined, -52 dBm
ha: mqtt → mqtt://homeassistant.local:1883
ha: mqtt connected
ha: following fan.ac_fan
ha: fan.ac_fan on
```

Nothing of this runs while a project has no tiles and no broker: the code is in `ha.h`, and without `mqtt_net.h` it says
`ha: no broker`.
