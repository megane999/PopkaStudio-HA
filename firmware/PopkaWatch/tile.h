// tile.h — the Fluvy-style tile: a device of the house as a card (a switch, a fan, a light, a cover…).
//
// A layer of its own (FL_TILE, layers.h: the name, the entity, the icon, the colours, two fonts). The card is Fluvy's
// "Sage" anatomy: the icon in a circle, the pill switch, the name, the state line ("On · 70 %") and the precision ruler
// with its knob — tap the card to switch it, drag along the ruler for the level.
//
// Where the state comes from: Home Assistant over MQTT (ha.h, the entity in the layer's sub), if the editor was given a
// broker; otherwise the card runs on its own demo numbers, so a project always shows something (and the editor's page,
// which has no broker, looks like the board).
#pragma once

#define TILE_MAX 32  // (one per layer index of a screen)
#define TILE_K 220.0f  // the card at k = 1: 220 × 220 px, two across on a 480 × 480 board

struct TileRun {
  bool ready;      // its springs were set
  bool on;         // the demo's own state, or the broker's last word
  float want;      // the level it goes back to when switched on
  HaloSpring p_on, p_pct;
  HaloView v;      // this frame's view: the card goes with its screen (to the gallery, under About)
  float x0, y0, x1, y1;  // its card on the screen, as it was last drawn (to ask for it again while it moves)
  uint32_t hold;   // until then the broker's word does not undo what the finger just did (the command is on its way)
  uint32_t color_card, color_accent, color_ink, qcard, qaccent, qink, fill;
  uint32_t bg, circle, soft, edge;
  bool colors_ready;
};
static TileRun tl_run[TILE_MAX];
static HaloSpringK tl_kfast, tl_kslow;
static int tl_finger = -1;  // the layer the finger is on
static bool tl_ruler;

// ---------- The colours the card needs from the layer's three ----------
static inline uint32_t tl_mix(uint32_t a, uint32_t b, float t) {  // a toward b
  const int r = (int)(((a >> 16 & 255) * (1 - t) + (b >> 16 & 255) * t) + 0.5f);
  const int g = (int)(((a >> 8 & 255) * (1 - t) + (b >> 8 & 255) * t) + 0.5f);
  const int bl = (int)(((a & 255) * (1 - t) + (b & 255) * t) + 0.5f);
  return (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)bl;
}

static uint32_t tl_hsl(float h, float s, float l) {  // h 0..360, s and l 0..1
  const float c = (1 - fabsf(2 * l - 1)) * s, hp = h / 60.0f;
  const float x = c * (1 - fabsf(fmodf(hp, 2.0f) - 1)), m = l - c / 2;
  float r = 0, g = 0, b = 0;
  if (hp < 1) r = c, g = x;
  else if (hp < 2) r = x, g = c;
  else if (hp < 3) g = c, b = x;
  else if (hp < 4) g = x, b = c;
  else if (hp < 5) r = x, b = c;
  else r = c, b = x;
  const int R = (int)((r + m) * 255 + 0.5f), G = (int)((g + m) * 255 + 0.5f), B = (int)((b + m) * 255 + 0.5f);
  return (uint32_t)R << 16 | (uint32_t)G << 8 | (uint32_t)B;
}

// Fluvy's accentFill: the accent's hue and a touch more of its colour, as a pale surface (dark card — a dark one). A plain
// mix of the accent into the card would wash the green out of Sage (#dfe9da is greener than such a mix gives)
static uint32_t tl_fill(uint32_t card, uint32_t accent) {
  const float r = (accent >> 16 & 255) / 255.0f, g = (accent >> 8 & 255) / 255.0f, b = (accent & 255) / 255.0f;
  const float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn;
  float h = 0;
  if (d > 0.0001f) h = mx == r ? 60 * fmodf((g - b) / d + 6, 6.0f) : mx == g ? 60 * ((b - r) / d + 2) : 60 * ((r - g) / d + 4);
  const float s = mx <= 0 ? 0 : d / (1 - fabsf(2 * (mx + mn) / 2 - 1));
  const float luma = (0.2126f * (card >> 16 & 255) + 0.7152f * (card >> 8 & 255) + 0.0722f * (card & 255)) / 255.0f;
  return tl_hsl(h, fminf(1, s + 0.09f), luma > 0.5f ? 0.885f : 0.22f);
}

// A colour exactly on the panel's 565 grid. Halo fills a colour that is not (a custom hex almost never is) with a 4×4
// Bayer pattern — right for photographs, but on a big flat card or a 3 px tick it reads as a dotted texture. The card and
// its ruler want the solid one: 5/6/5 bits, spread back to 8 (×8, ×4, ×8 — paint() then finds the same level, no dither)
static inline uint32_t tl_565(uint32_t rgb) {
  return (uint32_t)(((rgb >> 19 & 31) * 8) << 16 | ((rgb >> 10 & 63) * 4) << 8 | ((rgb >> 3 & 31) * 8));
}

// ---------- Home Assistant, when a broker was given ----------
#if FN_WIFI && !defined(__EMSCRIPTEN__)
#define TILE_HA 1
#endif

static void tl_init(TileRun &r) {
  r.ready = true, r.on = true, r.want = 70, r.v = HaloView{}, r.hold = 0;
  halo_spring_set(r.p_on, 1);
  halo_spring_set(r.p_pct, 70);
}

static void tl_set(const FaceLayer &L, int i, bool on, float want, bool send = true) {
  TileRun &r = tl_run[i];
  if (!r.ready) tl_init(r);
  r.on = on, r.want = constrain(want, 0.0f, 100.0f);
  r.p_on.target = r.on ? 1 : 0;
  r.p_pct.target = r.on ? r.want : 0;
#ifdef TILE_HA
  if (send && L.sub && *L.sub) ha_set(L.sub, on);
#endif
}

// ---------- The finger: a tap switches, a drag on the ruler sets the level ----------
// Its card for a scale k (L.k, plus the view's) round (x, y)
static void tl_box(float k, float x, float y, float &x0, float &y0, float &x1, float &y1) {
  const float h = TILE_K * k / 2;
  x0 = x - h, y0 = y - h, x1 = x + h, y1 = y + h;
}
static void tl_rect(const FaceLayer &L, float x, float y, float &x0, float &y0, float &x1, float &y1) {
  tl_box(L.k, x, y, x0, y0, x1, y1);
}

// What the card tells the broker: on/off, or a fan's and a light's level (0..100); a switch takes only on/off
static void tl_send(const FaceLayer &L, int i) {
#ifdef TILE_HA
  if (!L.sub || !*L.sub) return;
  TileRun &r = tl_run[i];
  tl_run[i].hold = halo_ms() + 700;  // (the broker's state is stale until the command gets there)
  const bool pct = !strncmp(L.sub, "fan.", 4) || !strncmp(L.sub, "light.", 6);
  if (r.on && pct && r.want > 0.5f) ha_set_pct(L.sub, (int)(r.want + 0.5f));
  else ha_set(L.sub, r.on);
#endif
}

static bool tile_touch(const FaceScreen &S) {
  const HaloFinger &f = halo_finger;
  if (!f.pressed && !f.dragging && !f.released) return false;
  if (f.pressed) {
    tl_finger = -1, tl_ruler = false;
    if (f.owner) return false;  // (the quick settings panel or a page gesture took it)
    for (int i = S.n - 1; i >= 0; i--) {
      const FaceLayer &L = S.layers[i];
      if (L.kind != FL_TILE || L.hidden) continue;
      float x0, y0, x1, y1;
      tl_rect(L, face_base_x(L) + L.dx, face_base_y(L) + L.dy, x0, y0, x1, y1);
      if (f.x >= x0 && f.x <= x1 && f.y >= y0 && f.y <= y1) {
        tl_finger = i;
        const float kk = L.k;
        // A press on the ruler claims the finger now (the page's swipe must not take it); the level itself moves
        // only with the finger, and the broker hears it once, on the release.
        if (f.y > y1 - 72 * kk && halo_finger_claim(&tl_run[i])) tl_ruler = true;
        break;
      }
    }
  }
  if (tl_finger < 0) return false;  // (the card keeps its finger from its press to its release)
  const FaceLayer &L = S.layers[tl_finger];
  TileRun &r = tl_run[tl_finger];
  if (!r.ready) tl_init(r);
  float x0, y0, x1, y1;
  tl_rect(L, face_base_x(L) + L.dx, face_base_y(L) + L.dy, x0, y0, x1, y1);
  const float k = L.k;
  if (f.drag_start) {
    if (f.y0 > y1 - 72 * k) {  // began on the ruler (as tall as it is at k)
      if (!halo_finger_claim(&tl_run[tl_finger])) return (tl_finger = -1), false;
      tl_ruler = true;
    } else if (f.horiz) {  // sideways: the page's, not the card's — let the navigation have it
      tl_finger = -1;
      return false;
    } else if (!halo_finger_claim(&tl_run[tl_finger])) {
      tl_finger = -1;
      return false;
    }
  }
  if (tl_ruler && f.dragging && !f.released) {
    const float v = (f.x - (x0 + 20 * k)) * 100 / (x1 - x0 - 40 * k);
    tl_set(L, tl_finger, v > 0.5f, v, false);  // (the broker hears it once, on the release)
    halo_spring_set(r.p_pct, r.p_pct.target);  // (the knob follows the finger exactly, not through the spring)
    halo_damage(x0 - 2, y0 - 2, x1 + 2, y1 + 2);
    return true;
  }
  if (f.released) {
    if (tl_ruler && f.dragging) {  // (a real drag; a mere tap on the ruler leaves the level alone)
      const float v = (f.x - (x0 + 20 * k)) * 100 / (x1 - x0 - 40 * k);
      tl_set(L, tl_finger, v > 0.5f, v, false);  // (the last place of the finger)
      halo_spring_set(r.p_pct, r.p_pct.target);
      tl_send(L, tl_finger);
      halo_damage(x0 - 2, y0 - 2, x1 + 2, y1 + 2);
    } else if (!tl_ruler && f.tap) {
      tl_set(L, tl_finger, !r.on, r.want > 0.5f ? r.want : 70, false);
      tl_send(L, tl_finger);
      halo_damage(x0 - 2, y0 - 2, x1 + 2, y1 + 2);
    }
    tl_finger = -1, tl_ruler = false;
    return true;
  }
  return true;
}

// ---------- Every frame: the broker's word, the springs, what they still have to move ----------
static void tile_tick(float dt) {
  if (!tl_kfast.m00 && !tl_kfast.m01) tl_kfast = halo_spring(HALO_M3_FAST), tl_kslow = halo_spring(HALO_M3_DEFAULT);
  for (int i = 0; i < TILE_MAX; i++) {
    TileRun &r = tl_run[i];
    if (!r.ready) continue;
    halo_spring_run(r.p_on, tl_kfast, dt);
    halo_spring_run(r.p_pct, tl_kslow, dt);
    // A spring still on its way: the card asks for itself next frame (the engine draws only what was damaged)
    if (r.x1 > r.x0 && (fabsf(r.p_on.x - r.p_on.target) > 0.002f || fabsf(r.p_on.v) > 0.02f ||
                        fabsf(r.p_pct.x - r.p_pct.target) > 0.2f || fabsf(r.p_pct.v) > 1.0f))
      halo_damage(r.x0 - 2, r.y0 - 2, r.x1 + 2, r.y1 + 2);
  }
}

// ---------- Placed with the screen: the card follows its view (the gallery, About), and the editor's frame is its card ----------
static void tile_layout(const FaceScreen &S, int i, float a, const HaloView &v) {
  const FaceLayer &L = S.layers[i];
  FaceRun &R = S.run[i];
  TileRun &r = tl_run[i];
  if (!r.ready) tl_init(r);
  // Colors depend on the layer and its spring, not the band or drawing core.
  // In particular tl_fill does HSL conversion; calculate it only when a color changes.
  if (!r.colors_ready || r.color_card != L.color3 || r.color_accent != L.color || r.color_ink != L.color2) {
    r.color_card = L.color3, r.color_accent = L.color, r.color_ink = L.color2;
    r.qcard = tl_565(L.color3), r.qaccent = tl_565(L.color), r.qink = tl_565(L.color2);
    r.fill = tl_565(tl_fill(r.qcard, r.qaccent));
    r.colors_ready = true;
  }
  const float on = halo_clamp01(r.p_on.x);
  r.bg = tl_565(tl_mix(r.qcard, r.fill, on));
  r.circle = tl_565(tl_mix(r.fill, r.qcard, on));
  r.soft = tl_565(tl_mix(r.bg, r.qink, 0.30f));
  r.edge = tl_565(tl_mix(r.bg, 0x000000, 0.06f));
#ifdef TILE_HA
  // Read state once per layout, not once per band on each drawing core.
  if (L.sub && *L.sub && halo_ms() >= r.hold && !(tl_ruler && tl_finger == i)) {
    const int8_t st = ha_state(L.sub);
    if (st >= 0 && (int)r.on != (int)st) r.on = st, r.p_on.target = st ? 1 : 0, r.p_pct.target = st ? r.want : 0;
    const int16_t pc = ha_percent(L.sub);
    if (pc >= 0 && st > 0 && (int)r.want != pc) r.want = pc, r.p_pct.target = pc;
  }
#endif
  const float x = face_base_x(L) + L.dx, y = face_base_y(L) + L.dy;
  R.ax = x, R.ay = y;
  float x0, y0, x1, y1;
  tl_box(L.k, x, y, x0, y0, x1, y1);
  const float nx0 = halo_view_x(v, x0), ny0 = halo_view_y(v, y0);
  const float nx1 = halo_view_x(v, x1), ny1 = halo_view_y(v, y1);
  const float va = v.a * a;
  if (r.x1 > r.x0) {  // it moved or faded: what it covered and what it covers now are both drawn again
    if (fabsf(nx0 - r.x0) > 0.4f || fabsf(ny0 - r.y0) > 0.4f || fabsf(nx1 - r.x1) > 0.4f ||
        fabsf(ny1 - r.y1) > 0.4f || fabsf(va - r.v.a) > 0.002f)
      halo_damage_f(fminf(nx0, r.x0) - 2, fminf(ny0, r.y0) - 2, fmaxf(nx1, r.x1) + 2, fmaxf(ny1, r.y1) + 2);
  }
  r.v = v, r.v.a = va;
  r.x0 = nx0, r.y0 = ny0, r.x1 = nx1, r.y1 = ny1;
  if (a <= 0) R.box[2] = R.box[0] - 1;
  else R.box[0] = nx0, R.box[1] = ny0, R.box[2] = nx1, R.box[3] = ny1;
}

// ---------- Drawing: one card, at its place, with its layer's colours and fonts ----------
static void tile_draw(const FaceLayer &L, float x, float y, int i, float alpha) {
  TileRun &r = tl_run[i];
  if (!r.ready) tl_init(r);
  const float vx = halo_view_x(r.v, x), vy = halo_view_y(r.v, y);
  const float k = L.k * r.v.s;
  alpha *= r.v.a;
  if (alpha <= 0) return;
  float x0, y0, x1, y1;
  tl_box(k, vx, vy, x0, y0, x1, y1);
  if (!halo_hits(x0 - 2, y0 - 2, x1 + 2, y1 + 2)) return;
  const float h = (x1 - x0);
  const uint32_t ink = L.color2, accent = L.color;
  const uint32_t qaccent = r.qaccent, qink = r.qink;
  const float on = halo_clamp01(r.p_on.x);
  const uint32_t bg = r.bg, circle = r.circle, soft = r.soft, edge = r.edge;
  const float sc = h / TILE_K;  // the demo's numbers are for a 220 px card

  halo_rrect(x0 - 1, y0 - 1, x1 + 1, y1 + 1, 21 * sc, edge, alpha);
  halo_rrect(x0, y0, x1, y1, 20 * sc, bg, alpha);

  // The icon in its circle: the card's own colour on the tint (and the tint on the card, off)
  const float icx = x0 + 48 * sc, icy = y0 + 48 * sc;
  halo_circle(icx, icy, 28 * sc, circle, alpha);
  if (L.icon && *L.icon) {
    const float isc = 28.0f * sc / 24;
    halo_text(gl_ic24, L.icon, icx, icy - halo_text_mid(gl_ic24, L.icon) * isc, accent, alpha, 1, isc);
  }

  // The switch, level with the icon
  const float sw = 62 * sc, sh = 34 * sc, sx = x1 - 19 * sc - sw, sy = y0 + 31 * sc;
  halo_rrect(sx, sy, sx + sw, sy + sh, sh / 2, tl_565(tl_mix(soft, qaccent, on)), alpha);
  halo_circle(sx + sh / 2 + r.p_on.x * (sw - sh), sy + sh / 2, sh / 2 - 4 * sc, 0xFFFFFF, alpha);

  // The name and the state
  if (L.font) halo_text(*L.font, L.text ? L.text : "", x0 + 20 * sc, y0 + 96 * sc, ink, alpha, 0, r.v.s);
  char line[24];
  const int pct = (int)(r.p_pct.x + 0.5f);
  if (r.p_on.x > 0.5f) snprintf(line, sizeof(line), TR(FL_TILE, "On \u00B7 %d %%", "Вкл \u00B7 %d %%"), pct);
  else snprintf(line, sizeof(line), TR(FL_TILE, "Off", "Выкл"));
  if (L.font2) halo_text(*L.font2, line, x0 + 20 * sc, y0 + 124 * sc, on > 0.5f ? accent : tl_565(tl_mix(qink, bg, 0.2f)), alpha, 0, r.v.s);

  // The ruler: thirteen ticks (every third one tall), the ones behind the level lit, the hand on it
  const float r0 = x0 + 19 * sc, r1 = x1 - 19 * sc, ry = y1 - 41 * sc, span = r1 - r0, step = span / 12;
  const float at = r0 + span * r.p_pct.x / 100;
  for (int t = 0; t < 13; t++) {
    const float tx = r0 + t * step, hh = (t % 3 ? 8.0f : 14.5f) * sc;
    const bool lit = on > 0.5f && tx <= at + 0.5f;
    halo_rrect(tx - 1.3f * sc, ry - hh, tx + 1.3f * sc, ry + hh, 1.3f * sc, lit ? qaccent : soft, alpha);
  }
  const float ka = alpha * on;  // off, it rests without a hand (as Fluvy's plain switch)
  if (ka > 0.01f) {
    halo_circle(at, ry, 23.5f * sc, 0xFFFFFF, ka);
    halo_circle(at, ry, 20.5f * sc, qaccent, ka);
    halo_circle(at, ry, 17.9f * sc, 0xFFFFFF, ka);
    halo_circle(at, ry, 4.0f * sc, qaccent, ka);
  }
}
