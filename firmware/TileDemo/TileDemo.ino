// TileDemo — how Fluvy's tiles would look and move on the 4″ panel, with test data (no Home Assistant).
//
// A 2 × 2 grid of tiles in Fluvy's "Sage" palette: the warm-free card, the icon in a white circle, the pill switch, the
// name, the state line ("On · 70 %") and the precision ruler along the bottom with its knob. Tap a card toggles it, a
// drag on its ruler sets the level — the animation is the springs the rest of Halo uses.
//
// This is a sketch of its own, not the watch firmware: to look at the design before it becomes a layer in the editor
// (face.h, tile.h). Build for the GUITION 4″ panel:
//
//   .venv/bin/python tools/halo_assets.py firmware/TileDemo
//   .tools/bin/arduino-cli compile --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,FlashMode=qio,\
//     PartitionScheme=app3M_fat9M_16MB,UploadSpeed=460800" --build-property compiler.cpp.extra_flags=-DHALO_BOARD_GUITION4848 \
//     --libraries lib --build-path build/TileDemo firmware/TileDemo
//
// and upload it with -p /dev/cu.wchusbserial… (or press Load in PopkaStudio afterwards to put the watch back).
#pragma GCC optimize("O3", "fast-math")
#include <Halo.h>
#include "src/halo_assets.h"

// Fluvy's "Sage" palette: the page, the card, the border, the ink, the accent, the quiet parts
#define C_PAGE 0xEDF1EA
#define C_BG 0xFCFDFB
#define C_BORDER 0xE3E8DE
#define C_INK 0x2B3A28
#define C_ACCENT 0x4F6B4A
#define C_SOFT 0xDFE9DA
#define C_WHITE 0xFFFFFF

// The grid: two cards across, a margin and a gap between them
static const float M = 14, GAP = 12;
static const float CW = (HALO_W - 2 * M - GAP) / 2;  // 220
static const float CH = (HALO_H - 2 * M - GAP) / 2;
static const float R = 20;                           // the corner (Fluvy: ~9 % of the card's side)

// What a tile is: the demo's own four devices
struct Tile {
  const char *name;      // "AC Fan"
  const char *entity;    // "fan.ac_fan" — what Home Assistant would be asked one day
  const char *icon;      // a glyph of t_icon
  uint32_t tint;         // the icon's colour (the accent for all of them here)
  bool on;
  float want;            // the level it goes back to when switched on
  HaloSpring p_on, p_pct;
};

static Tile tiles[4] = {
    {"AC Fan", "fan.ac_fan", "\uF863", C_ACCENT, true, 70},
    {"Ceiling", "light.ceiling", "\uF0EB", C_ACCENT, true, 40},
    {"Coffee", "switch.coffee", "\uF011", C_ACCENT, false, 100},
    {"Blinds", "cover.blinds", "\uF2D0", C_ACCENT, true, 60},
};
static HaloSpringK k_toggle, k_level;
static const void *owner;  // the tile the finger belongs to
static int drag_tile = -1, drag_ruler = -1;

// ---------- The geometry of one card ----------
static void card_rect(int i, float &x0, float &y0, float &x1, float &y1) {
  x0 = M + (i % 2) * (CW + GAP), y0 = M + (i / 2) * (CH + GAP);
  x1 = x0 + CW, y1 = y0 + CH;
}

static int tile_at(float x, float y) {
  for (int i = 0; i < 4; i++) {
    float x0, y0, x1, y1;
    card_rect(i, x0, y0, x1, y1);
    if (x >= x0 && x <= x1 && y >= y0 && y <= y1) return i;
  }
  return -1;
}

static void toggle(int i) {
  tiles[i].on = !tiles[i].on;
  tiles[i].p_on.target = tiles[i].on ? 1 : 0;
  tiles[i].p_pct.target = tiles[i].on ? tiles[i].want : 0;
}

static void set_level(int i, float v) {
  tiles[i].want = constrain(v, 0, 100);
  tiles[i].on = tiles[i].want > 0.5f;
  tiles[i].p_on.target = tiles[i].on ? 1 : 0;
  tiles[i].p_pct.target = tiles[i].on ? tiles[i].want : 0;
}

static void update(float dt) {
  halo_finger_update();
  const HaloFinger &f = halo_finger;
  if (f.pressed && (drag_tile = tile_at(f.x, f.y)) >= 0) owner = &tiles[drag_tile];
  if (f.drag_start && f.owner == owner && drag_tile >= 0) {
    float x0, y0, x1, y1;
    card_rect(drag_tile, x0, y0, x1, y1);
    if (f.y0 > y1 - 46) drag_ruler = drag_tile;  // a drag that began on the card's ruler
  }
  if (drag_ruler >= 0 && f.dragging) {
    float x0, y0, x1, y1;
    card_rect(drag_ruler, x0, y0, x1, y1);
    set_level(drag_ruler, (f.x - (x0 + 20)) * 100 / (x1 - x0 - 40));
  }
  if (f.released) {
    if (drag_ruler >= 0) drag_ruler = -1;
    else if (f.tap && drag_tile >= 0 && f.owner == owner) toggle(drag_tile);
    drag_tile = -1, owner = nullptr;
  }
  for (int i = 0; i < 4; i++) {
    Tile &t = tiles[i];
    halo_spring_run(t.p_on, k_toggle, dt), halo_spring_run(t.p_pct, k_level, dt);
    // A spring still on its way: the card is asked for again next frame (the engine draws only what was damaged)
    if (fabsf(t.p_on.x - t.p_on.target) > 0.002f || fabsf(t.p_on.v) > 0.02f || fabsf(t.p_pct.x - t.p_pct.target) > 0.2f ||
        fabsf(t.p_pct.v) > 1.0f) {
      float x0, y0, x1, y1;
      card_rect(i, x0, y0, x1, y1);
      halo_damage(x0 - 1, y0 - 1, x1 + 1, y1 + 1);
    }
  }
}

// ---------- The drawing ----------
static void draw_tile(int i) {
  const Tile &t = tiles[i];
  float x0, y0, x1, y1;
  card_rect(i, x0, y0, x1, y1);

  // The card: a hairline of the border under the fill
  halo_rrect(x0 - 1, y0 - 1, x1 + 1, y1 + 1, R + 1, C_BORDER);
  halo_rrect(x0, y0, x1, y1, R, C_BG);

  // The icon: a white circle, the glyph in its middle
  const float icx = x0 + 20 + 28, icy = y0 + 20 + 28;
  halo_circle(icx, icy, 28, C_SOFT);
  halo_text(t_icon, t.icon, icx, icy - halo_text_mid(t_icon, t.icon), t.tint, 1, 1);

  // The switch: the track fills as it turns on, the hand travels
  const float sw = 62, sh = 32, sx = x1 - 18 - sw, sy = y0 + 22;
  halo_rrect(sx, sy, sx + sw, sy + sh, sh / 2, t.p_on.x > 0.5f ? C_ACCENT : C_SOFT);
  halo_circle(sx + sh / 2 + t.p_on.x * (sw - sh), sy + sh / 2, sh / 2 - 4, C_WHITE);

  // The name and the state line
  halo_text(t_label, t.name, x0 + 20, y0 + 96, C_INK);
  char line[24];
  const int pct = (int)(t.p_pct.x + 0.5f);
  if (t.p_on.x > 0.5f) snprintf(line, sizeof(line), "On \u00B7 %d %%", pct);
  else snprintf(line, sizeof(line), "Off");
  halo_text(t_state, line, x0 + 20, y0 + 124, C_ACCENT);

  // The ruler: nine ticks, the ones behind the level in the accent, the hand on it
  const float rl0 = x0 + 20, rl1 = x1 - 20, rly = y1 - 28, span = rl1 - rl0, step = span / 8;
  const float at = rl0 + span * t.p_pct.x / 100;
  for (int k = 0; k < 9; k++) {
    const float x = rl0 + k * step;
    const bool lit = x <= at + 0.5f;
    halo_rrect(x - 1.2f, rly - 9, x + 1.2f, rly + 9, 1.2f, lit ? C_ACCENT : C_SOFT);
  }
  halo_circle(at, rly, 13, C_SOFT);
  halo_circle(at, rly, 11, C_WHITE);
  halo_circle(at, rly, 4, C_ACCENT);
}

static void draw() {
  halo_rect(0, 0, HALO_W, HALO_H, C_PAGE);
  for (int i = 0; i < 4; i++) draw_tile(i);
}

void setup() {
  k_toggle = halo_spring(HALO_M3_FAST);
  k_level = halo_spring(HALO_M3_DEFAULT);
  for (int i = 0; i < 4; i++)
    halo_spring_set(tiles[i].p_on, tiles[i].on ? 1 : 0), halo_spring_set(tiles[i].p_pct, tiles[i].on ? tiles[i].want : 0);
  HaloConfig cfg;
  cfg.name = "TileDemo";
  cfg.brightness = 200;
  cfg.buffers = 3;
  halo_begin(update, draw, cfg);
}

void loop() {
  halo_loop();
}
