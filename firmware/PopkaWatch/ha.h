// ha.h — Home Assistant over MQTT: the panel's window into the house.
//
// The board joins the Wi-Fi picked in the editor and keeps it (hclk_holds: HCLK_HOLD_HA), opens one MQTT connection to the broker and
// follows the entities it was told to follow. States come as Home Assistant's MQTT statestream publishes them —
// <prefix>/<domain>/<object>/state ("on", "off") and …/attributes (the JSON: percentage, friendly_name…); commands go
// to popka/<domain>/<object>/set ("ON", "OFF", a number, PLAYPAUSE…), which a small automation on the HA side turns into
// the entity's service call (docs/home-assistant/mqtt.md). Nothing here knows about a particular device: a fan, a light
// and a switch are the same three topics.
//
// The broker is the editor's (secrets/mqtt.json, written into the build copy as mqtt_net.h: never in git, never in a
// project), like the Wi-Fi password. Without it this file builds nothing and says so.
#pragma once
#ifndef __EMSCRIPTEN__
#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <mqtt_client.h>

#ifndef PW_MQTT_HOST
#define PW_MQTT_HOST ""  // (no secrets/mqtt.json: no broker — the whole half is not started)
#endif
#ifndef PW_MQTT_PORT
#define PW_MQTT_PORT 1883
#endif
#ifndef PW_MQTT_USER
#define PW_MQTT_USER ""
#endif
#ifndef PW_MQTT_PASS
#define PW_MQTT_PASS ""
#endif
#ifndef PW_HA_PREFIX
#define PW_HA_PREFIX "homeassistant"  // the statestream's publish prefix
#endif
#ifndef PW_HA_ENTITIES
#define PW_HA_ENTITIES ""  // "fan.ac_fan,light.kitchen" — followed from the start (the editor's list; the tiles' too)
#endif

#define HA_MAX 8      // entities the panel follows (one per tile on the screens)
#define HA_ID 80      // "domain.object_id" (the editor's entity ids can be long: fan.spalnia_..._fan_019e00)
#define HA_TOPIC 160
#define HA_PAY 2048   // a media_player's attributes are bigger than a fan's

// (wxfetch.h — the weather from Open-Meteo; a weather entity's state goes there too)
#if FN_WIFI && !defined(__EMSCRIPTEN__)
void wx_ha_got(int16_t now, int16_t feels, const char *state, const char *name);
#endif

struct HaEntity {
  char id[HA_ID];        // "fan.ac_fan"
  char topic[HA_TOPIC];  // <prefix>/fan/ac_fan/state — what the tiles ask about
  volatile int8_t on;    // -1 — not known yet, 0 — off, 1 — on
  volatile int16_t pct;  // -1 — not known, else 0..100 (a fan's speed, a light's brightness, a player's volume)
  volatile bool subbed;
  char st[24];           // the state word: "on", "off", "playing", "idle", "cloudy"…
  char name[40];         // friendly_name
  char title[64];        // media_player: media_title
  char artist[64];       // media_player: media_artist
  int16_t temp;          // a weather's temperature; a sensor's own state is its number ("21.5")
  int16_t feels;         // a weather's apparent temperature (feels_like / apparent_temperature)
};

static HaEntity ha_ents[HA_MAX];
static int ha_n;
static portMUX_TYPE ha_mux = portMUX_INITIALIZER_UNLOCKED;
static esp_mqtt_client_handle_t ha_client;
static volatile bool ha_up;      // the broker: connected
static volatile bool ha_wifi_held;

// ---------- The entities ----------
static HaEntity *ha_find(const char *id) {
  for (int i = 0; i < ha_n; i++)
    if (!strcmp(ha_ents[i].id, id)) return &ha_ents[i];
  return nullptr;
}

static HaEntity *ha_add_ent(const char *id) {
  HaEntity *e = ha_find(id);
  if (e) return e;
  if (ha_n >= HA_MAX || !strchr(id, '.')) return nullptr;
  e = &ha_ents[ha_n++];
  strlcpy(e->id, id, sizeof(e->id));
  snprintf(e->topic, sizeof(e->topic), "%s/%s/state", PW_HA_PREFIX, id);  // ("fan.ac_fan" → ".../fan/ac_fan/state")
  for (char *p = e->topic; *p; p++)
    if (*p == '.') *p = '/';
  e->on = -1, e->pct = -1, e->subbed = false;
  e->st[0] = e->name[0] = e->title[0] = e->artist[0] = 0;
  e->temp = INT16_MIN, e->feels = INT16_MIN;
  return e;
}

int8_t ha_state(const char *id) {  // -1 — not known yet, 0 — off, 1 — on
  HaEntity *e = ha_find(id);
  return e ? e->on : -1;
}

int16_t ha_percent(const char *id) {
  HaEntity *e = ha_find(id);
  return e ? e->pct : -1;
}

// A sensor's (a weather's) number: INT16_MIN — not known yet. A temperature sensor's state is the number itself
int16_t ha_temp(const char *id) {
  HaEntity *e = ha_find(id);
  return e ? e->temp : INT16_MIN;
}

// A media player: its words and level, copied for the screen (the MQTT task writes them on core 0)
bool ha_media(const char *id, char *title, size_t tn, char *artist, size_t an, char *st, size_t sn, int8_t *vol, int8_t *on) {
  HaEntity *e = ha_find(id);
  if (!e) return false;
  portENTER_CRITICAL(&ha_mux);
  if (title) strlcpy(title, e->title, tn);
  if (artist) strlcpy(artist, e->artist, an);
  if (st) strlcpy(st, e->st, sn);
  if (vol) *vol = e->pct;
  if (on) *on = e->on;
  portEXIT_CRITICAL(&ha_mux);
  return true;
}

// A weather entity: its numbers, state and name, copied for the frame task
bool ha_weather(const char *id, int16_t *temp, char *st, size_t sn, char *name, size_t nn, int16_t *feels = nullptr) {
  HaEntity *e = ha_find(id);
  if (!e) return false;
  portENTER_CRITICAL(&ha_mux);
  if (temp) *temp = e->temp;
  if (feels) *feels = e->feels;
  if (st) strlcpy(st, e->st, sn);
  if (name) strlcpy(name, e->name, nn);
  portEXIT_CRITICAL(&ha_mux);
  return e->temp != INT16_MIN && e->st[0];
}

// ---------- The broker ----------
static void ha_subscribe(HaEntity *e) {
  if (!ha_client || !ha_up || e->subbed) return;
  char attrs[HA_TOPIC + 8];
  snprintf(attrs, sizeof(attrs), "%.*sattributes", (int)strlen(e->topic) - 5, e->topic);  // .../state → .../attributes
  esp_mqtt_client_subscribe(ha_client, e->topic, 1);
  esp_mqtt_client_subscribe(ha_client, attrs, 1);
  e->subbed = true;
  LOG("ha: following %s\n", e->id);
}

static void ha_event(void *, esp_event_base_t, int32_t id, void *data) {
  auto *ev = (esp_mqtt_event_handle_t)data;
  if (id == MQTT_EVENT_CONNECTED) {
    ha_up = true;
    for (int i = 0; i < ha_n; i++) ha_ents[i].subbed = false;
    for (int i = 0; i < ha_n; i++) ha_subscribe(&ha_ents[i]);  // (a fresh session: everything again)
    LOG("ha: mqtt connected\n");
  } else if (id == MQTT_EVENT_DISCONNECTED) {
    ha_up = false;
    LOG("ha: mqtt lost\n");
  } else if (id == MQTT_EVENT_DATA) {
    if (ev->topic_len > HA_TOPIC + 16 || ev->data_len > HA_PAY) return;
    char topic[HA_TOPIC + 24], payload[HA_PAY + 1];
    const int tn = min(ev->topic_len, (int)sizeof(topic) - 1), pn = min(ev->data_len, (int)sizeof(payload) - 1);
    memcpy(topic, ev->topic, tn), topic[tn] = 0;
    memcpy(payload, ev->data, pn), payload[pn] = 0;
    for (int i = 0; i < ha_n; i++) {
      HaEntity *e = &ha_ents[i];
      if (!strncmp(topic, e->topic, strlen(e->topic))) {  // .../state
        const bool on = !strcmp(payload, "on") || !strcmp(payload, "open") || !strcmp(payload, "playing");
        if (e->on != (int8_t)on) LOG("ha: %s %s\n", e->id, on ? "on" : "off");
        portENTER_CRITICAL(&ha_mux);
        strlcpy(e->st, payload, sizeof(e->st));
        e->on = on;
        if (!on && strncmp(e->id, "media_player.", 13)) e->pct = 0;  // (a player keeps its volume when paused)
        if (!strncmp(e->id, "sensor.", 7)) {  // (a sensor's state is its number: a temperature's "21.5")
          char *end = nullptr;
          const float v = strtof(payload, &end);
          if (end != payload && !*end) {
            const int16_t t = (int16_t)lroundf(v);
            if (t != e->temp) LOG("ha: %s %d C\n", e->id, t);
            e->temp = t;
          }
        }
        portEXIT_CRITICAL(&ha_mux);
      } else if (strlen(topic) == strlen(e->topic) + 5 && !strncmp(topic, e->topic, strlen(e->topic) - 6) &&
                 !strcmp(topic + strlen(topic) - 11, "/attributes")) {
        JsonDocument doc;  // (a fan's percentage, a light's brightness, a player's words, a weather's number)
        if (!deserializeJson(doc, payload, pn)) {
          portENTER_CRITICAL(&ha_mux);
          if (doc["percentage"].is<int>()) e->pct = doc["percentage"].as<int>();
          else if (doc["brightness"].is<int>()) e->pct = doc["brightness"].as<int>() * 100 / 255;
          if (doc["volume_level"].is<float>() || doc["volume_level"].is<int>())
            e->pct = (int16_t)lroundf(doc["volume_level"].as<float>() * 100);
          if (doc["friendly_name"].is<const char *>()) strlcpy(e->name, doc["friendly_name"].as<const char *>(), sizeof(e->name));
          if (doc["media_title"].is<const char *>()) strlcpy(e->title, doc["media_title"].as<const char *>(), sizeof(e->title));
          if (doc["media_artist"].is<const char *>()) strlcpy(e->artist, doc["media_artist"].as<const char *>(), sizeof(e->artist));
          if (doc["temperature"].is<float>() || doc["temperature"].is<int>())
            e->temp = (int16_t)lroundf(doc["temperature"].as<float>());
          // (HA's own integrations call it apparent_temperature; Yandex's feels_like)
          if (doc["apparent_temperature"].is<float>() || doc["apparent_temperature"].is<int>())
            e->feels = (int16_t)lroundf(doc["apparent_temperature"].as<float>());
          else if (doc["feels_like"].is<float>() || doc["feels_like"].is<int>())
            e->feels = (int16_t)lroundf(doc["feels_like"].as<float>());
          portEXIT_CRITICAL(&ha_mux);
#if FN_WIFI && !defined(__EMSCRIPTEN__)
          if (!strncmp(e->id, "weather.", 8)) {  // (the face's pill and the Weather screens)
            int16_t t = INT16_MIN, fl = INT16_MIN;
            char st[24] = {}, nm[40] = {};
            ha_weather(e->id, &t, st, sizeof(st), nm, sizeof(nm), &fl);
            if (t != INT16_MIN && st[0]) wx_ha_got(t, fl, st, nm);
          }
#endif
        }
      }
    }
  }
}

static bool ha_publish(const char *topic, const char *payload) {
  if (!ha_client || !ha_up) return false;
  return esp_mqtt_client_publish(ha_client, topic, payload, 0, 1, 0) >= 0;
}

// "fan.ac_fan" → popka/fan/ac_fan/set
static bool ha_cmd_topic(const char *id, char *topic, size_t n) {
  char dom[HA_ID];
  strlcpy(dom, id, sizeof(dom));
  char *dot = strchr(dom, '.');
  if (!dot) return false;
  *dot = '/';
  snprintf(topic, n, "popka/%s/set", dom);
  return true;
}

bool ha_set(const char *id, bool on) {  // "fan.ac_fan" → popka/fan/ac_fan/set "ON" | "OFF"
  HaEntity *e = ha_add_ent(id);
  if (!e) return false;
  char topic[HA_TOPIC];
  if (!ha_cmd_topic(id, topic, sizeof(topic))) return false;
  const bool sent = ha_publish(topic, on ? "ON" : "OFF");
  LOG("ha: %s → %s%s\n", on ? "ON" : "OFF", topic, sent ? "" : " (broker not up)");
  if (sent) e->on = on ? 1 : 0, e->pct = on ? e->pct : 0;  // (optimistic: the state topic confirms it)
  return sent;
}

bool ha_set_pct(const char *id, int pct) {  // "fan.ac_fan" → popka/fan/ac_fan/set "40"
  HaEntity *e = ha_add_ent(id);
  if (!e) return false;
  pct = constrain(pct, 0, 100);
  char topic[HA_TOPIC], payload[8];
  if (!ha_cmd_topic(id, topic, sizeof(topic))) return false;
  snprintf(payload, sizeof(payload), "%d", pct);
  const bool sent = ha_publish(topic, payload);
  LOG("ha: %s%% → %s%s\n", payload, topic, sent ? "" : " (broker not up)");
  if (sent) e->on = 1, e->pct = pct;  // (optimistic)
  return sent;
}

bool ha_media_cmd(const char *id, const char *cmd) {  // "media_player.kabinet" → popka/media_player/kabinet/set "PLAYPAUSE"
  char topic[HA_TOPIC];
  if (!ha_cmd_topic(id, topic, sizeof(topic))) return false;
  const bool sent = ha_publish(topic, cmd);
  LOG("ha: %s → %s%s\n", cmd, topic, sent ? "" : " (broker not up)");
  return sent;
}

void ha_follow(const char *id) {
  HaEntity *e = ha_add_ent(id);
  if (!e) return (void)LOG("ha: no room for %s\n", id);
  ha_subscribe(e);
}

// ---------- Wi-Fi and the connection, in their own task on core 0 ----------
static void ha_net_task(void *) {
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      if (!ha_wifi_held) ha_wifi_held = true, hclk_holds |= HCLK_HOLD_HA, halo_stay_awake(true);
      WiFi.mode(WIFI_STA);
      WiFi.begin(hclk_ssid, hclk_pass);
      for (int i = 0; i < 60 && WiFi.status() != WL_CONNECTED; i++) vTaskDelay(pdMS_TO_TICKS(250));  // 15 s
      if (WiFi.status() != WL_CONNECTED) {
        LOG("ha: wifi not joined, trying again\n");
        vTaskDelay(pdMS_TO_TICKS(5000));
        continue;
      }
      LOG("ha: wifi joined, %d dBm\n", (int)WiFi.RSSI());
    }
    if (!ha_client) {
      char uri[96];
      snprintf(uri, sizeof(uri), "mqtt://%s:%d", PW_MQTT_HOST, (int)PW_MQTT_PORT);
      esp_mqtt_client_config_t c = {};
      c.broker.address.uri = uri;
      if (*PW_MQTT_USER) c.credentials.username = PW_MQTT_USER;
      if (*PW_MQTT_PASS) c.credentials.authentication.password = PW_MQTT_PASS;
      c.session.keepalive = 30;
      c.network.disable_auto_reconnect = false;
      c.network.reconnect_timeout_ms = 3000;
      c.buffer.size = HA_PAY, c.buffer.out_size = 1024;  // (a media player's attributes do not fit 1024)
      c.task.priority = 3, c.task.stack_size = 6144;      // (below the frame engine's 5: it never waits for the net)
      ha_client = esp_mqtt_client_init(&c);
      if (!ha_client) {
        LOG("ha: no MQTT client (memory)\n");
        vTaskDelay(pdMS_TO_TICKS(5000));
        continue;
      }
      esp_mqtt_client_register_event(ha_client, (esp_mqtt_event_id_t)ESP_EVENT_ANY_ID, ha_event, nullptr);
      esp_mqtt_client_start(ha_client);
      LOG("ha: mqtt → %s\n", uri);
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

static void ha_command(const char *a) {
  if (!*a) {
    LOG("ha: broker %s:%d, %d entities\n", PW_MQTT_HOST, (int)PW_MQTT_PORT, ha_n);
    for (int i = 0; i < ha_n; i++) {
      HaEntity &e = ha_ents[i];
      if (!strncmp(e.id, "weather.", 8))
        LOG("ha:   %s %s, %d C (feels %d)\n", e.id, e.st[0] ? e.st : "?", e.temp == INT16_MIN ? 0 : e.temp,
            e.feels == INT16_MIN ? e.temp : e.feels);
      else if (!strncmp(e.id, "media_player.", 13))
        LOG("ha:   %s %s, %s - %s, vol %d\n", e.id, e.st[0] ? e.st : "?", e.title, e.artist, e.pct);
      else if (!strncmp(e.id, "sensor.", 7))
        LOG("ha:   %s %s C\n", e.id, e.temp == INT16_MIN ? "?" : String(e.temp).c_str());
      else
        LOG("ha:   %s %s%s%s\n", e.id, e.on < 0 ? "unknown" : e.on ? "on" : "off",
            e.pct >= 0 ? ", " : "", e.pct >= 0 ? String(e.pct).c_str() : "");
    }
    return;
  }
  char cmd[8] = {}, id[HA_ID] = {};
  if (sscanf(a, "%7s %79s", cmd, id) < 1) return;
  if (!strcmp(cmd, "add") && *id) return ha_follow(id);
  if (!strcmp(cmd, "on") && *id) return (void)ha_set(id, true);
  if (!strcmp(cmd, "off") && *id) return (void)ha_set(id, false);
  if (!strcmp(cmd, "pct") && *id) {  // (a level: ha pct fan.ac_fan 40)
    int pct = 0;
    if (sscanf(a, "%*s %*s %d", &pct) == 1) return (void)ha_set_pct(id, pct);
    return;
  }
  if (!strcmp(cmd, "pub")) {  // (a raw publish, to try a topic by hand: ha pub some/topic hi)
    const char *t = strchr(a, ' ') ? strchr(a, ' ') + 1 : "";
    char topic[HA_TOPIC] = {};
    sscanf(t, "%159s", topic);
    const char *payload = strchr(t, ' ') ? strchr(t, ' ') + 1 : "";
    LOG("ha: pub %s = %s → %s\n", topic, payload, ha_publish(topic, payload) ? "sent" : "not sent");
    return;
  }
  LOG("ha: ha | ha add <entity> | ha on|off <entity> | ha pct <entity> <0-100> | ha pub <topic> <payload>\n");
}

static void ha_begin() {
  if (!*PW_MQTT_HOST) {
    LOG("ha: no broker — set it in PopkaStudio (Settings → Home Assistant)\n");
    return;
  }
  char list[640];  // (copied once: strtok_r keeps its own place in it)
  strlcpy(list, PW_HA_ENTITIES, sizeof(list));
  for (char *save = nullptr, *id = strtok_r(list, ",", &save); id; id = strtok_r(nullptr, ",", &save))
    if (*id) ha_add_ent(id);
  halo_command("ha", ha_command);
  xTaskCreatePinnedToCore(ha_net_task, "ha_net", 6144, nullptr, 2, nullptr, 0);
  LOG("ha: start, broker %s:%d\n", PW_MQTT_HOST, (int)PW_MQTT_PORT);
}
#endif  // __EMSCRIPTEN__
