/* harness.c - runs the real src/main.c on the PC against shim.c.
 *
 *   harness shots SEED PREFIX     scripted run, writes PREFIX_<name>.ppm
 *   harness bot SEED FRAMES       a bot plays; prints the score of every game
 *   harness human SEED FRAMES     the same bot with a human's reaction time
 *
 * The bot and the screenshots read the game's own variables, since main.c is
 * included here. */
#include <time.h>

static unsigned g_seed = 1;
static int g_limit;
static time_t fake_time(time_t *t) {
  (void)t;
  return (time_t)g_seed;
}
#define time fake_time

#include "shim.c"

#define main game_main
#include "../src/main.c"
#undef main

static const char *g_prefix;
static int g_games, g_scores[200];
static State g_prev_state = ST_TITLE;
static int g_reaction; /* frames the "human" waits before acting */
static int g_flap_wait;
static int g_over_wait = 60; /* frames on the game over screen before the bot presses A */

static void shot(const char *name) {
  char p[300];
  snprintf(p, sizeof(p), "%s_%s.ppm", g_prefix, name);
  dump_ppm(p);
  printf("shot %s (tick %d, state %d)\n", name, tick, state);
}

static void press(uint32_t k) { g_keys_down |= k; g_keys_held |= k; }
static void touch(int x, int y) {
  g_touch_down = g_touch_held = true;
  g_touch_x = x;
  g_touch_y = y;
}

/* The bot: aim a little under the middle of the next gap and flap when
 * the bird sinks below that and is not already rising. */
static bool bot_wants_flap(void) {
  int by = bird_y / FP, t = -1, ty;
  for (int i = 0; i < NPIPES; i++)
    if (pipes[i].on && pipes[i].x / FP + CAP_W / 2 + HIT_W > BIRD_X &&
        (t < 0 || pipes[i].x < pipes[t].x))
      t = i;
  ty = t < 0 ? READY_Y : pipes[t].gap + GAP / 2 + 8;
  if (state == ST_READY)
    return by + bird_vy / FP > READY_Y + 6;
  return by > ty && bird_vy > -100;
}

static bool hook_bot(int frame) {
  (void)frame;
  if (state != g_prev_state) {
    if (state == ST_OVER) {
      if (g_games < 200)
        g_scores[g_games] = score;
      g_games++;
    }
    g_prev_state = state;
  }
  switch (state) {
  case ST_TITLE:
    if (tick % 40 == 20 && !fade_dir)
      press(KEY_A);
    break;
  case ST_READY:
    if (tick % 30 == 10 && !fade_dir)
      press(KEY_A);
    break;
  case ST_PLAY:
    if (bot_wants_flap()) {
      if (g_flap_wait++ >= g_reaction) {
        press(KEY_A);
        g_flap_wait = 0;
      }
    } else {
      g_flap_wait = 0;
    }
    break;
  case ST_OVER:
    if (over_t > g_over_wait)
      press(KEY_A);
    break;
  default:
    break;
  }
  return true;
}

/* ---- screenshots ---- */
static bool hook_shots(int frame) {
  static int shots_done, phase, phase_t;
  static bool got_title, got_ready, got_play, got_hit, got_over1, got_over2;
  static bool got_scores, got_pause, got_night;
  (void)frame;
  if (frame == 1 && getenv("FB_NIGHT"))
    night = atoi(getenv("FB_NIGHT"));
  if (frame == 1 && getenv("FB_BIRD"))
    bird_col = atoi(getenv("FB_BIRD"));
  g_over_wait = 130;
  phase_t++;
  if (getenv("FB_DEBUG") && frame % 300 == 0)
    printf("frame %d state %d score %d tick %d paused %d fade %d/%d\n", frame, state, score, tick, paused, fade, fade_dir);

  if (state == ST_TITLE && tick == 15 && !got_title) {
    got_title = true;
    shot("title");
  }
  if (state == ST_READY && !got_ready && tick > 0 && phase_t > 0) {
    static int rt;
    if (++rt == 40) {
      got_ready = true;
      shot("ready");
    }
  }
  if (state == ST_PLAY && score >= 3 && !got_play) {
    got_play = true;
    shot("play");
  }
  if (state == ST_PLAY && score >= 2 && !got_pause && got_play) {
    /* press START for a pause */
  }
  if (state == ST_FALL && flash > 150 && !got_hit) {
    got_hit = true;
    shot("hit");
  }
  if (state == ST_OVER && over_t == 24 && !got_over1) {
    got_over1 = true;
    shot("over1");
  }
  if (state == ST_OVER && over_t == 110 && !got_over2) {
    got_over2 = true;
    shot("over2");
  }
  (void)shots_done;
  (void)phase;
  (void)got_scores;
  (void)got_night;

  /* A pause once, as soon as the game has started */
  if (state == ST_PLAY && score == 1 && !got_pause) {
    static int pt;
    if (pt == 0) {
      press(KEY_START);
      pt = 1;
    } else if (pt == 1) {
      shot("pause");
      got_pause = true;
      press(KEY_START);
    }
  }
  if (state == ST_PLAY && score >= 5)
    return !(got_over2 && state == ST_OVER && over_t > 112); /* let it crash */
  return hook_bot(frame) && !(got_over2 && state == ST_OVER && over_t > 112);
}

static bool hook_settings(int frame) {
  static int t, shots;
  (void)frame;
  t++;
  if (state == ST_TITLE && t == 30 && !fade_dir)
    touch(BTN_SET.x + 10, BTN_SET.y + 10);
  if (state == ST_SETTINGS && !fade_dir) {
    static int st;
    st++;
    if (st == 30)
      shot("settings1");
    if (st == 31)
      touch(BTN_ROW[0].x + 10, BTN_ROW[0].y + 10); /* skin -> yellow */
    if (st == 35)
      touch(BTN_ROW[1].x + 10, BTN_ROW[1].y + 10); /* bg -> day */
    if (st == 39)
      touch(BTN_ROW[2].x + 10, BTN_ROW[2].y + 10); /* sound off */
    if (st == 60) {
      shot("settings2");
      printf("skin %d bg %d sound %d night %d bird %d\n", set_skin, set_bg, set_sound, night, bird_col);
      touch(BTN_BACK.x + 10, BTN_BACK.y + 10);
      shots = 1;
    }
  }
  if (shots && state == ST_TITLE && !fade_dir)
    return false;
  return true;
}

static bool hook_scores(int frame) {
  static int t;
  (void)frame;
  t++;
  if (state == ST_TITLE && t == 30 && !fade_dir) {
    touch(BTN_SCORE.x + 10, BTN_SCORE.y + 10);
  }
  if (state == ST_SCORES) {
    static int st;
    if (++st == 40) {
      shot("scores");
      return false;
    }
  }
  return true;
}

/* Random keys and taps, to shake out crashes and stuck states. */
static unsigned g_fuzz_state = 7;
static int fuzz_rand(int n) {
  g_fuzz_state = g_fuzz_state * 1103515245u + 12345u;
  return (int)((g_fuzz_state >> 16) % (unsigned)n);
}
static int g_fuzz_states[8], g_fuzz_max_stuck;
static bool hook_fuzz(int frame) {
  static State last_state = ST_TITLE;
  static int same;
  if (frame > g_limit)
    return false;
  g_fuzz_states[state]++;
  if (state == last_state)
    same++;
  else {
    same = 0;
    last_state = state;
  }
  if (same > g_fuzz_max_stuck)
    g_fuzz_max_stuck = same;
  if (fuzz_rand(6) == 0) {
    static const uint32_t keys[] = {KEY_A, KEY_B, KEY_X, KEY_Y, KEY_UP, KEY_L, KEY_R,
                                    KEY_START, KEY_SELECT, KEY_DOWN, KEY_LEFT, KEY_RIGHT};
    uint32_t k = keys[fuzz_rand(12)];
    if (state == ST_TITLE && (k & (KEY_B | KEY_START)))
      k = KEY_A; /* B and START quit the app from the title */
    press(k);
  }
  if (fuzz_rand(10) == 0)
    touch(fuzz_rand(320), fuzz_rand(240));
  return true;
}

static bool hook_bot_limited(int frame) {
  return frame <= g_limit && hook_bot(frame);
}

int main(int argc, char **argv) {
  setvbuf(stdout, NULL, _IONBF, 0);
  const char *mode = argc > 1 ? argv[1] : "shots";
  g_seed = argc > 2 ? (unsigned)atoi(argv[2]) : 1;
  g_prefix = argc > 3 ? argv[3] : "shot";
  system("rm -rf /tmp/flappybird_host");

  if (!strcmp(mode, "shots")) {
    g_hook = hook_shots;
    game_main();
  } else if (!strcmp(mode, "settings")) {
    g_hook = hook_settings;
    game_main();
    {
      char p[300];
      snprintf(p, sizeof p, "%s/settings.txt", app_dir());
      FILE *f = fopen(p, "r");
      char b[64] = "";
      if (f) { if (!fgets(b, 64, f)) b[0] = 0; fclose(f); }
      printf("settings.txt: %s", b);
    }
  } else if (!strcmp(mode, "scores")) {
    best = 23;
    g_hook = hook_scores;
    game_main();
  } else if (!strcmp(mode, "fuzz")) {
    g_limit = argc > 3 ? atoi(argv[3]) : 20000;
    g_fuzz_state = g_seed * 2654435761u + 1;
    g_hook = hook_fuzz;
    game_main();
    printf("fuzz ok: %d frames; frames per state:", g_limit);
    for (int i = 0; i < 6; i++)
      printf(" %d", g_fuzz_states[i]);
    printf("; longest time in one state %d frames\n", g_fuzz_max_stuck);
  } else {
    int sum = 0, max = 0;
    g_limit = argc > 3 ? atoi(argv[3]) : 20000;
    g_reaction = !strcmp(mode, "human") ? (argc > 4 ? atoi(argv[4]) : 6) : 0;
    g_hook = hook_bot_limited;
    game_main();
    for (int i = 0; i < g_games && i < 200; i++) {
      sum += g_scores[i];
      if (g_scores[i] > max)
        max = g_scores[i];
    }
    printf("%d games, best %d, mean %.1f\n", g_games, max,
           g_games ? (double)sum / g_games : 0.0);
    printf("scores:");
    for (int i = 0; i < g_games && i < 40; i++)
      printf(" %d", g_scores[i]);
    printf("\n");
  }
  return 0;
}
