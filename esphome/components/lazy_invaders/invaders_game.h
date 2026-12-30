// Lazy Invaders - the game itself, with no ESPHome code in it, so it can be tested on a PC.
// 128 x 128 screen. Our own alien designs (not the arcade ones).
// Controls: left / right move, fire shoots. The ESPHome part (lazy_invaders.cpp) feeds the buttons in,
// calls tick() every 20 ms and draw() for each frame, and turns the sound events into beeps.
#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>

namespace lazy_invaders_core {

class Canvas {
 public:
  virtual ~Canvas() = default;
  virtual void clear() = 0;
  virtual void rect(int x, int y, int w, int h, uint32_t rgb) = 0;   // filled
  void pixel(int x, int y, uint32_t rgb) { rect(x, y, 1, 1, rgb); }
};

// sound events, set during tick(), read and cleared by the caller
enum : uint32_t {
  SND_SHOOT = 1, SND_ALIEN_HIT = 2, SND_PLAYER_DIE = 4, SND_UFO = 8, SND_UFO_HIT = 16,
  SND_MARCH0 = 32, SND_MARCH1 = 64, SND_MARCH2 = 128, SND_MARCH3 = 256,
  SND_LEVEL = 512, SND_WIN = 1024, SND_GAME_OVER = 2048, SND_START = 4096,
};

class Game {
 public:
  static const int W = 128, H = 128;
  static const int ROWS = 5, COLS = 7, LEVELS = 3, LIVES = 3;
  static const int TICK_MS = 20;

  enum State { TITLE, PLAYING, DYING, LEVEL_CLEAR, CONTINUE, WIN, FINISHED };

  uint32_t hi_score = 0;
  uint32_t sounds = 0;

  void reset() { state_ = TITLE; t_ = 0; score_ = 0; level_ = 1; lives_ = LIVES; fire_was_ = true; sounds = 0; }
  State state() const { return state_; }
  bool finished() const { return state_ == FINISHED; }
  uint32_t score() const { return score_; }
  int player_x() const { return px_ / 16; }

  // one 20 ms step
  void tick(bool left, bool right, bool fire) {
    t_++;
    rnd_ = rnd_ * 1103515245u + 12345u + (left ? 7 : 0) + (right ? 13 : 0);
    bool fire_edge = fire && !fire_was_;
    fire_was_ = fire;
    switch (state_) {
      case TITLE:
        if (fire_edge) { score_ = 0; lives_ = LIVES; level_ = 1; start_level_(); sounds |= SND_START; }
        break;
      case PLAYING: play_(left, right, fire); break;
      case DYING:
        move_alien_shots_(); move_ufo_();
        if (--timer_ <= 0) {
          if (lives_ > 0) { state_ = PLAYING; px_ = (W - 9) / 2 * 16; }
          else { state_ = CONTINUE; timer_ = 10 * 50; sounds |= SND_GAME_OVER; }
        }
        break;
      case LEVEL_CLEAR:
        if (--timer_ <= 0) { level_++; start_level_(); }
        break;
      case CONTINUE:
        if (fire_edge && timer_ < 9 * 50) { score_ = 0; lives_ = LIVES; start_level_(); sounds |= SND_START; }   // fire ignored for the first second
        else if (--timer_ <= 0) state_ = FINISHED;
        break;
      case WIN:
        if ((fire_edge && timer_ < 8 * 50) || --timer_ <= 0) state_ = FINISHED;   // fire ignored for the first 2 s
        break;
      case FINISHED: break;
    }
    if (score_ > hi_score) hi_score = score_;
  }

  void draw(Canvas &c) {
    c.clear();
    switch (state_) {
      case TITLE: draw_title_(c); return;
      case CONTINUE: draw_continue_(c); return;
      case WIN: draw_win_(c); return;
      case FINISHED: return;
      default: break;
    }
    // HUD
    char buf[24];
    snprintf(buf, sizeof buf, "SCORE %04u", (unsigned) (score_ % 100000));
    text(c, 1, HUD_Y, buf, WHITE);
    snprintf(buf, sizeof buf, "LV%d", level_);
    text(c, W - 1 - 6 * 3 + 1, HUD_Y, buf, WHITE);
    // UFO
    if (ufo_on_) sprite(c, ufo_x_ / 16, UFO_Y, UFO, 11, 5, RED);
    if (ufo_pts_timer_ > 0) { snprintf(buf, sizeof buf, "%d", ufo_pts_); text(c, ufo_pts_x_, UFO_Y - 1, buf, RED); }
    // aliens
    for (int r = 0; r < ROWS; r++)
      for (int k = 0; k < COLS; k++) {
        int x = ax_ + k * 14, y = ay_ + r * 10;
        if (alive_[r][k]) sprite(c, x, y, alien_rows_(r, frame_), 9, 7, alien_col_(r));
        else if (boom_[r][k] > 0) sprite(c, x, y, EXPL, 9, 7, WHITE);
      }
    // bunkers
    for (int b = 0; b < 3; b++)
      for (int y = 0; y < 8; y++)
        for (int x = 0; x < 20; x++)
          if (bunk_[b][y][x]) c.pixel(BUNK_X[b] + x, BUNK_Y + y, GREEN);
    // player
    if (state_ == DYING) { if ((timer_ / 5) & 1) sprite(c, px_ / 16, PY, SHIP_DEAD, 9, 5, GREEN); }
    else sprite(c, px_ / 16, PY, SHIP, 9, 5, GREEN);
    // shots
    if (shot_on_) c.rect(shot_x_, shot_y_ / 16, 1, 4, WHITE);
    for (auto &s : ashot_) if (s.on) {
      int y = s.y / 16;
      int wob = ((y / 2) & 1);
      c.pixel(s.x + wob, y, YELLOW); c.pixel(s.x + 1 - wob, y + 1, YELLOW); c.pixel(s.x + wob, y + 2, YELLOW);
    }
    // ground + lives
    c.rect(0, GROUND, W, 1, GREEN);
    for (int i = 0; i < lives_ - (state_ == DYING ? 0 : 1); i++) sprite(c, 2 + i * 12, GROUND + 3, SHIP, 9, 5, GREEN);
    if (state_ == LEVEL_CLEAR) {
      snprintf(buf, sizeof buf, "LEVEL %d", level_ + 1);
      text_c(c, 56, buf, YELLOW, 2);
    } else if (state_ == PLAYING && t_ - level_t0_ < 90) {
      snprintf(buf, sizeof buf, "LEVEL %d", level_);
      text_c(c, 72, buf, YELLOW, 1);
    }
  }

  // ---------- text (5x7 font, 6 px per letter, scale 1 or 2) ----------
  static void text(Canvas &c, int x, int y, const char *s, uint32_t col, int sc = 1) {
    for (; *s; s++, x += 6 * sc) {
      const uint8_t *g = glyph_(*s);
      for (int cx = 0; cx < 5; cx++)
        for (int cy = 0; cy < 7; cy++)
          if (g[cx] & (1 << cy)) c.rect(x + cx * sc, y + cy * sc, sc, sc, col);
    }
  }
  static void text_c(Canvas &c, int y, const char *s, uint32_t col, int sc = 1) {
    int w = (int) strlen(s) * 6 * sc - sc;
    text(c, (W - w) / 2, y, s, col, sc);
  }

  static const uint32_t WHITE = 0xFFFFFF, GREEN = 0x3CFF3C, RED = 0xFF3C3C, YELLOW = 0xFFFF00,
                        MAGENTA = 0xFF5AFF, CYAN = 0x00DCFF, LIME = 0x78FF5A, GREY = 0xA0A0A0;

 private:
  struct AShot { bool on; int x; int y; };   // y in 1/16 px
  // HUD_Y 4 (was 1): the pod window hides about the top 0.5-1 mm of the screen; UFO moved down to match (was 11)
  static const int PY = 108, GROUND = 117, BUNK_Y = 92, UFO_Y = 13, HUD_Y = 4;
  static constexpr int BUNK_X[3] = {14, 54, 94};

  State state_ = TITLE;
  uint32_t t_ = 0, level_t0_ = 0, score_ = 0, rnd_ = 12345;
  int level_ = 1, lives_ = LIVES, timer_ = 0;
  bool fire_was_ = true;
  bool alive_[ROWS][COLS];
  int boom_[ROWS][COLS];
  int ax_ = 0, ay_ = 0, adir_ = 1, frame_ = 0, step_timer_ = 0, march_ = 0, alive_n_ = 0;
  int px_ = 0;                // 1/16 px
  bool shot_on_ = false; int shot_x_ = 0, shot_y_ = 0;
  AShot ashot_[4];
  bool bunk_[3][8][20];
  bool ufo_on_ = false; int ufo_x_ = 0, ufo_dir_ = 1, ufo_timer_ = 0, ufo_pts_ = 0, ufo_pts_timer_ = 0, ufo_pts_x_ = 0;

  uint32_t rand_(uint32_t n) { rnd_ = rnd_ * 1664525u + 1013904223u; return (rnd_ >> 8) % n; }

  void start_level_() {
    state_ = PLAYING; level_t0_ = t_;
    for (int r = 0; r < ROWS; r++) for (int k = 0; k < COLS; k++) { alive_[r][k] = true; boom_[r][k] = 0; }
    alive_n_ = ROWS * COLS;
    ax_ = 8; ay_ = 20 + 4 * (level_ - 1); adir_ = 1; frame_ = 0; step_timer_ = 0; march_ = 0;
    px_ = (W - 9) / 2 * 16; shot_on_ = false;
    for (auto &s : ashot_) s.on = false;
    for (int b = 0; b < 3; b++)
      for (int y = 0; y < 8; y++)
        for (int x = 0; x < 20; x++) {
          bool v = true;
          if (y < 2 && (x < 2 - y || x > 17 + y)) v = false;       // rounded top corners
          if (y >= 5 && x >= 6 && x <= 13) v = false;              // arch underneath
          bunk_[b][y][x] = v;
        }
    ufo_on_ = false; ufo_timer_ = 50 * (12 + rand_(8)); ufo_pts_timer_ = 0;
  }

  int step_ms_() const {   // fewer aliens = faster; higher level = faster
    int ms = 60 + alive_n_ * 14;
    for (int i = 1; i < level_; i++) ms = ms * 4 / 5;
    return ms < 40 ? 40 : ms;
  }

  void play_(bool left, bool right, bool fire) {
    // player
    int sp = 20;   // 1.25 px per tick
    if (left && !right) px_ -= sp;
    if (right && !left) px_ += sp;
    if (px_ < 1 * 16) px_ = 16;
    if (px_ > (W - 10) * 16) px_ = (W - 10) * 16;
    if (fire && !shot_on_) { shot_on_ = true; shot_x_ = px_ / 16 + 4; shot_y_ = (PY - 4) * 16; sounds |= SND_SHOOT; }
    // player shot
    if (shot_on_) {
      for (int i = 0; i < 3 && shot_on_; i++) {   // 3 px per tick, one px at a time so it can't skip through
        shot_y_ -= 16;
        int y = shot_y_ / 16;
        if (y < 9) { shot_on_ = false; break; }
        if (bunker_hit_(shot_x_, y, true)) { shot_on_ = false; break; }
        if (ufo_on_ && y <= UFO_Y + 4 && y >= UFO_Y && shot_x_ >= ufo_x_ / 16 && shot_x_ < ufo_x_ / 16 + 11) {
          static const int pts[4] = {50, 100, 150, 300};
          ufo_pts_ = pts[rand_(4)]; score_ += ufo_pts_; ufo_pts_x_ = ufo_x_ / 16; ufo_pts_timer_ = 50;
          ufo_on_ = false; shot_on_ = false; sounds |= SND_UFO_HIT; break;
        }
        for (int r = ROWS - 1; r >= 0 && shot_on_; r--)
          for (int k = 0; k < COLS; k++) {
            if (!alive_[r][k]) continue;
            int x0 = ax_ + k * 14, y0 = ay_ + r * 10;
            if (shot_x_ >= x0 && shot_x_ < x0 + 9 && y >= y0 && y < y0 + 7) {
              alive_[r][k] = false; boom_[r][k] = 12; alive_n_--;
              score_ += r == 0 ? 30 : r < 3 ? 20 : 10;
              shot_on_ = false; sounds |= SND_ALIEN_HIT; break;
            }
          }
        // alien shots can be shot down
        for (auto &s : ashot_) if (shot_on_ && s.on && (shot_x_ == s.x || shot_x_ == s.x + 1) && y >= s.y / 16 && y <= s.y / 16 + 3) { s.on = false; shot_on_ = false; }
      }
    }
    for (int r = 0; r < ROWS; r++) for (int k = 0; k < COLS; k++) if (boom_[r][k] > 0) boom_[r][k]--;
    if (ufo_pts_timer_ > 0) ufo_pts_timer_--;
    if (alive_n_ == 0) {
      if (level_ >= LEVELS) { state_ = WIN; timer_ = 10 * 50; sounds |= SND_WIN; }
      else { state_ = LEVEL_CLEAR; timer_ = 100; sounds |= SND_LEVEL; }
      return;
    }
    // aliens march
    step_timer_ += TICK_MS;
    if (step_timer_ >= step_ms_()) {
      step_timer_ = 0;
      int minx = 999, maxx = -1, maxy = -1;
      for (int r = 0; r < ROWS; r++) for (int k = 0; k < COLS; k++) if (alive_[r][k]) {
        int x = ax_ + k * 14, y = ay_ + r * 10;
        if (x < minx) minx = x;
        if (x + 9 > maxx) maxx = x + 9;
        if (y + 7 > maxy) maxy = y + 7;
      }
      int dx = alive_n_ <= 3 ? 3 : 2;
      if ((adir_ > 0 && maxx + dx > W - 2) || (adir_ < 0 && minx - dx < 2)) { ay_ += 4; adir_ = -adir_; }
      else ax_ += adir_ * dx;
      frame_ ^= 1;
      sounds |= (SND_MARCH0 << march_); march_ = (march_ + 1) & 3;
      // aliens flatten the bunkers they walk through
      for (int r = 0; r < ROWS; r++) for (int k = 0; k < COLS; k++) if (alive_[r][k]) {
        int x0 = ax_ + k * 14, y0 = ay_ + r * 10;
        for (int y = y0; y < y0 + 7; y++) for (int x = x0; x < x0 + 9; x++) bunker_hit_(x, y, false, true);
      }
      if (maxy + 4 >= PY) { lives_ = 0; die_(); return; }   // they landed
    }
    // aliens fire: the bottom alien of a random column
    int max_shots = 1 + level_;
    int on = 0; for (auto &s : ashot_) on += s.on;
    if (on < max_shots && rand_(1000) < (unsigned) (18 + 10 * level_)) {
      int k = rand_(COLS);
      for (int r = ROWS - 1; r >= 0; r--) if (alive_[r][k]) {
        for (auto &s : ashot_) if (!s.on) { s.on = true; s.x = ax_ + k * 14 + 4; s.y = (ay_ + r * 10 + 7) * 16; break; }
        break;
      }
    }
    move_alien_shots_();
    move_ufo_();
  }

  void move_alien_shots_() {
    int sp = 16 + 4 * level_;   // 1.25 .. 1.75 px per tick
    for (auto &s : ashot_) if (s.on) {
      int y0 = s.y / 16;
      s.y += sp;
      for (int y = y0; y <= s.y / 16 + 2 && s.on; y++) {
        if (y + 2 >= GROUND) { s.on = false; break; }
        if (bunker_hit_(s.x, y + 2, true) || bunker_hit_(s.x + 1, y + 2, true)) { s.on = false; break; }
        int px = px_ / 16;
        if (state_ == PLAYING && y + 2 >= PY + 1 && y + 2 < PY + 5 && s.x + 1 >= px && s.x <= px + 8) { s.on = false; die_(); break; }
      }
    }
  }

  void move_ufo_() {
    if (ufo_on_) {
      ufo_x_ += ufo_dir_ * 12;
      if (ufo_x_ < -12 * 16 || ufo_x_ > (W + 1) * 16) ufo_on_ = false;
    } else if (state_ == PLAYING && --ufo_timer_ <= 0 && alive_n_ > 6) {
      ufo_on_ = true; ufo_dir_ = rand_(2) ? 1 : -1; ufo_x_ = ufo_dir_ > 0 ? -11 * 16 : W * 16;
      ufo_timer_ = 50 * (15 + rand_(10)); sounds |= SND_UFO;
    }
  }

  void die_() {
    if (state_ != PLAYING) return;
#ifdef LI_TEST_GOD
    if (lives_ > 0) return;
#endif
    lives_--; if (lives_ < 0) lives_ = 0;
    state_ = DYING; timer_ = 60; shot_on_ = false; sounds |= SND_PLAYER_DIE;
    for (auto &s : ashot_) s.on = false;
  }

  // is there bunker at (x, y)? if so knock a chunk out. quiet = just clear that pixel
  bool bunker_hit_(int x, int y, bool chunk, bool quiet = false) {
    if (y < BUNK_Y || y >= BUNK_Y + 8) return false;
    for (int b = 0; b < 3; b++) {
      int bx = x - BUNK_X[b], by = y - BUNK_Y;
      if (bx < 0 || bx >= 20) continue;
      if (!bunk_[b][by][bx]) return false;
      if (quiet) { bunk_[b][by][bx] = false; return true; }
      if (chunk)
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
          int xx = bx + dx, yy = by + dy;
          if (xx >= 0 && xx < 20 && yy >= 0 && yy < 8 && (dx == 0 || dy == 0 || rand_(2))) bunk_[b][yy][xx] = false;
        }
      return true;
    }
    return false;
  }

  void draw_title_(Canvas &c) {
    char buf[24];
    text_c(c, 6, "LAZY INVADERS", GREEN);
    sprite(c, 34, 24, BLOB[0], 9, 7, MAGENTA); text(c, 50, 24, "= 30", WHITE);
    sprite(c, 34, 36, ROBOT[0], 9, 7, CYAN);   text(c, 50, 36, "= 20", WHITE);
    sprite(c, 34, 48, STAR[0], 9, 7, LIME);    text(c, 50, 48, "= 10", WHITE);
    sprite(c, 33, 61, UFO, 11, 5, RED);        text(c, 50, 60, "= ???", WHITE);
    snprintf(buf, sizeof buf, "HI %04u", (unsigned) (hi_score % 100000));
    text_c(c, 76, buf, YELLOW);
    if ((t_ / 25) & 1) text_c(c, 90, "PRESS FIRE", WHITE);
    text_c(c, 106, "-/+ MOVE  MIC FIRE", GREY);
    text_c(c, 117, "HOLD - & + TO EXIT", GREY);
  }
  void draw_continue_(Canvas &c) {
    char buf[24];
    text_c(c, 20, "GAME OVER", RED, 2);
    text_c(c, 46, "CONTINUE?", WHITE);
    snprintf(buf, sizeof buf, "%d", (timer_ + 49) / 50);
    text_c(c, 60, buf, WHITE, 2);
    if ((t_ / 25) & 1) text_c(c, 84, "PRESS FIRE", YELLOW);
    snprintf(buf, sizeof buf, "SCORE %04u  LV%d", (unsigned) (score_ % 100000), level_);
    text_c(c, 108, buf, GREY);
  }
  void draw_win_(Canvas &c) {
    char buf[24];
    text_c(c, 14, "YOU WIN!", GREEN, 2);
    text_c(c, 40, "EARTH IS SAFE", WHITE);
    snprintf(buf, sizeof buf, "SCORE %04u", (unsigned) (score_ % 100000));
    text_c(c, 58, buf, YELLOW);
    snprintf(buf, sizeof buf, "HI %04u", (unsigned) (hi_score % 100000));
    text_c(c, 70, buf, YELLOW);
    snprintf(buf, sizeof buf, "BACK IN %d", (timer_ + 49) / 50);
    text_c(c, 96, buf, GREY);
  }

  static void sprite(Canvas &c, int x, int y, const char *const *rows, int w, int h, uint32_t col) {
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++)
        if (rows[j][i] == 'X') c.pixel(x + i, y + j, col);
  }
  static const char *const *alien_rows_(int r, int f) { return r == 0 ? BLOB[f] : r < 3 ? ROBOT[f] : STAR[f]; }
  static uint32_t alien_col_(int r) { return r == 0 ? MAGENTA : r < 3 ? CYAN : LIME; }

  static const uint8_t *glyph_(char ch) {
    static const char chars[] = " !&+-/0123456789:=?ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    static const uint8_t f[][5] = {
      {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x36,0x49,0x55,0x22,0x50},{0x08,0x08,0x3E,0x08,0x08},
      {0x08,0x08,0x08,0x08,0x08},{0x20,0x10,0x08,0x04,0x02},
      {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},
      {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
      {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},
      {0x00,0x36,0x36,0x00,0x00},{0x14,0x14,0x14,0x14,0x14},{0x02,0x01,0x51,0x09,0x06},
      {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x22,0x1C},
      {0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},
      {0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
      {0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},{0x7F,0x09,0x09,0x09,0x06},
      {0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},
      {0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},
      {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},
    };
    const char *p = strchr(chars, ch);
    return f[p && ch ? p - chars : 0];
  }

  // ---------- sprites (our own designs) ----------
  static constexpr const char *BLOB_A[7]  = {"..XXXXX..", ".XXXXXXX.", "XXX...XXX", "XX..X..XX", "XXX...XXX", ".XXXXXXX.", "X.X.X.X.X"};
  static constexpr const char *BLOB_B[7]  = {"..XXXXX..", ".XXXXXXX.", "XXX...XXX", "XXX.X.XXX", "XXX...XXX", ".XXXXXXX.", ".X.X.X.X."};
  static constexpr const char *ROBOT_A[7] = {"....X....", "..XXXXX..", ".X.....X.", ".X.X.X.X.", ".X.....X.", "..XXXXX..", ".X..X..X."};
  static constexpr const char *ROBOT_B[7] = {"....X....", "..XXXXX..", ".X.....X.", ".X.X.X.X.", ".X.....X.", "..XXXXX..", "X..X.X..X"};
  static constexpr const char *STAR_A[7]  = {"X...X...X", ".X.XXX.X.", "..XXXXX..", "XXX.X.XXX", "..XXXXX..", ".X.XXX.X.", "X...X...X"};
  static constexpr const char *STAR_B[7]  = {".X..X..X.", "..X.X.X..", ".XXXXXXX.", "XXX.X.XXX", ".XXXXXXX.", "..X.X.X..", ".X..X..X."};
  static constexpr const char *const *BLOB[2] = {BLOB_A, BLOB_B};
  static constexpr const char *const *ROBOT[2] = {ROBOT_A, ROBOT_B};
  static constexpr const char *const *STAR[2] = {STAR_A, STAR_B};
  static constexpr const char *SHIP[5] = {"....X....", "...XXX...", ".XXXXXXX.", "XXXXXXXXX", "XXXXXXXXX"};
  static constexpr const char *SHIP_DEAD[5] = {"X...X..X.", ".X.X..X..", "..XXX.X.X", ".XXXXXXX.", "XX.XXX.XX"};
  static constexpr const char *UFO[5] = {"...XXXXX...", ".XXXXXXXXX.", "XX.X.X.X.XX", "XXXXXXXXXXX", "..X.....X.."};
  static constexpr const char *EXPL[7] = {"X...X...X", ".X.X.X.X.", "..X...X..", "XX.....XX", "..X...X..", ".X.X.X.X.", "X...X...X"};
};

}  // namespace lazy_invaders_core
