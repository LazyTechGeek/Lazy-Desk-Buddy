#include "lazy_invaders.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"

namespace esphome {
namespace lazy_invaders {

static const char *const TAG = "lazy_invaders";

namespace {
// draws the game onto the ESPHome display
class DisplayCanvas : public ::lazy_invaders_core::Canvas {
 public:
  explicit DisplayCanvas(display::Display &it) : it_(it) {}
  void clear() override { it_.fill(Color::BLACK); }
  void rect(int x, int y, int w, int h, uint32_t rgb) override {
    Color c((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
    if (w == 1 && h == 1) it_.draw_pixel_at(x, y, c);
    else it_.filled_rectangle(x, y, w, h, c);
  }
 protected:
  display::Display &it_;
};
}  // namespace

void LazyInvaders::setup() {
  this->pref_ = global_preferences->make_preference<uint32_t>(0x4C5A5931UL);   // "LZY1"
  if (!this->pref_.load(&this->saved_hi_)) this->saved_hi_ = 0;
  this->game_.hi_score = this->saved_hi_;
  if (this->left_ != nullptr) this->left_->add_on_state_callback([this](bool s) { if (s) { this->left_tap_ = true; this->left_step_ = TAP_TICKS; } });
  if (this->right_ != nullptr) this->right_->add_on_state_callback([this](bool s) { if (s) { this->right_tap_ = true; this->right_step_ = TAP_TICKS; } });
  if (this->fire_ != nullptr) this->fire_->add_on_state_callback([this](bool s) { if (s) this->fire_tap_ = true; });
}

void LazyInvaders::dump_config() {
  ESP_LOGCONFIG(TAG, "Lazy Invaders: hold left + right for %u ms to play", (unsigned) this->combo_ms_);
}

void LazyInvaders::start() {
  if (this->active_) return;
  this->active_ = true;
  this->hold_controls_ = true;           // ignore the buttons until they've been let go
  this->game_.reset();
  this->game_.hi_score = this->saved_hi_;
  this->last_tick_ = millis();
  this->acc_ = 0;
  ESP_LOGI(TAG, "Game started");
  this->start_cb_.call();
  if (this->display_ != nullptr) this->display_->update();
}

void LazyInvaders::stop() {
  if (!this->active_) return;
  this->active_ = false;
#ifdef USE_LAZY_INVADERS_SOUND
  if (this->sound_ != nullptr && this->sound_->is_playing()) this->sound_->stop();
#endif
  if (this->game_.hi_score > this->saved_hi_) {
    this->saved_hi_ = this->game_.hi_score;
    this->pref_.save(&this->saved_hi_);
  }
  ESP_LOGI(TAG, "Game ended");
  this->end_cb_.call();
  if (this->display_ != nullptr) this->display_->update();
}

void LazyInvaders::loop() {
  const uint32_t now = millis();
  bool l = this->left_ != nullptr && this->left_->state;
  bool r = this->right_ != nullptr && this->right_->state;
  bool f = this->fire_ != nullptr && this->fire_->state;
  // a press that came and went since the last loop still counts as pressed (no tap is ever missed)
  if (this->active_) {
    l = l || this->left_tap_;
    r = r || this->right_tap_;
    f = f || this->fire_tap_;
  }
  if (!this->active_ || this->hold_controls_) {
    this->left_tap_ = this->right_tap_ = this->fire_tap_ = false;
    this->left_step_ = this->right_step_ = 0;
  }

  // the secret: both outer buttons held for combo_ms_ starts or stops the game
  if (l && r) {
    if (this->combo_start_ == 0) this->combo_start_ = now;
    if (this->combo_armed_ && now - this->combo_start_ >= this->combo_ms_) {
      this->combo_armed_ = false;
      if (this->active_) this->stop(); else this->start();
      return;
    }
  } else {
    this->combo_start_ = 0;
    if (!l && !r) this->combo_armed_ = true;
  }
  if (!this->active_) return;

  if (this->hold_controls_) {
    if (!l && !r && !f) this->hold_controls_ = false;
    l = r = f = false;
  }

  this->acc_ += now - this->last_tick_;
  this->last_tick_ = now;
  if (this->acc_ > 200) this->acc_ = 200;   // don't try to catch up after a long stall
  uint32_t sounds = 0;
  while (this->acc_ >= (uint32_t) ::lazy_invaders_core::Game::TICK_MS) {
    this->acc_ -= ::lazy_invaders_core::Game::TICK_MS;
    // one tap = one step sideways (TAP_TICKS game ticks), holding keeps it moving
    bool tl = l || this->left_step_ > 0, tr = r || this->right_step_ > 0;
    if (tl && tr && !(l && r)) { if (this->left_step_ > 0 && !l) tl = false; else tr = false; }
    this->game_.tick(tl, tr, f);
    if (this->left_step_ > 0) this->left_step_--;
    if (this->right_step_ > 0) this->right_step_--;
    // the taps have now been used: from here only a button still held counts
    this->left_tap_ = this->right_tap_ = this->fire_tap_ = false;
    l = this->left_ != nullptr && this->left_->state;
    r = this->right_ != nullptr && this->right_->state;
    f = this->fire_ != nullptr && this->fire_->state;
    sounds |= this->game_.sounds;
    this->game_.sounds = 0;
  }
  if (sounds) this->play_sounds_(sounds);
  if (this->game_.finished()) { this->stop(); return; }

  if (this->display_ != nullptr && now - this->last_frame_ >= this->frame_ms_) {
    this->last_frame_ = now;
    this->display_->update();
  }
}

void LazyInvaders::draw(display::Display &it) {
  DisplayCanvas c(it);
  this->game_.draw(c);
}

void LazyInvaders::play_sounds_(uint32_t s) {
#ifdef USE_LAZY_INVADERS_SOUND
  if (this->sound_ == nullptr) return;
  using namespace ::lazy_invaders_core;
  // one sound at a time: the most important one wins. RTTTL: name:d=duration,o=octave,b=tempo:notes
  const char *tune = nullptr;
  bool interrupt = true;
  if (s & SND_WIN) tune = "win:d=16,o=5,b=180:c,e,g,c6,8p,g,c6,4e6";
  else if (s & SND_GAME_OVER) tune = "over:d=8,o=4,b=140:g,f#,f,4e";
  else if (s & SND_PLAYER_DIE) tune = "die:d=32,o=5,b=200:c6,b,a#,a,g#,g,f#,f,e,d#,d,c#,8c";
  else if (s & SND_LEVEL) tune = "lvl:d=16,o=5,b=200:c,e,g,8c6";
  else if (s & SND_START) tune = "go:d=16,o=5,b=220:g,c6,e6";
  else if (s & SND_UFO_HIT) tune = "uh:d=32,o=6,b=300:c7,g6,c7,g6,c7";
  else if (s & SND_ALIEN_HIT) tune = "ah:d=32,o=5,b=400:a,e,c";
  else if (s & SND_UFO) tune = "ufo:d=32,o=6,b=280:c,e,c,e,c,e";
  else if (s & SND_SHOOT) tune = "pew:d=32,o=6,b=500:a,e,c";
  else {
    interrupt = false;   // the march beat never cuts off anything else
    if (s & SND_MARCH0) tune = "m:d=32,o=3,b=600:c";
    else if (s & SND_MARCH1) tune = "m:d=32,o=2,b=600:a#";
    else if (s & SND_MARCH2) tune = "m:d=32,o=2,b=600:g#";
    else if (s & SND_MARCH3) tune = "m:d=32,o=2,b=600:g";
  }
  if (tune == nullptr) return;
  if (!interrupt && this->sound_->is_playing()) return;
  if (this->sound_->is_playing()) this->sound_->stop();
  this->sound_->play(tune);
#endif
}

}  // namespace lazy_invaders
}  // namespace esphome
