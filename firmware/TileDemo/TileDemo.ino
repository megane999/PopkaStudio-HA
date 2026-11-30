// TileDemo — how a Fluvy-style tile would look and move on the 4″ panel, with test data (no Home Assistant).
//
// The card copies Fluvy's "Linen" tile: the warm card, the icon in a white circle, the pill switch, the name, the
// state line ("On · 70 %") and the precision ruler along the bottom with its knob. Tap toggles it (70 % ↔ off), a drag
// on the ruler sets the speed — the animation is the same springs the rest of Halo uses.
//
// This is a sketch of its own, not the watch firmware: to look at the design before it becomes a layer in the editor
// (face.h, tile.h). Build for the GUITION 4″ panel:
//
//   tools/bin/arduino-cli compile --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,FlashMode=qio,\
//   PartitionScheme=app3M_fat9M_16MB,UploadSpeed=460800" --build-property compiler.cpp.extra_flags=-DHALO_BOARD_GUITION4848 \
//   --libraries lib --build-path build/TileDemo firmware/TileDemo
//
// and upload it with -p /dev/cu.wchusbserial… (or press Load in PopkaStudio afterwards to put the watch back).
#pragma GCC optimize("O3", "fast-math")
#include <Halo.h>
#include "src/halo_assets.h"

// Fluvy's Linen palette (light): the card, the ink, the accent, the quiet parts, the white
#define C_PAGE 0xF0EAE5
#define C_BG 0xF1E7D2
#define C_BORDER 0xE3D6B8
#define C_INK 0x4C431D
#define C_ACCENT 0x846529
#define C_SOFT 0xE7DCBE
#define C_WHITE 0xFFFFFF

// The card and its parts, at 480 × 480
static const float X0 = 40, Y0 = 40, X1 = 440, Y1 = 440;
static const float R = 44;                  // the corner (Fluvy: ~9 % of the card's side)
static const float IX = X0 + 84, IY = Y0 + 84, IR = 52;  // the icon circle
static const float SX = X1 - 32 - 112, SY = Y0 + 50, SW = 112, SH = 58;  // the switch
static const float RL0 = X0 + 40, RL1 = X1 - 40, RLY = Y1 - 62;  // the ruler's line
static const int TICKS = 13;
static const float TICK_H = 20, TICK_W = 1.8f;

static HaloSpring p_on, p_pct;  // the switch's hand (0..1), the speed (0..100)
static HaloSpringK k_toggle, k_speed;
static bool on = true;
static float want_pct = 70;  // what the panel asks for when it is on
static bool drag_ruler;

static void toggle() {
  on = !on;
  p_on.target = on ? 1 : 0;
  p_pct.target = on ? want_pct : 0;
  halo_damage_all();
}

static void set_pct(float v) {
  want_pct = constrain(v, 0, 100);
  on = want_pct > 0.5f;
  p_on.target = on ? 1 : 0;
  p_pct.target = on ? want_pct : 0;
  halo_damage_all();
}

static void update(float dt) {
  halo_finger_update();
  const HaloFinger &f = halo_finger;
  if (f.pressed && f.x > X0 && f.x < X1 && f.y > Y0 && f.y < Y1) halo_finger_claim(&drag_ruler);
  if (f.drag_start && f.owner == &drag_ruler && f.y0 > RLY - 40) drag_ruler = true;  // a drag that began on the ruler
  if (drag_ruler && f.dragging) set_pct((f.x - RL0) * 100 / (RL1 - RL0));
  if (drag_ruler && f.released) drag_ruler = false;
  if (f.tap && f.owner == &drag_ruler) toggle();
  halo_spring_run(p_on, k_toggle, dt);
  halo_spring_run(p_pct, k_speed, dt);
}

static void draw() {
  halo_rect(0, 0, HALO_W, HALO_H, C_PAGE);

  // The card: a hairline of the border under the fill
  halo_rrect(X0 - 1, Y0 - 1, X1 + 1, Y1 + 1, R + 1, C_BORDER);
  halo_rrect(X0, Y0, X1, Y1, R, C_BG);

  // The icon: a white circle, the glyph in its middle
  halo_circle(IX, IY, IR, C_WHITE);
  halo_text(t_icon, "\uF863", IX, IY - halo_text_mid(t_icon, "\uF863"), C_INK, 1, 1);

  // The switch: the track darkens as it turns on, the hand travels
  const float k = p_on.x;
  const uint32_t track = k > 0.5f ? C_ACCENT : C_SOFT;
  halo_rrect(SX, SY, SX + SW, SY + SH, SH / 2, track);
  const float hx = SX + SH / 2 + k * (SW - SH);
  halo_circle(hx, SY + SH / 2, SH / 2 - 5, C_WHITE);

  // The name and the state line
  halo_text(t_label, "AC Fan", X0 + 32, Y0 + 186, C_INK);
  char line[32];
  const int pct = (int)(p_pct.x + 0.5f);
  if (p_on.x > 0.5f) snprintf(line, sizeof(line), "On \u00B7 %d %%", pct);
  else snprintf(line, sizeof(line), "Off");
  halo_text(t_state, line, X0 + 32, Y0 + 238, C_ACCENT);

  // The ruler: 13 ticks, the ones behind the speed in the accent, the hand on the level
  const float span = RL1 - RL0, step = span / (TICKS - 1);
  const float at = RL0 + span * p_pct.x / 100;
  for (int i = 0; i < TICKS; i++) {
    const float x = RL0 + i * step;
    const bool lit = x <= at + 0.5f;
    halo_rrect(x - TICK_W, RLY - TICK_H, x + TICK_W, RLY + TICK_H, TICK_W, lit ? C_ACCENT : C_SOFT);
  }
  halo_circle(at, RLY, 26, C_WHITE);
  halo_circle(at, RLY, 7, C_ACCENT);
}

void setup() {
  k_toggle = halo_spring(HALO_M3_FAST);
  k_speed = halo_spring(HALO_M3_DEFAULT);
  halo_spring_set(p_on, on ? 1 : 0);
  halo_spring_set(p_pct, on ? want_pct : 0);
  HaloConfig cfg;
  cfg.name = "TileDemo";
  cfg.brightness = 200;
  cfg.buffers = 3;
  halo_begin(update, draw, cfg);
}

void loop() {
  halo_loop();
}
