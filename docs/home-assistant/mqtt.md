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

## 5. What this board uses (the house's four breezers, the weather, Sonos)

The GUITION project `projects/home.json` follows eight entities:

```
fan.spalnia_ballu_oneair_asp_100_019e00_fan_019e00     Спальня
fan.detskaia_ballu_oneair_asp_100_943068_fan_943068    Детская
fan.zal_ballu_oneair_asp_100_bf4bfc_fan_bf4bfc        Зал
fan.rabochaia_ballu_oneair_asp_100_bffca8_fan_bffca8  Рабочая
weather.yandex_pogoda                                   the weather (now + feels like)
media_player.kabinet                                    Sonos, the study
sensor.atc_7d22_temperature                             the living room's temperature («дома в зале …»)
sensor.0xa4c138e484b9f36e_temperature                    the bedroom's («… в спальне …»)
```

A temperature sensor's state is the number itself ("21.5") — ha.h keeps it as the entity's temp. The weather's
attributes must also carry the apparent temperature: the template below publishes both `feels_like` (Yandex) and
`apparent_temperature` (HA's own integrations); the panel takes whichever is there.

The Ballu bridge publishes the fans as `fan` entities with seven speed steps; HA's `percentage` is the usual
0..100, and `fan.set_percentage` maps it to the bridge's 1..7. The tile's ruler sends the 0..100 value.

### 5a. Without `mqtt_statestream`: the state bridge

If `mqtt_statestream` is not enabled, the same `homeassistant/<domain>/<object>/state` and `…/attributes` topics can
be published by a small automation. This is the one installed here (`id: popka_panel_states`):

```yaml
automation:
  - id: popka_panel_states
    alias: "Popka panel: states"
    mode: queued
    max: 10
    trigger:
      - platform: state
        entity_id:
          - fan.spalnia_ballu_oneair_asp_100_019e00_fan_019e00
          - fan.detskaia_ballu_oneair_asp_100_943068_fan_943068
          - fan.zal_ballu_oneair_asp_100_bf4bfc_fan_bf4bfc
          - fan.rabochaia_ballu_oneair_asp_100_bffca8_fan_bffca8
          - weather.yandex_pogoda
          - media_player.kabinet
          - sensor.atc_7d22_temperature
          - sensor.0xa4c138e484b9f36e_temperature
      - platform: time_pattern
        minutes: "/1"
    action:
      - repeat:
          for_each:
            - fan.spalnia_ballu_oneair_asp_100_019e00_fan_019e00
            - fan.detskaia_ballu_oneair_asp_100_943068_fan_943068
            - fan.zal_ballu_oneair_asp_100_bf4bfc_fan_bf4bfc
            - fan.rabochaia_ballu_oneair_asp_100_bffca8_fan_bffca8
            - weather.yandex_pogoda
            - media_player.kabinet
            - sensor.atc_7d22_temperature
            - sensor.0xa4c138e484b9f36e_temperature
          sequence:
            - service: mqtt.publish
              data:
                topic: >-
                  homeassistant/{{ repeat.item.split('.')[0] }}/{{ repeat.item.split('.')[1] }}/state
                payload: "{{ states(repeat.item) }}"
                retain: true
            - service: mqtt.publish
              data:
                topic: >-
                  homeassistant/{{ repeat.item.split('.')[0] }}/{{ repeat.item.split('.')[1] }}/attributes
                payload: >-
                  {% if repeat.item.startswith('weather.') %}
                  {{ {'temperature': state_attr(repeat.item, 'temperature'),
                      'feels_like': state_attr(repeat.item, 'feels_like'),
                      'apparent_temperature': state_attr(repeat.item, 'apparent_temperature'),
                      'humidity': state_attr(repeat.item, 'humidity'),
                      'pressure': state_attr(repeat.item, 'pressure'),
                      'friendly_name': state_attr(repeat.item, 'friendly_name')} | to_json }}
                  {% elif repeat.item.startswith('media_player.') %}
                  {{ {'media_title': state_attr(repeat.item, 'media_title'),
                      'media_artist': state_attr(repeat.item, 'media_artist'),
                      'volume_level': state_attr(repeat.item, 'volume_level'),
                      'source': state_attr(repeat.item, 'source'),
                      'friendly_name': state_attr(repeat.item, 'friendly_name')} | to_json }}
                  {% else %}{{ states[repeat.item].attributes | to_json }}{% endif %}
                retain: true
```

The weather entity's attributes contain a datetime that `to_json` cannot serialize; the template above publishes only the
fields the panel reads. The fan's full attributes are JSON-safe.

### 5b. Commands (fan level, Sonos)

The command automation (`id: popka_panel_commands`) adds the fan percentage and the media player:

```yaml
automation:
  - id: popka_panel_commands
    alias: "Popka panel: commands"
    mode: queued
    max: 20
    trigger:
      - platform: mqtt
        topic: "popka/+/+/set"
    variables:
      domain: "{{ trigger.topic.split('/')[1] }}"
      object: "{{ trigger.topic.split('/')[2] }}"
      target: "{{ domain ~ '.' ~ object }}"
      payload: "{{ trigger.payload }}"
    action:
      - choose:
          - conditions: "{{ domain == 'fan' and payload == 'ON' }}"
            sequence: [{ service: fan.turn_on, target: { entity_id: "{{ target }}" } }]
          - conditions: "{{ domain == 'fan' and payload == 'OFF' }}"
            sequence: [{ service: fan.turn_off, target: { entity_id: "{{ target }}" } }]
          - conditions: "{{ domain == 'fan' and payload | is_number }}"
            sequence:
              - service: fan.set_percentage
                target: { entity_id: "{{ target }}" }
                data: { percentage: "{{ payload | int }}" }
          - conditions: "{{ domain == 'light' and payload == 'ON' }}"
            sequence: [{ service: light.turn_on, target: { entity_id: "{{ target }}" } }]
          - conditions: "{{ domain == 'light' and payload == 'OFF' }}"
            sequence: [{ service: light.turn_off, target: { entity_id: "{{ target }}" } }]
          - conditions: "{{ domain == 'light' and payload | is_number }}"
            sequence:
              - service: light.turn_on
                target: { entity_id: "{{ target }}" }
                data: { brightness_pct: "{{ payload | int }}" }
          - conditions: "{{ domain == 'switch' }}"
            sequence:
              - service: "switch.turn_{{ 'on' if payload == 'ON' else 'off' }}"
                target: { entity_id: "{{ target }}" }
          - conditions: "{{ domain == 'media_player' and payload == 'PLAYPAUSE' }}"
            sequence: [{ service: media_player.media_play_pause, target: { entity_id: "{{ target }}" } }]
          - conditions: "{{ domain == 'media_player' and payload == 'NEXT' }}"
            sequence: [{ service: media_player.media_next_track, target: { entity_id: "{{ target }}" } }]
          - conditions: "{{ domain == 'media_player' and payload == 'PREV' }}"
            sequence: [{ service: media_player.media_previous_track, target: { entity_id: "{{ target }}" } }]
          - conditions: "{{ domain == 'media_player' and payload[:4] == 'VOL ' }}"
            sequence:
              - service: media_player.volume_set
                target: { entity_id: "{{ target }}" }
                data: { volume_level: "{{ (payload.split(' ')[1] | int) / 100 }}" }
```
