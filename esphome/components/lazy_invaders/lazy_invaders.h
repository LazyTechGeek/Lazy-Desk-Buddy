#pragma once
#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/core/preferences.h"
#include "esphome/components/display/display.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#ifdef USE_LAZY_INVADERS_SOUND
#include "esphome/components/rtttl/rtttl.h"
#endif
#include "invaders_game.h"

namespace esphome {
namespace lazy_invaders {

// Easter egg: hold the left and right buttons together (combo_time, default 2 s) to start or leave the game.
class LazyInvaders : public Component {
 public:
  void set_display(display::Display *d) { display_ = d; }
  void set_buttons(binary_sensor::BinarySensor *l, binary_sensor::BinarySensor *f, binary_sensor::BinarySensor *r) {
    left_ = l; fire_ = f; right_ = r;
  }
  void set_combo_time(uint32_t ms) { combo_ms_ = ms; }
  void set_frame_time(uint32_t ms) { frame_ms_ = ms; }
#ifdef USE_LAZY_INVADERS_SOUND
  void set_sound(rtttl::Rtttl *s) { sound_ = s; }
#endif

  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::LATE; }

  bool is_active() const { return active_; }
  const ::lazy_invaders_core::Game &game() const { return game_; }
  void start();
  void stop();
  // call from the display lambda: if (id(invaders).is_active()) { id(invaders).draw(it); return; }
  void draw(display::Display &it);

  template<typename F> void add_on_start_callback(F &&cb) { this->start_cb_.add(std::forward<F>(cb)); }
  template<typename F> void add_on_end_callback(F &&cb) { this->end_cb_.add(std::forward<F>(cb)); }

 protected:
  void play_sounds_(uint32_t s);

  display::Display *display_{nullptr};
  binary_sensor::BinarySensor *left_{nullptr}, *fire_{nullptr}, *right_{nullptr};
#ifdef USE_LAZY_INVADERS_SOUND
  rtttl::Rtttl *sound_{nullptr};
#endif
  uint32_t combo_ms_{2000}, frame_ms_{40};
  uint32_t combo_start_{0}, last_tick_{0}, last_frame_{0}, acc_{0};
  bool combo_armed_{true}, active_{false}, hold_controls_{false};
  // a press that comes and goes while the screen is being redrawn is remembered here, so no tap is missed
  bool left_tap_{false}, right_tap_{false}, fire_tap_{false};
  // one tap moves the ship this many game ticks (4 ticks = 5 pixels)
  static const uint8_t TAP_TICKS = 4;
  uint8_t left_step_{0}, right_step_{0};
  ::lazy_invaders_core::Game game_;
  ESPPreferenceObject pref_;
  uint32_t saved_hi_{0};
  CallbackManager<void()> start_cb_, end_cb_;
};

class GameStartTrigger : public Trigger<> {
 public:
  explicit GameStartTrigger(LazyInvaders *p) { p->add_on_start_callback([this]() { this->trigger(); }); }
};
class GameEndTrigger : public Trigger<> {
 public:
  explicit GameEndTrigger(LazyInvaders *p) { p->add_on_end_callback([this]() { this->trigger(); }); }
};

template<typename... Ts> class IsActiveCondition : public Condition<Ts...>, public Parented<LazyInvaders> {
 public:
  bool check(Ts... x) override { return this->parent_->is_active(); }
};
template<typename... Ts> class StartAction : public Action<Ts...>, public Parented<LazyInvaders> {
 public:
  void play(Ts... x) override { this->parent_->start(); }
};
template<typename... Ts> class StopAction : public Action<Ts...>, public Parented<LazyInvaders> {
 public:
  void play(Ts... x) override { this->parent_->stop(); }
};

}  // namespace lazy_invaders
}  // namespace esphome
