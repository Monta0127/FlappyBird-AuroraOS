// FlappyBird for AuroraOS.
//
// A fan remake of the 2013 mobile game, in C with the AuroraOS SDK. All of
// the art is drawn here in code and the sounds are synthesised on the first
// start, so the app is one file: FlappyBird.bin.
//
//   Top screen    the game (title, "Get Ready", flying, "Game Over")
//   Bottom screen the buttons (touch) and the same sky and ground
//
// A, B, X, Y, Up, L, R or a tap on the bottom screen flap. START pauses. The
// best score is kept in the app's data folder (best.txt).
#include <aurora_app.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "art.h"

// ---------------------------------------------------------------------------
// Layout and tuning. One logic step is 1/60 s; positions are in pixels, with
// FP fractional steps for the things that move.
// ---------------------------------------------------------------------------
#define W SCREEN_TOP_WIDTH   // 400
#define H SCREEN_HEIGHT      // 240
#define GROUND_Y 196         // top of the ground
#define GROUND_H (H - GROUND_Y)
#define BG_H 80              // the city and bushes above the ground
#define FP 256

#define BIRD_W 22
#define BIRD_H 16
#define BIRD_X 120           // the bird's fixed column while playing
#define READY_Y 104          // and its height while waiting
#define HIT_W 8              // half size of the bird's hit box
#define HIT_H 6

#define PIPE_W 34
#define CAP_W 38
#define CAP_H 15
#define GAP 60               // the opening between two pipes
#define GAP_MIN 26           // highest opening: the top of the gap
#define GAP_MAX (GROUND_Y - 26 - GAP)
#define GAP_STEP 72          // most one opening may differ from the last
#define PIPE_SPACE 118
#define NPIPES 6

#define SPEED 358            // world speed, 1.4 px a step
#define GRAVITY 45           // 0.176 px per step per step
#define FLAP_V (-823)        // -3.2 px a step
#define MAX_V 1500
#define STEP_US 16667

#define C_OUT 0x543847u      // the dark brown of every outline

typedef enum { ST_TITLE, ST_READY, ST_PLAY, ST_FALL, ST_OVER, ST_SCORES, ST_SETTINGS } State;

typedef struct {
  int x; // centre, in 1/FP pixels
  int gap; // the top of the opening
  bool on, passed;
} Pipe;

typedef struct {
  int x, y, w, h;
} Rect;

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
static State state = ST_TITLE, next_state;
static int fade, fade_dir; // 0..255, a black layer over both screens
static int tick;           // steps since start, for animations
static int night, bird_col;
static int score, best, disp_score;
static bool is_new, best_dirty, paused;

static int bird_y, bird_vy; // 1/FP
static int bird_anim, bird_deg;
static bool landed;
static int flash, over_t, land_t, die_delay;

static int ground_off; // 1/FP
static Pipe pipes[NPIPES];
static int last_x, last_gap;

// What the player did since the last step.
static struct {
  bool press; // a flap button
  bool a, b, start, up, down, left, right;
  bool tap;
  int tx, ty;
} in;

static const Rect BTN_PLAY = {28, 100, 120, 54};
static const Rect BTN_SCORE = {172, 100, 120, 54};
static const Rect BTN_SET = {80, 164, 160, 30};
static const Rect BTN_ROW[3] = {{16, 8, 288, 34}, {16, 48, 288, 34}, {16, 88, 288, 34}};
static const Rect BTN_BACK = {100, 134, 120, 38};
static const Rect BTN_OK = {100, 100, 120, 54};
static const Rect BTN_RESUME = {80, 100, 160, 54};
static const Rect BTN_PAUSE = {8, 8, 62, 30};

// ---------------------------------------------------------------------------
// Images
// ---------------------------------------------------------------------------
#define OPAQUE(c) (0xFF000000u | (uint32_t)(c))

static GfxImage *must(GfxImage *im) {
  if (!im)
    exit(1);
  return im;
}

static void ipx(GfxImage *im, int x, int y, uint32_t argb) {
  if ((unsigned)x < (unsigned)im->w && (unsigned)y < (unsigned)im->h)
    im->pixels[y * im->w + x] = argb;
}

static void irect(GfxImage *im, int x, int y, int w, int h, uint32_t rgb) {
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++)
      ipx(im, x + i, y + j, OPAQUE(rgb));
}

static void idisc(GfxImage *im, int cx, int cy, int r, uint32_t rgb) {
  for (int j = -r; j <= r; j++)
    for (int i = -r; i <= r; i++)
      if (i * i + j * j <= r * r + r)
        ipx(im, cx + i, cy + j, OPAQUE(rgb));
}

// A one pixel outline round whatever is not clear.
static void outline(GfxImage *im, uint32_t rgb) {
  uint8_t *mark = calloc((size_t)im->w * im->h, 1);
  if (!mark)
    exit(1);
  for (int y = 0; y < im->h; y++)
    for (int x = 0; x < im->w; x++) {
      if (im->pixels[y * im->w + x] >> 24)
        continue;
      for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
          int xx = x + i, yy = y + j;
          if ((unsigned)xx < (unsigned)im->w && (unsigned)yy < (unsigned)im->h &&
              (im->pixels[yy * im->w + xx] >> 24))
            mark[y * im->w + x] = 1;
        }
    }
  for (int k = 0; k < im->w * im->h; k++)
    if (mark[k])
      im->pixels[k] = OPAQUE(rgb);
  free(mark);
}

// ---------------------------------------------------------------------------
// Text, in the 7 x 9 pixel font of art.h, with an outline
// ---------------------------------------------------------------------------
static const Glyph *find_glyph(char c) {
  for (size_t i = 0; i < sizeof(GLYPHS) / sizeof(GLYPHS[0]); i++)
    if (GLYPHS[i].ch == c)
      return &GLYPHS[i];
  return NULL;
}

static void glyph_cols(const Glyph *g, int *c0, int *c1) {
  *c0 = 7;
  *c1 = -1;
  for (int r = 0; r < 9; r++)
    for (int c = 0; c < 7; c++)
      if (g->row[r][c] == '#') {
        if (c < *c0)
          *c0 = c;
        if (c > *c1)
          *c1 = c;
      }
}

// The text as an image: each cell of the font `scale` pixels, `ol` pixels of
// outline, a lighter `top` over the upper part of the letters.
static GfxImage *text_img(const char *s, int scale, int ol, uint32_t top,
                          uint32_t bot, uint32_t outc) {
  int n = (int)strlen(s), cells = 0;
  int c0[64], gw[64];
  const Glyph *g[64];
  GfxImage *im;
  uint8_t *lit;
  int iw, ih, x = ol;

  if (n > 63)
    n = 63;
  for (int i = 0; i < n; i++) {
    int c1;
    g[i] = find_glyph(s[i]);
    if (g[i]) {
      glyph_cols(g[i], &c0[i], &c1);
      gw[i] = c1 - c0[i] + 1;
    } else {
      c0[i] = 0;
      gw[i] = 3;
    }
    cells += gw[i] + (i ? 1 : 0);
  }
  iw = cells * scale + 2 * ol;
  ih = 9 * scale + 2 * ol;
  im = must(gfx_image_new(iw, ih));
  lit = calloc((size_t)iw * ih, 1);
  if (!lit)
    exit(1);

  for (int i = 0; i < n; i++) {
    if (i)
      x += scale;
    if (g[i])
      for (int r = 0; r < 9; r++)
        for (int c = 0; c < gw[i]; c++)
          if (g[i]->row[r][c0[i] + c] == '#')
            for (int j = 0; j < scale; j++)
              for (int k = 0; k < scale; k++)
                lit[(ol + r * scale + j) * iw + x + c * scale + k] = 1;
    x += gw[i] * scale;
  }

  for (int y = 0; y < ih; y++)
    for (int xx = 0; xx < iw; xx++) {
      uint32_t px = 0;
      if (lit[y * iw + xx]) {
        px = OPAQUE((y - ol) < 5 * scale ? top : bot);
      } else if (ol) {
        for (int j = -ol; j <= ol && !px; j++)
          for (int i = -ol; i <= ol; i++) {
            int yy = y + j, x2 = xx + i;
            if (i * i + j * j <= ol * ol + ol && (unsigned)x2 < (unsigned)iw &&
                (unsigned)yy < (unsigned)ih && lit[yy * iw + x2]) {
              px = OPAQUE(outc);
              break;
            }
          }
      }
      im->pixels[y * iw + xx] = px;
    }
  free(lit);
  return im;
}

static GfxImage *img_logo, *img_ready, *img_over;
static GfxImage *big_digit[10], *small_digit[10];
static GfxImage *lbl_score, *lbl_best, *lbl_medal, *lbl_new, *lbl_ok, *lbl_play,
    *lbl_scores, *lbl_resume, *lbl_pause, *lbl_tap, *lbl_hint_title,
    *lbl_hint_play, *lbl_hint_over, *lbl_hint_pause;
static GfxImage *lbl_thr[4];
static GfxImage *img_settings, *lbl_settings, *lbl_back, *lbl_row[3];
static GfxImage *val_skin[4], *val_bg[3], *val_snd[2];

static int img_w(const GfxImage *im) { return im->w; }

static void draw_centered(Screen s, const GfxImage *im, int cx, int y) {
  gfx_image(s, im, cx - img_w(im) / 2, y);
}

// An unsigned number from the digit images, centred on cx, right edge at
// `right` when cx < 0.
static int number_width(GfxImage *const *d, int n, int gap) {
  char b[16];
  int w = 0;
  snprintf(b, sizeof(b), "%d", n);
  for (char *p = b; *p; p++)
    w += d[*p - '0']->w + (p == b ? 0 : gap);
  return w;
}

static void draw_number(Screen s, GfxImage *const *d, int n, int x, int y,
                        int gap) {
  char b[16];
  snprintf(b, sizeof(b), "%d", n);
  for (char *p = b; *p; p++) {
    gfx_image(s, d[*p - '0'], x, y);
    x += d[*p - '0']->w + gap;
  }
}

// ---------------------------------------------------------------------------
// The bird
// ---------------------------------------------------------------------------
typedef struct {
  uint32_t L, Y, D, B, F, G;
} BirdPal;

static const BirdPal BIRD_PAL[3] = {
    {0xFAE86A, 0xF8D030, 0xF0A021, 0xF8EDB0, 0xFFF6D0, 0xF4B533}, // yellow
    {0x8AD6F2, 0x4EB6E8, 0x2E8CC8, 0xDDF3FA, 0xEAF8FF, 0x7CCBEE}, // blue
    {0xF48E74, 0xE5533C, 0xB93426, 0xF8D8C8, 0xFFEEE0, 0xF08A6E}, // red
};

static uint32_t body_color(const BirdPal *p, char c) {
  switch (c) {
  case 'L': return p->L;
  case 'Y': return p->Y;
  case 'D': return p->D;
  case 'B': return p->B;
  case 'W': return 0xFFFFFF;
  case 'P': return 0x2A1B24;
  case 'O': return 0xF77E20;
  case 'R': return 0xE2402A;
  case 'K': return C_OUT;
  default: return 0;
  }
}

static GfxImage *bird_img[3][3]; // colour, wing frame

static void build_birds(void) {
  for (int c = 0; c < 3; c++)
    for (int f = 0; f < 3; f++) {
      const BirdPal *p = &BIRD_PAL[c];
      GfxImage *im = must(gfx_image_new(BIRD_W, BIRD_H));
      for (int y = 0; y < BIRD_IN_H; y++)
        for (int x = 0; x < BIRD_IN_W; x++) {
          uint32_t col = body_color(p, BIRD_BODY[y][x]);
          if (col)
            ipx(im, x + 1, y + 1, OPAQUE(col));
        }
      // the outline goes round the body only; the eye's ring is part of it
      outline(im, C_OUT);
      for (int y = 0; y < WING_H; y++)
        for (int x = 0; x < WING_W; x++) {
          char ch = WING[f][y][x];
          uint32_t col = ch == 'F' ? p->F : ch == 'G' ? p->G : ch == 'K' ? C_OUT : 0;
          if (col)
            ipx(im, 3 + x, 6 + y, OPAQUE(col));
        }
      bird_img[c][f] = im;
    }
}

static GfxImage *rot_tmp;
#define ROT_R 16

// The bird centred on (cx, cy), turned `deg` degrees clockwise.
static void draw_bird(Screen s, int cx, int cy, int deg, const GfxImage *src) {
  if (deg > -2 && deg < 2) {
    gfx_image(s, src, cx - BIRD_W / 2, cy - BIRD_H / 2);
    return;
  }
  float a = (float)deg * 0.01745329f;
  int ci = (int)(cosf(a) * 65536.0f), si = (int)(sinf(a) * 65536.0f);
  memset(rot_tmp->pixels, 0, sizeof(uint32_t) * 2 * ROT_R * 2 * ROT_R);
  for (int dy = -ROT_R; dy < ROT_R; dy++)
    for (int dx = -ROT_R; dx < ROT_R; dx++) {
      int sx = ((dx * ci + dy * si) >> 16) + BIRD_W / 2;
      int sy = ((-dx * si + dy * ci) >> 16) + BIRD_H / 2;
      if ((unsigned)sx < BIRD_W && (unsigned)sy < BIRD_H)
        rot_tmp->pixels[(dy + ROT_R) * 2 * ROT_R + dx + ROT_R] =
            src->pixels[sy * BIRD_W + sx];
    }
  gfx_image(s, rot_tmp, cx - ROT_R, cy - ROT_R);
}

// ---------------------------------------------------------------------------
// Background, ground, medals, hand
// ---------------------------------------------------------------------------
static GfxImage *bg_img[2], *ground_img, *medal_img[4], *hand_img;

static uint32_t rng_state;
static int rng(int n) {
  rng_state = rng_state * 1664525u + 1013904223u;
  return (int)((rng_state >> 16) % (uint32_t)n);
}

static const uint32_t SKY[2] = {0x4EC0CA, 0x0F7E8A};

static GfxImage *make_bg(int is_night) {
  // cloud, city, city window, bush shade, bush light
  static const uint32_t pal[2][5] = {
      {0xE8FBEF, 0xCDEFD6, 0xBCE6C9, 0x62B02C, 0x8EDA4E},
      {0x1F96A0, 0x187F8E, 0x14707E, 0x2F7F2A, 0x4C9F36},
  };
  const uint32_t *c = pal[is_night];
  GfxImage *im = must(gfx_image_new(W, BG_H));

  rng_state = 1234567;
  // clouds along the horizon
  for (int x = -10; x < W + 20; x += 18 + rng(14))
    idisc(im, x, BG_H - 24 - rng(6), 9 + rng(8), c[0]);
  irect(im, 0, BG_H - 24, W, 24, c[0]);
  // the city
  for (int x = 0; x < W;) {
    int w = 14 + rng(16), h = 16 + rng(34);
    irect(im, x, BG_H - 12 - h, w, h + 12, c[1]);
    if (rng(3) == 0)
      irect(im, x + w / 2 - 1, BG_H - 12 - h - 6, 2, 6, c[1]);
    for (int wy = BG_H - 12 - h + 4; wy < BG_H - 18; wy += 7)
      for (int wx = x + 3; wx < x + w - 4; wx += 6)
        irect(im, wx, wy, 3, 3, c[2]);
    x += w + rng(3);
  }
  // bushes in front
  irect(im, 0, BG_H - 6, W, 6, c[3]);
  for (int x = -4; x < W + 12; x += 11 + rng(6)) {
    int r = 8 + rng(5);
    idisc(im, x, BG_H - 5, r, c[3]);
    idisc(im, x - 1, BG_H - 7, r - 2, c[4]);
  }
  irect(im, 0, BG_H - 4, W, 4, c[3]);
  return im;
}

static GfxImage *make_ground(void) {
  GfxImage *im = must(gfx_image_new(W + 8, GROUND_H));
  irect(im, 0, 0, im->w, im->h, 0xDED895);
  for (int x = 0; x < im->w; x++) {
    ipx(im, x, 0, OPAQUE(C_OUT));
    ipx(im, x, 1, OPAQUE(0xE8F8B0));
    for (int y = 2; y < 10; y++)
      ipx(im, x, y, OPAQUE(((x + y) / 4) & 1 ? 0x73BF2E : 0x9CE659));
    ipx(im, x, 10, OPAQUE(0x558022));
    ipx(im, x, 11, OPAQUE(0xE9E6A5));
    ipx(im, x, 12, OPAQUE(0xD8CF86));
    // grains of sand (the pattern repeats every 8 columns, see draw_ground())
    if ((x & 7) == 2) {
      ipx(im, x, 19, OPAQUE(0xD0C27A));
      ipx(im, x, 31, OPAQUE(0xD0C27A));
    }
    if ((x & 7) == 6) {
      ipx(im, x, 25, OPAQUE(0xE8E2AC));
      ipx(im, x, 37, OPAQUE(0xE8E2AC));
    }
  }
  return im;
}

static GfxImage *make_medal(int kind) {
  static const uint32_t pal[4][3] = {
      {0xB5651D, 0xCD7F32, 0xE8AC72}, // bronze
      {0x98A4AA, 0xC8D0D4, 0xEEF2F4}, // silver
      {0xD99A14, 0xF5C531, 0xFFE98A}, // gold
      {0x6FA8C8, 0xB8E4F0, 0xF2FCFF}, // platinum
  };
  GfxImage *im = must(gfx_image_new(22, 22));
  idisc(im, 11, 11, 10, C_OUT);
  idisc(im, 11, 11, 9, pal[kind][0]);
  idisc(im, 11, 11, 6, pal[kind][1]);
  idisc(im, 11, 10, 4, pal[kind][2]);
  irect(im, 5, 5, 2, 2, 0xFFFFFF);
  return im;
}

static GfxImage *make_hand(void) {
  GfxImage *im = must(gfx_image_new(HAND_W, HAND_H));
  for (int y = 0; y < HAND_H; y++)
    for (int x = 0; x < HAND_W; x++) {
      char ch = HAND[y][x];
      uint32_t c = ch == 'W' ? 0xFFFFFF : ch == 'G' ? 0xC8C8C8 : ch == 'K' ? C_OUT : 0;
      if (c)
        ipx(im, x, y, OPAQUE(c));
    }
  return im;
}

static void build_images(void) {
  static const uint32_t TT = 0xFFB43C, TB = 0xF47A20; // orange lettering
  char b[4];

  img_logo = text_img("FLAPPY BIRD", 3, 2, TT, TB, C_OUT);
  img_ready = text_img("GET READY!", 3, 2, TT, TB, C_OUT);
  img_over = text_img("GAME OVER", 3, 2, TT, TB, C_OUT);
  for (int i = 0; i < 10; i++) {
    snprintf(b, sizeof(b), "%d", i);
    big_digit[i] = text_img(b, 2, 2, 0xFFFFFF, 0xFFFFFF, 0x000000);
    small_digit[i] = text_img(b, 2, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  }
  lbl_score = text_img("SCORE", 1, 0, 0xE86101, 0xE86101, 0);
  lbl_best = text_img("BEST", 1, 0, 0xE86101, 0xE86101, 0);
  lbl_medal = text_img("MEDAL", 1, 0, 0xE86101, 0xE86101, 0);
  lbl_new = text_img("NEW", 1, 0, 0xFFFFFF, 0xFFFFFF, 0);
  lbl_ok = text_img("OK", 2, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  lbl_play = text_img("PLAY", 2, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  lbl_scores = text_img("SCORE", 2, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  lbl_resume = text_img("RESUME", 2, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  lbl_pause = text_img("PAUSE", 1, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  lbl_tap = text_img("TAP", 2, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  lbl_hint_title = text_img("PRESS A TO PLAY", 1, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  lbl_hint_play = text_img("TAP OR PRESS A TO FLAP", 1, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  lbl_hint_over = text_img("PRESS A", 1, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  lbl_hint_pause = text_img("START TO RESUME", 1, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  img_settings = text_img("SETTINGS", 3, 2, TT, TB, C_OUT);
  lbl_settings = text_img("SETTINGS", 2, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  lbl_back = text_img("BACK", 2, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  {
    static const char *const rows[3] = {"BIRD", "BACKGROUND", "SOUND"};
    static const char *const sk[4] = {"RANDOM", "YELLOW", "BLUE", "RED"};
    static const char *const bgs[3] = {"RANDOM", "DAY", "NIGHT"};
    static const char *const sn[2] = {"ON", "OFF"};
    for (int i = 0; i < 3; i++)
      lbl_row[i] = text_img(rows[i], 1, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
    for (int i = 0; i < 4; i++)
      val_skin[i] = text_img(sk[i], 2, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
    for (int i = 0; i < 3; i++)
      val_bg[i] = text_img(bgs[i], 2, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
    for (int i = 0; i < 2; i++)
      val_snd[i] = text_img(sn[i], 2, 1, 0xFFFFFF, 0xFFFFFF, C_OUT);
  }
  for (int i = 0; i < 4; i++) {
    static const char *const t[4] = {"10", "20", "30", "40"};
    lbl_thr[i] = text_img(t[i], 1, 0, 0xE86101, 0xE86101, 0);
    medal_img[i] = make_medal(i);
  }
  bg_img[0] = make_bg(0);
  bg_img[1] = make_bg(1);
  ground_img = make_ground();
  hand_img = make_hand();
  rot_tmp = must(gfx_image_new(2 * ROT_R, 2 * ROT_R));
  build_birds();
}

// ---------------------------------------------------------------------------
// Sound: five little effects, made at the first start and kept as WAV files
// in the app's folder (delete one to have it made again, or replace it)
// ---------------------------------------------------------------------------
#define RATE 22050
enum { WAVE_SQUARE, WAVE_TRI, WAVE_NOISE };
typedef struct {
  int f0, f1, ms, wave, vol;
} Tone;

static int snd_wing = -1, snd_point = -1, snd_hit = -1, snd_die = -1,
           snd_swoosh = -1;

static void put16(uint8_t *p, unsigned v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t *p, unsigned v) {
  put16(p, v & 0xFFFF);
  put16(p + 2, v >> 16);
}

static int synth_wav(const char *name, const Tone *t, int n) {
  static uint32_t words[(44 + 2 * 14000) / 4 + 1]; // 4-aligned for the samples
  uint8_t *buf = (uint8_t *)words;
  char path[300];
  int16_t *pcm = (int16_t *)(void *)(buf + 44);
  int count = 0;
  unsigned phase = 0, rnd = 12345;

  snprintf(path, sizeof(path), "%s/%s", app_dir(), name);
  if (!fs_exists(path)) {
    for (int k = 0; k < n; k++) {
      int len = t[k].ms * RATE / 1000;
      for (int i = 0; i < len && count < 14000; i++, count++) {
        int f = t[k].f0 + (t[k].f1 - t[k].f0) * i / len;
        int v;
        phase = (phase + (unsigned)(f * 65536 / RATE)) & 0xFFFF;
        if (t[k].wave == WAVE_SQUARE)
          v = phase & 0x8000 ? 9000 : -9000;
        else if (t[k].wave == WAVE_TRI)
          v = (phase < 0x8000 ? (int)phase - 0x4000 : 0xC000 - (int)phase) * 2;
        else {
          rnd = rnd * 1664525u + 1013904223u;
          v = (int)(rnd >> 17) - 16384;
        }
        v = v * t[k].vol / 100 * (len - i) / len;
        pcm[count] = (int16_t)v;
      }
    }
    memcpy(buf, "RIFF", 4);
    put32(buf + 4, 36 + 2 * count);
    memcpy(buf + 8, "WAVEfmt ", 8);
    put32(buf + 16, 16);
    put16(buf + 20, 1); // PCM
    put16(buf + 22, 1); // mono
    put32(buf + 24, RATE);
    put32(buf + 28, RATE * 2);
    put16(buf + 32, 2);
    put16(buf + 34, 16);
    memcpy(buf + 36, "data", 4);
    put32(buf + 40, 2 * count);
    fs_write_file(path, buf, 44 + 2 * (size_t)count);
  }
  return snd_load(path);
}

static void load_sounds(void) {
  static const Tone wing[] = {{330, 720, 80, WAVE_TRI, 70}};
  static const Tone point[] = {{988, 988, 55, WAVE_SQUARE, 95},
                               {1319, 1319, 130, WAVE_SQUARE, 95}};
  static const Tone hit[] = {{0, 0, 70, WAVE_NOISE, 80},
                             {220, 90, 110, WAVE_TRI, 90}};
  static const Tone die[] = {{520, 140, 380, WAVE_TRI, 70}};
  static const Tone swoosh[] = {{0, 0, 160, WAVE_NOISE, 50},
                                {0, 0, 90, WAVE_NOISE, 20}};

  if (!snd_available() || !fs_mkdir(app_dir()))
    return;
  snd_wing = synth_wav("wing.wav", wing, 1);
  snd_point = synth_wav("point.wav", point, 2);
  snd_hit = synth_wav("hit.wav", hit, 2);
  snd_die = synth_wav("die.wav", die, 1);
  snd_swoosh = synth_wav("swoosh.wav", swoosh, 2);
}

// ---------------------------------------------------------------------------
// The best score
// ---------------------------------------------------------------------------
static void best_path(char *p, size_t n) {
  snprintf(p, n, "%s/best.txt", app_dir());
}

static void load_best(void) {
  char p[300];
  FILE *f;
  best_path(p, sizeof(p));
  f = fopen(p, "r");
  if (f) {
    if (fscanf(f, "%d", &best) != 1 || best < 0)
      best = 0;
    fclose(f);
  }
}

static void save_best(void) {
  char p[300];
  FILE *f;
  if (!best_dirty || !fs_mkdir(app_dir()))
    return;
  best_path(p, sizeof(p));
  f = fopen(p, "w");
  if (f) {
    fprintf(f, "%d\n", best);
    fclose(f);
    best_dirty = false;
  }
}

// Settings: the bird (0 random, 1 yellow, 2 blue, 3 red), the background
// (0 random, 1 day, 2 night) and the sound (1 on), in settings.txt.
static int set_skin, set_bg, set_sound = 1, set_cur;

static void load_settings(void) {
  char p[300];
  int a, b, c;
  FILE *f;
  snprintf(p, sizeof(p), "%s/settings.txt", app_dir());
  f = fopen(p, "r");
  if (!f)
    return;
  if (fscanf(f, "%d %d %d", &a, &b, &c) == 3 && a >= 0 && a <= 3 && b >= 0 &&
      b <= 2 && (c == 0 || c == 1)) {
    set_skin = a;
    set_bg = b;
    set_sound = c;
  }
  fclose(f);
}

static void save_settings(void) {
  char p[300];
  FILE *f;
  if (!fs_mkdir(app_dir()))
    return;
  snprintf(p, sizeof(p), "%s/settings.txt", app_dir());
  f = fopen(p, "w");
  if (f) {
    fprintf(f, "%d %d %d\n", set_skin, set_bg, set_sound);
    fclose(f);
  }
}

// The look the settings ask for; "random" picks anew each time.
static void apply_look(void) {
  night = set_bg ? set_bg - 1 : rand() & 1;
  bird_col = set_skin ? set_skin - 1 : rand() % 3;
}

static void sfx(int handle) {
  if (set_sound)
    snd_play(handle);
}

// ---------------------------------------------------------------------------
// Game logic
// ---------------------------------------------------------------------------
static bool in_rect(const Rect *r, int x, int y) {
  return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h;
}

static void go(State s) {
  if (fade_dir)
    return;
  next_state = s;
  fade_dir = 1;
  sfx(snd_swoosh);
}

static void clear_pipes(void) {
  memset(pipes, 0, sizeof(pipes));
}

static void enter_title(void) {
  state = ST_TITLE;
  apply_look();
  clear_pipes();
  paused = false;
}

static void enter_ready(void) {
  state = ST_READY;
  score = 0;
  disp_score = 0;
  is_new = false;
  bird_y = READY_Y * FP;
  bird_vy = 0;
  bird_deg = 0;
  landed = false;
  clear_pipes();
}

static void spawn_pipe(int x_fp) {
  int lo = GAP_MIN, hi = GAP_MAX, g;
  if (last_gap) {
    if (last_gap - GAP_STEP > lo)
      lo = last_gap - GAP_STEP;
    if (last_gap + GAP_STEP < hi)
      hi = last_gap + GAP_STEP;
  }
  g = lo + rand() % (hi - lo + 1);
  for (int i = 0; i < NPIPES; i++)
    if (!pipes[i].on) {
      pipes[i].on = true;
      pipes[i].passed = false;
      pipes[i].x = x_fp;
      pipes[i].gap = g;
      break;
    }
  last_x = x_fp;
  last_gap = g;
}

static void flap(void) {
  bird_vy = FLAP_V;
  sfx(snd_wing);
}

static void start_play(void) {
  state = ST_PLAY;
  last_gap = 0;
  spawn_pipe((BIRD_X + 195) * FP);
  flap();
}

static bool box_hit(int bx, int by, int x0, int y0, int x1, int y1) {
  return bx + HIT_W > x0 && bx - HIT_W < x1 && by + HIT_H > y0 && by - HIT_H < y1;
}

static void die(bool ground) {
  state = ST_FALL;
  flash = 255;
  landed = false;
  land_t = 0;
  die_delay = ground ? 0 : 8;
  sfx(snd_hit);
  if (ground)
    sfx(snd_die);
  if (bird_vy < 0)
    bird_vy = 0;
}

static void move_world(void) {
  ground_off += SPEED;
}

static void update_play(bool flapped) {
  int by;

  if (flapped)
    flap();
  bird_vy += GRAVITY;
  if (bird_vy > MAX_V)
    bird_vy = MAX_V;
  bird_y += bird_vy;
  if (bird_y < 0) {
    bird_y = 0;
    bird_vy = 0;
  }
  move_world();

  last_x -= SPEED;
  for (int i = 0; i < NPIPES; i++)
    if (pipes[i].on) {
      pipes[i].x -= SPEED;
      if (pipes[i].x < -CAP_W * FP)
        pipes[i].on = false;
    }
  if (last_x + PIPE_SPACE * FP <= (W + CAP_W / 2) * FP)
    spawn_pipe(last_x + PIPE_SPACE * FP);

  for (int i = 0; i < NPIPES; i++)
    if (pipes[i].on && !pipes[i].passed && pipes[i].x / FP <= BIRD_X) {
      pipes[i].passed = true;
      score++;
      sfx(snd_point);
    }

  by = bird_y / FP;
  if (by + HIT_H >= GROUND_Y) {
    bird_y = (GROUND_Y - HIT_H) * FP;
    die(true);
    landed = true;
    return;
  }
  for (int i = 0; i < NPIPES; i++) {
    int px, g;
    if (!pipes[i].on)
      continue;
    px = pipes[i].x / FP;
    g = pipes[i].gap;
    if (box_hit(BIRD_X, by, px - PIPE_W / 2, -400, px + PIPE_W / 2, g - CAP_H) ||
        box_hit(BIRD_X, by, px - CAP_W / 2, g - CAP_H, px + CAP_W / 2, g) ||
        box_hit(BIRD_X, by, px - CAP_W / 2, g + GAP, px + CAP_W / 2, g + GAP + CAP_H) ||
        box_hit(BIRD_X, by, px - PIPE_W / 2, g + GAP + CAP_H, px + PIPE_W / 2, GROUND_Y)) {
      die(false);
      return;
    }
  }
}

static void update_fall(void) {
  if (die_delay && --die_delay == 0)
    sfx(snd_die);
  if (!landed) {
    bird_vy += GRAVITY * 2;
    if (bird_vy > 2 * MAX_V)
      bird_vy = 2 * MAX_V;
    bird_y += bird_vy;
    if (bird_y / FP + HIT_H >= GROUND_Y) {
      bird_y = (GROUND_Y - HIT_H) * FP;
      landed = true;
    }
  } else if (++land_t >= 28) {
    state = ST_OVER;
    over_t = 0;
    disp_score = 0;
    is_new = score > best;
    if (is_new) {
      best = score;
      best_dirty = true;
      save_best();
    }
  }
}

static int medal_for(int s) {
  return s >= 40 ? 3 : s >= 30 ? 2 : s >= 20 ? 1 : s >= 10 ? 0 : -1;
}

// One logic step.
static void step(bool first) {
  bool press = first && (in.press || (in.tap && !in_rect(&BTN_PAUSE, in.tx, in.ty)));
  bool tapped = first && in.tap;
  int tx = in.tx, ty = in.ty;

  tick++;
  if (fade_dir) {
    fade += 28 * fade_dir;
    if (fade_dir > 0 && fade >= 255) {
      fade = 255;
      fade_dir = -1;
      switch (next_state) {
      case ST_TITLE: enter_title(); break;
      case ST_READY: enter_ready(); break;
      default: state = next_state; break;
      }
    } else if (fade_dir < 0 && fade <= 0) {
      fade = 0;
      fade_dir = 0;
    }
    bird_anim++;
    if (state == ST_TITLE || state == ST_READY || state == ST_SCORES)
      move_world();
    return;
  }
  if (flash > 0)
    flash -= 22;
  if (flash < 0)
    flash = 0;

  switch (state) {
  case ST_TITLE:
    bird_anim++;
    move_world();
    if (first && (in.a || (tapped && in_rect(&BTN_PLAY, tx, ty))))
      go(ST_READY);
    else if (tapped && in_rect(&BTN_SCORE, tx, ty))
      go(ST_SCORES);
    else if (tapped && in_rect(&BTN_SET, tx, ty))
      go(ST_SETTINGS);
    else if (first && (in.b || in.start))
      app_quit();
    break;
  case ST_SETTINGS: {
    int dir = 0;
    bird_anim++;
    move_world();
    if (!first)
      break;
    if (in.up)
      set_cur = (set_cur + 2) % 3;
    if (in.down)
      set_cur = (set_cur + 1) % 3;
    if (in.a || in.right)
      dir = 1;
    if (in.left)
      dir = -1;
    for (int i = 0; i < 3; i++)
      if (tapped && in_rect(&BTN_ROW[i], tx, ty)) {
        set_cur = i;
        dir = 1;
      }
    if (dir) {
      if (set_cur == 0)
        set_skin = (set_skin + 4 + dir) % 4;
      else if (set_cur == 1)
        set_bg = (set_bg + 3 + dir) % 3;
      else
        set_sound ^= 1;
      apply_look();
      sfx(snd_point);
    }
    if (in.b || in.start || (tapped && in_rect(&BTN_BACK, tx, ty))) {
      save_settings();
      go(ST_TITLE);
    }
    break;
  }
  case ST_SCORES:
    move_world();
    if (first && (in.a || in.b || in.start || (tapped && in_rect(&BTN_OK, tx, ty))))
      go(ST_TITLE);
    break;
  case ST_READY:
    bird_anim++;
    move_world();
    if (first && in.start)
      go(ST_TITLE);
    else if (press)
      start_play();
    break;
  case ST_PLAY:
    if (paused) {
      if (first && (in.start || in.a || (tapped && in_rect(&BTN_RESUME, tx, ty))))
        paused = false;
      break;
    }
    if (first && (in.start || (tapped && in_rect(&BTN_PAUSE, tx, ty)))) {
      paused = true;
      break;
    }
    bird_anim++;
    update_play(press);
    break;
  case ST_FALL:
    update_fall();
    break;
  case ST_OVER:
    over_t++;
    if (over_t >= 34 && disp_score < score)
      disp_score++;
    if (over_t > 44 && first && (in.a || (tapped && in_rect(&BTN_OK, tx, ty))))
      go(ST_TITLE);
    break;
  }
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
// The sky, city and bushes never change, so they are drawn once into the
// screens' own memory layout (3 bytes a pixel, by column, turned: pixel (x, y)
// is at ((x * 240) + (239 - y)) * 3), kept, and copied back each frame. That is
// far cheaper than blending the picture again 60 times a second. The ground
// repeats every 8 pixels, so it is 8 strips, one per column of the pattern, that
// are copied column by column to make it scroll.
#define COL_BYTES (SCREEN_HEIGHT * 3)
#define TOP_BYTES (SCREEN_TOP_WIDTH * COL_BYTES)
#define BOT_BYTES (SCREEN_BOTTOM_WIDTH * COL_BYTES)

static uint8_t *snap_top[2], *snap_bot[2];
static uint8_t ground_col[8][GROUND_H * 3];

static void draw_sky(Screen s) {
  int w = gfx_width(s), off = (W - w) / 2;
  gfx_rect(s, 0, 0, w, GROUND_Y, SKY[night]);
  gfx_image_part(s, bg_img[night], off, 0, w, BG_H, 0, GROUND_Y - BG_H);
}

static uint8_t *keep(Screen s, size_t bytes) {
  uint8_t *p = malloc(bytes);
  if (!p)
    exit(1);
  memcpy(p, gfx_framebuffer(s), bytes);
  return p;
}

static void build_snapshots(void) {
  for (int n = 0; n < 2; n++) {
    night = n;
    draw_sky(SCREEN_TOP);
    gfx_image(SCREEN_TOP, ground_img, 0, GROUND_Y);
    snap_top[n] = keep(SCREEN_TOP, TOP_BYTES);
    draw_sky(SCREEN_BOTTOM);
    gfx_image(SCREEN_BOTTOM, ground_img, 0, GROUND_Y);
    snap_bot[n] = keep(SCREEN_BOTTOM, BOT_BYTES);
  }
  for (int k = 0; k < 8; k++)
    for (int y = 0; y < GROUND_H; y++) {
      uint32_t c = ground_img->pixels[y * ground_img->w + k];
      uint8_t *p = ground_col[k] + (GROUND_H - 1 - y) * 3;
      p[0] = (uint8_t)c;
      p[1] = (uint8_t)(c >> 8);
      p[2] = (uint8_t)(c >> 16);
    }
}

// The scene behind the game, on the top screen: sky, city, bushes.
static void draw_scene(void) {
  memcpy(gfx_framebuffer(SCREEN_TOP), snap_top[night], TOP_BYTES);
}

// The ground, scrolled by the world's offset.
static void draw_ground(void) {
  uint8_t *fb = gfx_framebuffer(SCREEN_TOP);
  int off = (ground_off / FP) & 7;
  for (int x = 0; x < W; x++)
    memcpy(fb + x * COL_BYTES, ground_col[(x + off) & 7], GROUND_H * 3);
}

// A pipe is drawn in vertical stripes, each pixel once: dark outline, body, a
// light and a lighter edge, body, shadow, body, outline.
static void pipe_strips(Screen s, int x, int y, int w, int h) {
  if (h <= 0)
    return;
  gfx_rect(s, x, y, 1, h, C_OUT);
  gfx_rect(s, x + 1, y, 1, h, 0x73BF2E);
  gfx_rect(s, x + 2, y, 4, h, 0x9CE659);
  gfx_rect(s, x + 6, y, 2, h, 0x86D040);
  gfx_rect(s, x + 8, y, w - 16, h, 0x73BF2E);
  gfx_rect(s, x + w - 8, y, 6, h, 0x558022);
  gfx_rect(s, x + w - 2, y, 1, h, 0x73BF2E);
  gfx_rect(s, x + w - 1, y, 1, h, C_OUT);
}

static void pipe_cap(Screen s, int x, int y, int w, int h) {
  pipe_strips(s, x, y + 1, w, h - 2);
  gfx_rect(s, x, y, w, 1, C_OUT);
  gfx_rect(s, x, y + h - 1, w, 1, C_OUT);
}

static void draw_pipe(Screen s, const Pipe *p) {
  int cx = p->x / FP, g = p->gap;
  pipe_strips(s, cx - PIPE_W / 2, 0, PIPE_W, g - CAP_H + 1);
  pipe_strips(s, cx - PIPE_W / 2, g + GAP + CAP_H - 1, PIPE_W,
              GROUND_Y - (g + GAP + CAP_H - 1));
  pipe_cap(s, cx - CAP_W / 2, g - CAP_H, CAP_W, CAP_H);
  pipe_cap(s, cx - CAP_W / 2, g + GAP, CAP_W, CAP_H);
}

static void draw_score(Screen s, int n, int y) {
  int w = number_width(big_digit, n, 0);
  draw_number(s, big_digit, n, (W - w) / 2, y, 0);
}

static void draw_button(Screen s, const Rect *r, uint32_t top, uint32_t bot,
                        const GfxImage *label) {
  int dy = hid_touch_held() && in_rect(r, hid_touch_x(), hid_touch_y()) ? 2 : 0;
  gfx_round_rect(s, r->x, r->y + dy, r->w, r->h, 6, C_OUT);
  gfx_round_rect(s, r->x + 2, r->y + 2 + dy, r->w - 4, r->h - 4, 5, 0xFFFFFF);
  gfx_round_rect(s, r->x + 3, r->y + 3 + dy, r->w - 6, r->h - 6, 4, bot);
  gfx_round_rect(s, r->x + 3, r->y + 3 + dy, r->w - 6, (r->h - 6) / 2, 4, top);
  gfx_image(s, label, r->x + (r->w - label->w) / 2,
            r->y + (r->h - label->h) / 2 + dy);
}

static void draw_sparkle(Screen s, int x, int y, int size) {
  gfx_rect(s, x - size, y, 2 * size + 1, 1, 0xFFFFFF);
  gfx_rect(s, x, y - size, 1, 2 * size + 1, 0xFFFFFF);
  gfx_rect(s, x - 1, y - 1, 3, 3, 0xFFFFFF);
}

static void draw_panel(int y, int shown) {
  const Screen s = SCREEN_TOP;
  int x = (W - 176) / 2;
  int m = medal_for(shown);

  gfx_round_rect(s, x, y, 176, 88, 6, C_OUT);
  gfx_round_rect(s, x + 2, y + 2, 172, 84, 5, 0xFFFFFF);
  gfx_round_rect(s, x + 3, y + 3, 170, 82, 4, 0xDED895);
  // the slot for the medal, and the medal once the count has reached the score
  gfx_round_rect(s, x + 12, y + 28, 56, 52, 4, 0xD0C27A);
  gfx_image(s, lbl_medal, x + 40 - lbl_medal->w / 2, y + 12);
  if (m >= 0 && shown == score) {
    gfx_image(s, medal_img[m], x + 40 - 11, y + 54 - 11);
    if (((over_t / 6) & 3) == 1)
      draw_sparkle(s, x + 40 - 6, y + 54 - 6, 3);
    if (((over_t / 6) & 3) == 3)
      draw_sparkle(s, x + 40 + 5, y + 54 + 4, 2);
  }
  gfx_image(s, lbl_score, x + 164 - lbl_score->w, y + 8);
  draw_number(s, small_digit, shown, x + 164 - number_width(small_digit, shown, 0),
              y + 19, 0);
  gfx_image(s, lbl_best, x + 164 - lbl_best->w, y + 46);
  draw_number(s, small_digit, best, x + 164 - number_width(small_digit, best, 0),
              y + 57, 0);
  if (is_new) {
    gfx_round_rect(s, x + 92, y + 45, 26, 12, 3, 0xE23B2B);
    gfx_image(s, lbl_new, x + 92 + (26 - lbl_new->w) / 2, y + 48);
  }
}

static void draw_scores_page(void) {
  const Screen s = SCREEN_TOP;
  int x = (W - 176) / 2, y = 80;

  gfx_round_rect(s, x, y, 176, 88, 6, C_OUT);
  gfx_round_rect(s, x + 2, y + 2, 172, 84, 5, 0xFFFFFF);
  gfx_round_rect(s, x + 3, y + 3, 170, 82, 4, 0xDED895);
  gfx_image(s, lbl_best, x + 88 - lbl_best->w / 2, y + 10);
  draw_number(s, small_digit, best, x + 88 - number_width(small_digit, best, 0) / 2,
              y + 21, 0);
  for (int i = 0; i < 4; i++) {
    int mx = x + 14 + i * 40;
    gfx_round_rect(s, mx - 2, y + 44, 30, 30, 4, 0xD0C27A);
    if (best >= (i + 1) * 10)
      gfx_image(s, medal_img[i], mx + 2, y + 48);
    gfx_image(s, lbl_thr[i], mx + 13 - lbl_thr[i]->w / 2, y + 76);
  }
}

static void draw_hand(int cx, int y) {
  int dy = ((tick / 24) & 1) ? 2 : 0;
  gfx_image(SCREEN_TOP, hand_img, cx - HAND_W / 2, y + dy);
}

static int bob(void) { return (int)(sinf((float)tick * 0.14f) * 4.0f); }

static const int WING_SEQ[4] = {1, 0, 1, 2};

static void draw_top(void) {
  const Screen s = SCREEN_TOP;
  const GfxImage *b = bird_img[bird_col][WING_SEQ[(bird_anim / 4) & 3]];
  int bx = BIRD_X, by = bird_y / FP, deg = 0;

  draw_scene();
  for (int i = 0; i < NPIPES; i++)
    if (pipes[i].on)
      draw_pipe(s, &pipes[i]);
  draw_ground();

  switch (state) {
  case ST_TITLE:
  case ST_SETTINGS:
    bx = W / 2;
    by = 112 + bob();
    break;
  case ST_READY:
    by = READY_Y + bob();
    break;
  case ST_PLAY:
    deg = bird_vy * 90 / 1792;
    if (deg < -28)
      deg = -28;
    break;
  case ST_FALL:
  case ST_OVER:
    b = bird_img[bird_col][1];
    deg = bird_vy * 90 / 1792;
    if (deg > 90)
      deg = 90;
    if (landed)
      deg = 90;
    break;
  default:
    break;
  }
  if (state != ST_SCORES)
    draw_bird(s, bx, by, deg, b);

  switch (state) {
  case ST_TITLE:
    draw_centered(s, img_logo, W / 2, 30);
    break;
  case ST_SETTINGS:
    draw_centered(s, img_settings, W / 2, 30);
    break;
  case ST_SCORES:
    draw_centered(s, img_logo, W / 2, 24);
    draw_scores_page();
    break;
  case ST_READY:
    draw_score(s, 0, 14);
    draw_centered(s, img_ready, W / 2, 44);
    draw_hand(BIRD_X + 70, 128);
    break;
  case ST_PLAY:
    draw_score(s, score, 14);
    if (paused) {
      gfx_rect_blend(s, 0, 0, W, H, COLOR_BLACK, 90);
      gfx_triangle(s, W / 2 - 14, H / 2 - 22, W / 2 - 14, H / 2 + 22, W / 2 + 22,
                   H / 2, C_OUT);
      gfx_triangle(s, W / 2 - 9, H / 2 - 14, W / 2 - 9, H / 2 + 14, W / 2 + 14,
                   H / 2, 0xFFFFFF);
    }
    break;
  case ST_FALL:
    draw_score(s, score, 14);
    break;
  case ST_OVER: {
    int t = over_t, ty = 38, py = 84;
    if (t < 10)
      ty += (10 - t) * (10 - t) / 5;
    draw_centered(s, img_over, W / 2, ty);
    if (t >= 14) {
      int pt = t - 14 > 14 ? 14 : t - 14;
      py += (H - 84) * (14 - pt) * (14 - pt) / 196;
      draw_panel(py, disp_score);
    }
    break;
  }
  }

  if (flash > 0)
    gfx_rect_blend(s, 0, 0, W, H, COLOR_WHITE, flash);
  if (fade > 0)
    gfx_rect_blend(s, 0, 0, W, H, COLOR_BLACK, fade);
}

static int pressed_button(void) {
  const Rect *const all[] = {&BTN_PLAY, &BTN_SCORE, &BTN_OK, &BTN_RESUME, &BTN_PAUSE,
                             &BTN_SET, &BTN_BACK, &BTN_ROW[0], &BTN_ROW[1], &BTN_ROW[2]};
  if (!hid_touch_held())
    return 0;
  for (int i = 0; i < 10; i++)
    if (in_rect(all[i], hid_touch_x(), hid_touch_y()))
      return i + 1;
  return 0;
}

static void draw_bottom_now(void) {
  const Screen s = SCREEN_BOTTOM;
  const int cx = SCREEN_BOTTOM_WIDTH / 2;

  memcpy(gfx_framebuffer(s), snap_bot[night], BOT_BYTES);
  if (!fade_dir || fade < 160) {
    switch (state) {
    case ST_TITLE:
      draw_button(s, &BTN_PLAY, 0x8FE04A, 0x5CB82A, lbl_play);
      draw_button(s, &BTN_SCORE, 0xFFB43C, 0xF47A20, lbl_scores);
      draw_button(s, &BTN_SET, 0xFFFFFF, 0xDDDDDD, lbl_settings);
      break;
    case ST_SETTINGS: {
      GfxImage *const vals[3] = {val_skin[set_skin], val_bg[set_bg], val_snd[set_sound ? 0 : 1]};
      for (int i = 0; i < 3; i++) {
        const Rect *r = &BTN_ROW[i];
        int dy = pressed_button() == 8 + i ? 2 : 0;
        gfx_round_rect(s, r->x, r->y + dy, r->w, r->h, 6, C_OUT);
        gfx_round_rect(s, r->x + 2, r->y + 2 + dy, r->w - 4, r->h - 4, 5,
                       i == set_cur ? 0xFFE04A : 0xFFFFFF);
        gfx_round_rect(s, r->x + 3, r->y + 3 + dy, r->w - 6, r->h - 6, 4, 0x4C9BD6);
        gfx_round_rect(s, r->x + 3, r->y + 3 + dy, r->w - 6, (r->h - 6) / 2, 4, 0x6DB8EE);
        gfx_image(s, lbl_row[i], r->x + 12, r->y + (r->h - lbl_row[i]->h) / 2 + dy);
        gfx_image(s, vals[i], r->x + r->w - 12 - vals[i]->w,
                  r->y + (r->h - vals[i]->h) / 2 + dy);
      }
      draw_button(s, &BTN_BACK, 0xFFB43C, 0xF47A20, lbl_back);
      gfx_print(s, cx - gfx_text_width(FONT_REGULAR, "Credit: Monta0127") / 2 + 1, 179,
                FONT_REGULAR, C_OUT, "Credit: Monta0127");
      gfx_print(s, cx - gfx_text_width(FONT_REGULAR, "Credit: Monta0127") / 2, 178,
                FONT_REGULAR, COLOR_WHITE, "Credit: Monta0127");
      break;
    }
    case ST_SCORES:
      draw_button(s, &BTN_OK, 0xFFB43C, 0xF47A20, lbl_ok);
      break;
    case ST_READY:
      draw_centered(s, lbl_tap, cx, 90);
      draw_centered(s, lbl_hint_play, cx, 120);
      break;
    case ST_PLAY:
      if (paused) {
        draw_button(s, &BTN_RESUME, 0x8FE04A, 0x5CB82A, lbl_resume);
        draw_centered(s, lbl_hint_pause, cx, 176);
      } else {
        draw_button(s, &BTN_PAUSE, 0xFFFFFF, 0xDDDDDD, lbl_pause);
        draw_centered(s, lbl_tap, cx, 100);
      }
      break;
    case ST_OVER:
      if (over_t > 40) {
        draw_button(s, &BTN_OK, 0xFFB43C, 0xF47A20, lbl_ok);
        draw_centered(s, lbl_hint_over, cx, 176);
      }
      break;
    default:
      break;
    }
  }
  if (fade > 0)
    gfx_rect_blend(s, 0, 0, SCREEN_BOTTOM_WIDTH, H, COLOR_BLACK, fade);
}

// The touch screen holds still, so it is drawn again only when what it shows
// changes (and now and then anyway, in case something drew over it).
static void draw_bottom(void) {
  static int last_sig = -1, age;
  int sig = state | (paused << 3) | ((over_t > 40) << 4) | (night << 5) |
            (pressed_button() << 6) | (fade << 10) |
            (set_skin << 20) | (set_bg << 22) | (set_sound << 24) | (set_cur << 25); // every step of a fade is a redraw

  if (sig == last_sig && ++age < 120)
    return;
  last_sig = sig;
  age = 0;
  draw_bottom_now();
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
static void read_input(void) {
  uint32_t d = hid_keys_down();
  if (d & (KEY_A | KEY_B | KEY_X | KEY_Y | KEY_UP | KEY_L | KEY_R))
    in.press = true;
  if (d & KEY_A)
    in.a = true;
  if (d & KEY_B)
    in.b = true;
  if (d & KEY_START)
    in.start = true;
  if (d & KEY_UP)
    in.up = true;
  if (d & KEY_DOWN)
    in.down = true;
  if (d & KEY_LEFT)
    in.left = true;
  if (d & KEY_RIGHT)
    in.right = true;
  if (hid_touch_down()) {
    in.tap = true;
    in.tx = hid_touch_x();
    in.ty = hid_touch_y();
  }
}

int main(void) {
  uint64_t last;
  int64_t acc = 0;

  srand((unsigned)time(NULL));
  load_best();
  load_settings();
  atexit(save_best);
  build_images();
  build_snapshots();
  load_sounds();
  enter_title();
  last = sys_micros();

  while (app_loop()) {
    uint64_t now = sys_micros();
    int n = 0;

    read_input();
    acc += (int64_t)(now - last);
    last = now;
    // Whole steps: normally one a frame; a slow frame runs two or three so
    // that the game keeps its speed.
    while (acc >= STEP_US - STEP_US / 8 && n < 4) {
      acc -= STEP_US;
      n++;
    }
    if (n == 4 || acc < -STEP_US)
      acc = 0;
    for (int i = 0; i < n; i++) {
      step(i == 0);
      if (i == 0)
        memset(&in, 0, sizeof(in)); // each press counts once
    }
    draw_top();
    draw_bottom();
  }
  return 0;
}
