// media.h — the Fluvy media player: one card, a track and its player (Sonos in the study, Spoty, Music Assistant…).
//
// A layer of its own (FL_MEDIA, layers.h: the entity, the room's name, the icon, three colours, two fonts). The card
// is Fluvy's: a dark (or light) rounded surface, the track and the artist, a big play/pause button, previous and next,
// and a volume ruler along the bottom — the tile's ruler, the same hand. Everything comes from Home Assistant over MQTT
// (ha.h): media_title, media_artist, volume_level, and the state word playing / paused / idle. The buttons publish
// popka/media_player/<object>/set PLAYPAUSE | NEXT | PREV | VOL <0-100>; the HA automation turns them into
// media_player.media_play_pause, media_next_track, media_previous_track, volume_set.
//
// The touch is the tile's too: a tap on a button, a drag on the ruler; a sideways drag anywhere else is the page's (the
// navigation), so the card does not swallow the swipe back.
//
// The look "line" (FD.p3 = MD_LINE): the state, the track and the artist in three lines, with no card, no buttons and
// no touch — the home screen's now-playing under the clock, in the week row's place. It shows only while the player
// plays (fading in and out through p_on; the week fades the other way — widgets_rect.h), a breathing music note beside
// the state word. An empty title draws nothing at all.
#pragma once

#define MD_MAX 8       // (one per layer index of a screen)
#define MD_K 440.0f    // the card at k = 1: 440 × 440 on a 480 × 480 board (20 px in)
#define MD_LINE_W 380.0f  // the lines under the clock at k = 1: the state, the track, the artist — no card
#define MD_LINE_H 92.0f
#define MD_CARD 0      // L.p3: the full card (the play/pause, next/prev, the volume ruler)
#define MD_LINE 1      // L.p3: the two lines of what plays (the screensaver's, no buttons, no touch)
#define MD_TOUCH 1
#define MD_NOTE "\xEF\x80\x81"  // Font Awesome's music note (the breathing mark beside "играет")

extern const HaloFont gl_md_n18, gl_md_ic44;

struct MdRun {
  bool ready;
  bool line;           // the "line" look: it shows only while playing (p_on — its fade), the week takes the place back
  float x0, y0, x1, y1;
  HaloView v;
  HaloSpring p_vol, p_press, p_on;
  char title[64], artist[64], state[24];
  int vol;              // 0..100
  bool playing;
  uint32_t last_read;    // (the broker's word is copied now and then, not every frame)
  uint32_t hold;         // until then the broker's word does not undo what the finger just did
};

static MdRun md_run[MD_MAX];
static int md_finger = -1;   // the layer the finger is on
static int md_part;          // 1 play/pause, 2 previous, 3 next, 4 the ruler
static HaloSpringK md_kfast, md_kslow;

static void md_init(MdRun &r) {
  r.ready = true, r.line = false, r.vol = 40, r.playing = false;
  r.title[0] = r.artist[0] = r.state[0] = 0;
#ifndef TILE_HA  // (the editor's page: no broker — a demo track, as the tiles' demo numbers)
  strlcpy(r.title, "Bang Bang", sizeof(r.title));
  strlcpy(r.artist, "Pete Cannon", sizeof(r.artist));
  strlcpy(r.state, "playing", sizeof(r.state));
  r.playing = true;
#endif
  r.v = HaloView{};
  halo_spring_set(r.p_vol, 40);
  halo_spring_set(r.p_press, 0);
  halo_spring_set(r.p_on, 0);
  r.x0 = r.y0 = r.x1 = r.y1 = 0;
  r.last_read = 0, r.hold = 0;
}

static void md_box(float k, float x, float y, float &x0, float &y0, float &x1, float &y1) {
  const float h = MD_K * k / 2;
  x0 = x - h, y0 = y - h, x1 = x + h, y1 = y + h;
}

static void md_line_box(float k, float x, float y, float &x0, float &y0, float &x1, float &y1) {
  const float w = MD_LINE_W * k / 2, h = MD_LINE_H * k / 2;
  x0 = x - w, y0 = y - h, x1 = x + w, y1 = y + h;
}

static void md_bounds(const FaceLayer &L, float k, float x, float y, float &x0, float &y0, float &x1, float &y1) {
  if (L.p3 > 0.5f) md_line_box(k, x, y, x0, y0, x1, y1);
  else md_box(k, x, y, x0, y0, x1, y1);
}

// ---------- The broker's word ----------
static void md_read(const FaceLayer &L, MdRun &r, int i) {
  // (the finger's own value until the command reaches HA, and the whole time it is on the ruler)
  if (halo_ms() < r.hold || (md_part == 4 && md_finger == i)) return;
#ifndef TILE_HA
  (void)L, (void)r;  // (the editor's page: no broker — the card shows its demo)
#else
  if (!L.sub || !*L.sub) return;
  char title[64] = {}, artist[64] = {}, st[24] = {};
  int8_t vol = -1, on = -1;
  if (!ha_media(L.sub, title, sizeof(title), artist, sizeof(artist), st, sizeof(st), &vol, &on)) return;
  bool changed = strcmp(title, r.title) || strcmp(artist, r.artist) || strcmp(st, r.state);
  if (changed) {
    strlcpy(r.title, title, sizeof(r.title));
    strlcpy(r.artist, artist, sizeof(r.artist));
    strlcpy(r.state, st, sizeof(r.state));
    r.playing = on > 0;
    halo_damage(r.x0 - 2, r.y0 - 2, r.x1 + 2, r.y1 + 2);
  }
  if (vol >= 0 && vol != r.vol) {
    r.vol = vol, r.p_vol.target = vol;
    halo_damage(r.x0 - 2, r.y0 - 2, r.x1 + 2, r.y1 + 2);
  }
#endif
}

// Does a media layer of this screen play now? (the week on it gives way — widgets_rect.h wg_week_tick)
static bool md_screen_playing(const FaceScreen &S) {
  for (int i = 0; i < S.n; i++) {
    const FaceLayer &L = S.layers[i];
    if (L.kind != FL_MEDIA || L.hidden) continue;
    const MdRun &r = md_run[i];
    if (r.ready && r.playing && r.title[0]) return true;
  }
  return false;
}

// The state word (HA publishes "playing", "paused", "idle"…) — in the project's language (lang.h)
static const char *md_state_ru(const char *s) {
  if (!strcmp(s, "playing")) return TR(FL_MEDIA, "Playing", "Играет");
  if (!strcmp(s, "paused")) return TR(FL_MEDIA, "Paused", "Пауза");
  if (!strcmp(s, "idle")) return TR(FL_MEDIA, "Idle", "Ожидание");
  if (!strcmp(s, "off")) return TR(FL_MEDIA, "Off", "Выкл");
  if (!strcmp(s, "on")) return TR(FL_MEDIA, "On", "Вкл");
  if (!strcmp(s, "unavailable")) return TR(FL_MEDIA, "Unavailable", "Нет связи");
  return s;
}

// The word above the track under the clock — the state, always there when there is a track: "playing", "paused",
// "idle"… (or «играет», «пауза», «ожидание»…). An unknown state shows as it came from HA
static const char *md_line_state(const MdRun &r) {
  const char *s = !r.state[0] && r.playing ? "playing" : r.state;
  if (!strcmp(s, "playing")) return TR(FL_MEDIA, "playing", "играет");
  if (!strcmp(s, "paused")) return TR(FL_MEDIA, "paused", "пауза");
  if (!strcmp(s, "idle")) return TR(FL_MEDIA, "idle", "ожидание");
  if (!strcmp(s, "off")) return TR(FL_MEDIA, "off", "выкл");
  if (!strcmp(s, "on")) return TR(FL_MEDIA, "on", "вкл");
  if (!strcmp(s, "unavailable")) return TR(FL_MEDIA, "unavailable", "нет связи");
  return s;
}

// ---------- The finger ----------
static void md_send(const FaceLayer &L, int part, int vol) {
  if (md_finger >= 0) md_run[md_finger].hold = halo_ms() + 700;
#ifdef TILE_HA
  if (!L.sub || !*L.sub) return;
  if (part == 1) ha_media_cmd(L.sub, "PLAYPAUSE");
  else if (part == 2) ha_media_cmd(L.sub, "PREV");
  else if (part == 3) ha_media_cmd(L.sub, "NEXT");
  else if (part == 4) {
    char cmd[12];
    snprintf(cmd, sizeof(cmd), "VOL %d", constrain(vol, 0, 100));
    ha_media_cmd(L.sub, cmd);
  }
#else
  (void)L, (void)part, (void)vol;
#endif
}

static bool media_touch(const FaceScreen &S) {
  const HaloFinger &f = halo_finger;
  if (!f.pressed && !f.dragging && !f.released) return false;
  if (f.pressed) {
    md_finger = -1, md_part = 0;
    if (f.owner) return false;
    for (int i = S.n - 1; i >= 0; i--) {
      const FaceLayer &L = S.layers[i];
      if (L.kind != FL_MEDIA || L.hidden || L.p3 > 0.5f) continue;  // (the lines under the clock take no finger)
      float x0, y0, x1, y1;
      md_box(L.k, face_base_x(L) + L.dx, face_base_y(L) + L.dy, x0, y0, x1, y1);
      if (f.x < x0 || f.x > x1 || f.y < y0 || f.y > y1) continue;
      const float cx = (x0 + x1) / 2, cy = y0 + (y1 - y0) * 0.57f, s = (x1 - x0) / MD_K;
      md_finger = i;
      if (f.y > y1 - 120 * s) md_part = 4;                                         // the ruler
      else if (fabsf(f.x - cx) < 66 * s && fabsf(f.y - cy) < 66 * s) md_part = 1;  // play / pause
      else if (fabsf(f.x - (cx - 116 * s)) < 40 * s && fabsf(f.y - cy) < 40 * s) md_part = 2;
      else if (fabsf(f.x - (cx + 116 * s)) < 40 * s && fabsf(f.y - cy) < 40 * s) md_part = 3;
      if (md_part == 4) halo_finger_claim(&md_run[i]);  // (the page's swipe must not take the ruler)
      break;
    }
  }
  if (md_finger < 0) return false;
  const FaceLayer &L = S.layers[md_finger];
  MdRun &r = md_run[md_finger];
  if (!r.ready) md_init(r);
  float x0, y0, x1, y1;
  md_bounds(L, L.k, face_base_x(L) + L.dx, face_base_y(L) + L.dy, x0, y0, x1, y1);
  const float s = (x1 - x0) / (L.p3 > 0.5f ? MD_LINE_W : MD_K);
  if (f.drag_start) {
    if (md_part == 4) {
      if (!halo_finger_claim(&md_run[md_finger])) return (md_finger = -1), false;
    } else if (f.horiz) {  // a sideways drag off the buttons: the page's
      md_finger = -1, md_part = 0;
      return false;
    } else if (!halo_finger_claim(&md_run[md_finger])) {
      return (md_finger = -1), false;
    }
  }
  if (md_part == 4 && f.dragging && !f.released) {
    const float r0 = x0 + 28 * s, r1 = x1 - 28 * s;
    r.vol = constrain((int)(((f.x - r0) * 100 / (r1 - r0)) + 0.5f), 0, 100);
    halo_spring_set(r.p_vol, r.vol);  // (the knob follows the finger exactly, not through the spring)
    halo_damage(r.x0 - 2, r.y0 - 2, r.x1 + 2, r.y1 + 2);
    return true;
  }
  if (f.released) {
    if (md_part == 4 && f.dragging) {  // (a real drag; a mere tap on the ruler leaves the level alone)
      const float r0 = x0 + 28 * s, r1 = x1 - 28 * s;
      r.vol = constrain((int)((f.x - r0) * 100 / (r1 - r0) + 0.5f), 0, 100);  // (the last place of the finger)
      halo_spring_set(r.p_vol, r.vol);
      md_send(L, 4, r.vol);
    }
    else if (md_part && md_part != 4 && f.tap) md_send(L, md_part, r.vol);
    md_finger = -1, md_part = 0;
    return true;
  }
  return true;
}

// ---------- Every frame ----------
static void media_tick(float dt) {
  if (!md_kfast.m00 && !md_kfast.m01) md_kfast = halo_spring(HALO_M3_FAST), md_kslow = halo_spring(HALO_M3_DEFAULT);
  for (int i = 0; i < MD_MAX; i++) {
    MdRun &r = md_run[i];
    if (!r.ready) continue;
    halo_spring_run(r.p_vol, md_kslow, dt);
    halo_spring_run(r.p_press, md_kfast, dt);
    halo_spring_run(r.p_on, md_kfast, dt);
    if (r.x1 > r.x0 && (fabsf(r.p_vol.x - r.p_vol.target) > 0.2f || fabsf(r.p_press.x - r.p_press.target) > 0.01f
                         || fabsf(r.p_on.x - r.p_on.target) > 0.003f
                         || (r.line && r.playing && r.p_on.x > 0.5f && !fc_still)))  // (the breathing note)
      halo_damage(r.x0 - 2, r.y0 - 2, r.x1 + 2, r.y1 + 2);
  }
}

// ---------- Placed with the screen ----------
static void media_layout(const FaceScreen &S, int i, float a, const HaloView &v) {
  const FaceLayer &L = S.layers[i];
  FaceRun &R = S.run[i];
  MdRun &r = md_run[i];
  if (!r.ready) md_init(r);
  r.line = L.p3 > 0.5f;
  const float x = face_base_x(L) + L.dx, y = face_base_y(L) + L.dy;
  R.ax = x, R.ay = y;
  float x0, y0, x1, y1;
  md_bounds(L, L.k, x, y, x0, y0, x1, y1);
  const float nx0 = halo_view_x(v, x0), ny0 = halo_view_y(v, y0);
  const float nx1 = halo_view_x(v, x1), ny1 = halo_view_y(v, y1);
  const float va = v.a * a;
  if (r.x1 > r.x0 && (fabsf(nx0 - r.x0) > 0.4f || fabsf(ny0 - r.y0) > 0.4f || fabsf(nx1 - r.x1) > 0.4f ||
                      fabsf(ny1 - r.y1) > 0.4f || fabsf(va - r.v.a) > 0.002f))
    halo_damage_f(fminf(nx0, r.x0) - 2, fminf(ny0, r.y0) - 2, fmaxf(nx1, r.x1) + 2, fmaxf(ny1, r.y1) + 2);
  r.v = v, r.v.a = va;
  r.x0 = nx0, r.y0 = ny0, r.x1 = nx1, r.y1 = ny1;
  if (a <= 0) R.box[2] = R.box[0] - 1;
  else R.box[0] = nx0, R.box[1] = ny0, R.box[2] = nx1, R.box[3] = ny1;
  md_read(L, r, i);
  if (r.line) r.p_on.target = r.playing && r.title[0] ? 1 : 0;  // (the lines show while it plays; then the week is back)
}

// ---------- Drawing ----------
static void media_draw(const FaceLayer &L, float x, float y, int i, float alpha) {
  MdRun &r = md_run[i];
  if (!r.ready) md_init(r);
  const float k = L.k * r.v.s;
  alpha *= r.v.a;
  if (alpha <= 0.01f) return;
  const float vx = halo_view_x(r.v, x), vy = halo_view_y(r.v, y);
  float x0, y0, x1, y1;
  md_bounds(L, k, vx, vy, x0, y0, x1, y1);
  const float w = x1 - x0, h = y1 - y0;
  if (L.p3 > 0.5f) {  // the state (a note breathing beside it while it plays), the track, then the artist
    if (!r.title[0]) return;
    alpha *= r.p_on.x;  // (fades in with the track, out again — the week takes its place back, widgets_rect.h)
    if (alpha <= 0.01f) return;
    const float vs = r.v.s, mid = (x0 + x1) / 2, maxw = w - 12 * vs;
    const char *st = md_line_state(r);
    const float lh0 = L.font2 ? L.font2->line * vs : 0, lh1 = L.font ? L.font->line * vs : 0;
    const float lh2 = L.font2 && r.artist[0] ? L.font2->line * vs : 0;
    const bool has0 = st[0] && L.font2;
    const float total = (has0 ? lh0 : 0) + lh1 + lh2;
    float top = y0 + (h - total) / 2;
    if (top < y0 + 2 * vs) top = y0 + 2 * vs;
    if (has0) {
      float tw = halo_text_width(*L.font2, st) * vs, ts = tw > maxw ? maxw / tw : 1;
      tw *= ts;
      // The breathing note beside the state word, the pair of them in the middle; asleep (Always On) it stands still
      const float nw = r.playing ? halo_text_width(gl_md_ic44, MD_NOTE) * 0.5f * vs : 0;
      const float gap = 9 * vs;
      if (nw) {
        const float pu = fc_still ? 1 : 0.82f + 0.18f * sinf(halo_ms() * (2 * HALO_PI / 900.0f));
        const float sc = 0.5f * vs * pu;
        halo_text(gl_md_ic44, MD_NOTE, mid - (tw + gap + nw) / 2, top + (lh0 - halo_text_mid(gl_md_ic44, MD_NOTE) * sc) / 2,
                  L.color3, alpha, 0, sc);
      }
      halo_text(*L.font2, st, mid + (nw ? (gap + nw) / 2 : 0), top, L.color2, alpha, 1, vs * ts);
      top += lh0;
    }
    if (L.font) {
      float tw = halo_text_width(*L.font, r.title) * vs, ts = tw > maxw ? maxw / tw : 1;
      halo_text(*L.font, r.title, mid, top, L.color, alpha, 1, vs * ts);
      top += lh1;
    }
    if (lh2 > 0) {
      float tw = halo_text_width(*L.font2, r.artist) * vs, ts = tw > maxw ? maxw / tw : 1;
      halo_text(*L.font2, r.artist, mid, top, L.color2, alpha, 1, vs * ts);
    }
    return;
  }
  const float s = w / MD_K;
  const uint32_t card = tl_565(L.color3), ink = tl_565(L.color2), accent = tl_565(L.color);
  const uint32_t dim = tl_565(tl_mix(card, ink, 0.42f)), edge = tl_565(tl_mix(card, 0x000000, 0.10f));
  const uint32_t fill = tl_565(tl_fill(card, accent));

  halo_rrect(x0 - 1, y0 - 1, x1 + 1, y1 + 1, 28 * s, edge, alpha);
  halo_rrect(x0, y0, x1, y1, 27 * s, card, alpha);

  // The room and the state
  if (L.text) halo_text(gl_md_n18, L.text, x0 + 26 * s, y0 + 22 * s, dim, alpha, 0, r.v.s);
  if (r.state[0] && L.font2) halo_text(*L.font2, md_state_ru(r.state), x1 - 26 * s, y0 + 22 * s, dim, alpha, 2, r.v.s);
  // The track and the artist
  if (L.font) halo_text(*L.font, r.title[0] ? r.title : TR(FL_MEDIA, "Nothing playing", "Ничего не играет"), x0 + 26 * s, y0 + 58 * s, ink, alpha, 0, r.v.s);
  if (L.font2) halo_text(*L.font2, r.artist[0] ? r.artist : "", x0 + 26 * s, y0 + 98 * s, dim, alpha, 0, r.v.s);

  // The buttons: previous, play/pause, next
  const float cx = (x0 + x1) / 2, cy = y0 + h * 0.57f;
  halo_circle(cx - 116 * s, cy, 32 * s, tl_565(tl_mix(card, ink, 0.10f)), alpha);
  halo_text(gl_md_ic44, "\uf048", cx - 116 * s, cy - halo_text_mid(gl_md_ic44, "\uf048") * 0.66f * s, dim, alpha, 1, 0.66f * s);
  halo_circle(cx + 116 * s, cy, 32 * s, tl_565(tl_mix(card, ink, 0.10f)), alpha);
  halo_text(gl_md_ic44, "\uf051", cx + 116 * s, cy - halo_text_mid(gl_md_ic44, "\uf051") * 0.66f * s, dim, alpha, 1, 0.66f * s);
  halo_circle(cx, cy, 64 * s, accent, alpha);
  const char *pp = r.playing ? "\uf04c" : "\uf04b";
  halo_text(gl_md_ic44, pp, cx, cy - halo_text_mid(gl_md_ic44, pp) * 1.15f * s, 0xFFFFFF, alpha, 1, 1.15f * s);

  // The volume: the tile's ruler, the hand at the level
  const float r0 = x0 + 28 * s, r1 = x1 - 28 * s, ry = y1 - 38 * s, span = r1 - r0, step = span / 12;
  const float at = r0 + span * r.p_vol.x / 100;
  halo_text(gl_md_n18, TR(FL_MEDIA, "Volume", "Громкость"), r0, y1 - 70 * s, dim, alpha, 0, r.v.s);
  char pc[8];
  snprintf(pc, sizeof(pc), "%d%%", (int)(r.p_vol.x + 0.5f));
  halo_text(gl_md_n18, pc, r1, y1 - 70 * s, dim, alpha, 2, r.v.s);
  for (int t = 0; t < 13; t++) {
    const float tx = r0 + t * step, th = (t % 3 ? 7.0f : 12.0f) * s;
    halo_rrect(tx - 1.2f * s, ry - th, tx + 1.2f * s, ry + th, 1.2f * s, tx <= at + 0.5f ? accent : dim, alpha);
  }
  halo_circle(at, ry, 20 * s, 0xFFFFFF, alpha);
  halo_circle(at, ry, 16.5f * s, accent, alpha);
  halo_circle(at, ry, 4.0f * s, 0xFFFFFF, alpha);
}
