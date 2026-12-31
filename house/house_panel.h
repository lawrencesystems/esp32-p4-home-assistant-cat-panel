#pragma once
// =============================================================================
//  HOUSE PANEL - what a touch means, what each tile shows, and the garage door.
//
//  This decides; it does not act. Home Assistant calls live in YAML only:
//    lights  house/tile.yaml  release() returns true -> toggle the entity
//    garage  house/ha.yaml    on_garage()            -> cover.open / close / stop
//
//  Touch zones are invisible objects at fixed home positions on top of everything,
//  so nothing the cat does can move or cover a control.
// =============================================================================
#include <cstdlib>
#include <functional>
#include <string>
#include "cat_engine.h"

class HousePanel {
 public:
  enum Garage { OPEN, CLOSE, STOP };
  std::function<void(Garage)> on_garage;

  // ------------------------------------------------------------------- setup --
  void add_tile(int i, lv_obj_t *tile, lv_obj_t *name, lv_obj_t *state, lv_obj_t *icon) {
    this->tiles_[i] = {tile, name, state, icon};
  }
  void set_header(lv_obj_t *page, lv_obj_t *clock, lv_obj_t *date, lv_obj_t *count) {
    this->page_ = page;
    this->clock_ = clock;
    this->date_ = date;
    this->count_ = count;
  }
  void set_garage(lv_obj_t *tile, lv_obj_t *title, lv_obj_t *state, lv_obj_t *house, lv_obj_t *door, lv_obj_t *eyes,
                  lv_obj_t *eye0, lv_obj_t *eye1, lv_obj_t *unknown, lv_obj_t *hint) {
    this->g_ = {tile, title, state, house, door, eyes, {eye0, eye1}, unknown, hint};
  }
  /// The occasional second pair of eyes in the garage.
  void set_guest(lv_obj_t *eyes, lv_obj_t *eye0, lv_obj_t *eye1) {
    this->guest_ = eyes;
    this->guest_eye_[0] = eye0;
    this->guest_eye_[1] = eye1;
  }
  void set_garage_button(int k, lv_obj_t *button, lv_obj_t *fill, lv_obj_t *label) {
    this->btn_[k] = {button, fill, label};
  }
  /// Everything is wired up: draw it once and start the one timer that moves things.
  void start() {
    this->started_ = true;
    for (int i = 0; i < TILES; i++)
      this->draw_tile_(i);
    this->draw_count_();
    this->draw_garage_();
    cat.ready();
    lv_display_add_event_cb(lv_display_get_default(), &HousePanel::on_render_, LV_EVENT_RENDER_START, this);
    lv_display_add_event_cb(lv_display_get_default(), &HousePanel::on_render_, LV_EVENT_RENDER_READY, this);
    this->last_tick_ = lv_tick_get();
    // 30 ms lands on every second 16 ms main loop pass, giving a steady ~31 steps a second
    lv_timer_create([](lv_timer_t *t) { static_cast<HousePanel *>(lv_timer_get_user_data(t))->tick_(); }, 30, this);
  }

  // ------------------------------------------------------------ from the house --
  void set_connected(bool v) {
    if (v == this->connected_)
      return;
    this->connected_ = v;
    if (!v) {  // forget everything: whatever we knew may be stale by the time we are back
      for (auto &t : this->tiles_)
        t.st = UNKNOWN;
      this->g_state_.clear();
      this->g_pos_ = -1;
    }
    this->redraw_();
  }
  void set_light(int i, const std::string &state) {
    const int before = this->lit_();
    this->tiles_[i].st = state == "on" ? ON : state == "off" ? OFF : UNKNOWN;
    if (!this->started_)
      return;
    this->draw_tile_(i);
    this->draw_count_();
    if (!this->connected_)
      return;
    if (before > 0 && this->lit_() == 0 && state == "off")
      cat.lights_out();
    else if (before == 0 && this->lit_() > 0)
      cat.lights_on();
  }
  void set_garage_state(const std::string &state) {
    if (state != this->g_state_) {
      this->hold_ = -1;  // the door changed under the finger: start over
      this->sent_ = 0;
    }
    const bool lifting = this->connected_ && this->g_state_ == "closed" && (state == "opening" || state == "open");
    this->g_state_ = state;
    this->redraw_garage_();
    if (lifting && this->started_)
      cat.garage_opened();
  }
  void set_garage_position(const std::string &v) {
    char *end;
    const float p = strtof(v.c_str(), &end);
    this->g_pos_ = end == v.c_str() || p < 0 || p > 100 ? -1 : (int) p;
    this->redraw_garage_();
  }
  void set_garage_features(const std::string &v) {
    this->can_stop_ = (strtol(v.c_str(), nullptr, 10) & 8) != 0;  // CoverEntityFeature.STOP
    this->redraw_garage_();
  }
  void set_clock(const std::string &time, const std::string &date) {
    if (!this->started_)
      return;
    // On the hour the cat may knock the last digit off. Not at start-up, when "--:--" becomes the time.
    const bool struck = this->time_.size() > 3 && this->time_[0] != '-' && time != this->time_ &&
                        time.size() > 3 && time.compare(time.size() - 3, 3, ":00") == 0;
    this->time_ = time;
    set_text_(this->date_, date);
    this->draw_clock_();
    if (struck)
      this->strike();
  }
  /// False during boot. ESPHome runs intervals while it waits for slow components such as Wi-Fi, before the
  /// widgets are wired up, so anything on a timer must check this before touching the screen.
  bool started() const { return this->started_; }
  void strike() {
    if (this->started_ && this->time_.size() > 3 && this->time_[0] != '-')
      cat.clock_struck(this->time_.back() - '0', this->digit_x_());
  }
  void show_guest() { this->guest_t_ = 0; }
  void set_screen_on(bool v) { this->screen_on_ = v; }

  // ------------------------------------------------------------------- touch --
  static constexpr int BACKGROUND = 100, COLOURS = 101;
  /// Finger down on a zone. On a messy screen this touch tidies and does nothing else.
  void press(int zone) {
    this->armed_ = -1;
    cat.touched();
    ESP_LOGD("touch", "press zone %d messy %d", zone, cat.messy());
    lv_indev_get_point(lv_indev_active(), &this->down_);
    this->pet_wait_ = -1;
    if (cat.hit(this->down_.x, this->down_.y)) {
      if (zone == BACKGROUND) {  // nothing under her: a touch is a stroke, and leaves any mess alone
        this->petting_ = true;
        cat.pet(true);
        return;
      }
      // Over a control, a tap is for the control and a half second hold is for the cat. What a tap means
      // (switch, or only tidy) is settled now, on the way down, like any other touch.
      this->pet_wait_ = 0;
      this->tidy_later_ = cat.messy();
      this->armed_ = zone;
      return;
    }
    if (cat.messy()) {
      cat.tidy_up();
      return;
    }
    this->armed_ = zone;
  }
  /// Finger moving. A drag that started on the cat is a swipe, not a stroke.
  void pressing() {
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    if (this->pet_wait_ >= 0 && !this->tidy_later_ &&
        (std::abs(p.x - this->down_.x) > SLOP || std::abs(p.y - this->down_.y) > SLOP))
      this->pet_wait_ = -1;
  }
  /// Finger up. True means: do what this zone is for. A swipe or a tidying touch returns false.
  bool release(int zone) {
    if (this->petting_) {
      this->petting_ = false;
      this->armed_ = -1;
      cat.pet(false);
      return false;
    }
    if (this->pet_wait_ >= 0) {
      this->pet_wait_ = -1;
      if (this->tidy_later_) {
        this->armed_ = -1;
        cat.tidy_up();
        return false;
      }
    }
    const bool ok = this->armed_ == zone;
    this->armed_ = -1;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    ESP_LOGD("touch", "release zone %d armed %d moved %d,%d", zone, ok, (int) (p.x - this->down_.x), (int) (p.y - this->down_.y));
    if (!ok || std::abs(p.x - this->down_.x) > SLOP || std::abs(p.y - this->down_.y) > SLOP)
      return false;
    if (zone == BACKGROUND) {
      cat.background_tapped();
      return false;
    }
    if (zone < TILES) {
      if (this->state_of_(zone) == UNKNOWN)
        return false;
      cat.tile_tapped(zone);
    }
    return true;
  }

  /// Garage buttons work on the first touch, however messy the screen is.
  void garage_press(int k) {
    cat.touched();
    if (cat.messy())
      cat.tidy_up();
    if (!this->garage_known_())
      return;
    if (this->moving_()) {
      if (this->can_stop_)
        this->send_(STOP);
    } else if (this->can_(k)) {
      this->hold_ = k;
      this->hold_t_ = 0;
      this->hold_px_ = -1;
    }
  }
  void garage_pressing(int k) {  // sliding off the button lets go
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    if (this->hold_ == k && (p.y < GB_Y - 20 || p.y > GB_Y + GB_H + 20 || p.x < GB_X[k] - 20 || p.x > GB_X[k] + GB_W + 20))
      this->garage_release();
  }
  void garage_release() {
    if (this->hold_ < 0)
      return;
    this->hold_ = -1;
    this->draw_garage_();
  }

  /// "31 steps/s, 28 frames/s, drawing 22%" since the last call.
  struct Stats {
    float steps, frames, busy, worst_ms;
  };
  Stats take_stats() {
    const uint32_t ms = std::max<uint32_t>(1, lv_tick_elaps(this->stat_t0_));
    Stats s{this->steps_ * 1000.f / ms, this->frames_ * 1000.f / ms, this->busy_us_ / 10.f / ms, (float) this->worst_};
    this->stat_t0_ = lv_tick_get();
    this->steps_ = this->frames_ = this->busy_us_ = this->worst_ = 0;
    return s;
  }

 protected:
  enum LightState : uint8_t { UNKNOWN, OFF, ON };
  struct Tile {
    lv_obj_t *obj{}, *name{}, *state{}, *icon{};
    LightState st{UNKNOWN};
  };
  struct GarageObjs {
    lv_obj_t *tile{}, *title{}, *state{}, *house{}, *door{}, *eyes{}, *eye[2]{}, *unknown{}, *hint{};
  };
  struct Button {
    lv_obj_t *obj{}, *fill{}, *label{};
  };
  static constexpr int SLOP = 25;  // px a tap may wander; LVGL calls it a swipe at 50
  static constexpr int GB_X[2] = {792, 894}, GB_Y = 488, GB_W = 94, GB_H = 72, DOOR_H = 152;

  Tile tiles_[TILES];
  GarageObjs g_;
  Button btn_[2];
  lv_obj_t *page_{}, *clock_{}, *date_{}, *count_{};
  lv_obj_t *guest_{}, *guest_eye_[2]{};
  std::string time_;
  bool digit_away_{false}, petting_{false}, tidy_later_{false}, guest_here_{false}, guest_blink_{false};
  float pet_wait_{-1}, guest_t_{60};
  bool started_{false}, connected_{false}, screen_on_{true}, can_stop_{false}, blink_{false};
  std::string g_state_;
  int g_pos_{-1}, armed_{-1}, hold_{-1}, hold_px_{-1};
  float hold_t_{0}, sent_{0};
  lv_point_t down_{};
  uint32_t last_tick_{0}, stat_t0_{0}, steps_{0}, frames_{0}, busy_us_{0}, worst_{0}, render_t0_{0};

  static void set_text_(lv_obj_t *label, const std::string &s) {
    if (s != lv_label_get_text(label))
      lv_label_set_text(label, s.c_str());
  }
  static void bg_(lv_obj_t *o, uint32_t c) { lv_obj_set_style_bg_color(o, lv_color_hex(c), 0); }
  static void ink_(lv_obj_t *o, uint32_t c) { lv_obj_set_style_text_color(o, lv_color_hex(c), 0); }
  static void tint_(lv_obj_t *o, uint32_t c) {
    lv_obj_set_style_image_recolor(o, lv_color_hex(c), 0);
    lv_obj_set_style_image_recolor_opa(o, LV_OPA_COVER, 0);
  }

  // ------------------------------------------------------------------- tiles --
  LightState state_of_(int i) const { return this->connected_ ? this->tiles_[i].st : UNKNOWN; }
  void draw_tile_(int i) {
    Tile &t = this->tiles_[i];
    const LightState st = this->state_of_(i);
    static constexpr uint32_t LOOK[3][4] = {
        // tile, name, state, icon
        {0x16393A, 0x6F918D, 0x5B7D79, 0x3F6462},  // no response
        {0x1D4A4B, 0xEAF6F3, 0x8FC0B9, 0x7DB5AE},  // off
        {0xFFD56B, 0x2E1C00, 0x6B4700, 0x7A4300},  // on
    };
    bg_(t.obj, LOOK[st][0]);
    ink_(t.name, LOOK[st][1]);
    ink_(t.state, LOOK[st][2]);
    tint_(t.icon, LOOK[st][3]);
    set_text_(t.state, st == ON ? "On" : st == OFF ? "Off" : "No response");
    cat.set_tile_on(i, st == ON);
  }
  int lit_() const {
    int n = 0;
    for (auto &t : this->tiles_)
      n += t.st == ON;
    return n;
  }
  /// While the cat has the last digit, the label shows the rest and the digit is a picture of its own.
  void draw_clock_() {
    const std::string &t = this->time_;
    if (t.size() > 3 && t[0] != '-')
      cat.set_digit(t.back() - '0', this->digit_x_());
    this->digit_away_ = cat.digit_away();
    set_text_(this->clock_, this->digit_away_ ? t.substr(0, t.size() - 1) : t);
  }
  int digit_x_() const {
    lv_point_t size;
    const std::string rest = this->time_.substr(0, this->time_.size() - 1);
    lv_text_get_size(&size, rest.c_str(), lv_obj_get_style_text_font(this->clock_, LV_PART_MAIN), 0, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    return 22 + size.x;
  }
  void draw_count_() {
    int on = 0, known = 0;
    for (int i = 0; i < TILES; i++) {
      on += this->state_of_(i) == ON;
      known += this->state_of_(i) != UNKNOWN;
    }
    set_text_(this->count_, known == 0  ? "Home Assistant is not responding"
                            : on == 0   ? "All lights off"
                            : on == 1   ? "1 light on"
                                        : std::to_string(on) + " lights on");
  }
  void redraw_() {
    if (!this->started_)
      return;
    for (int i = 0; i < TILES; i++)
      this->draw_tile_(i);
    this->draw_count_();
    this->redraw_garage_();
  }

  // ------------------------------------------------------------------ garage --
  bool moving_() const { return this->g_state_ == "opening" || this->g_state_ == "closing"; }
  bool garage_known_() const {
    return this->connected_ && (this->moving_() || this->g_state_ == "open" || this->g_state_ == "closed");
  }
  int position_() const { return this->g_pos_ >= 0 ? this->g_pos_ : this->g_state_ == "closed" ? 0 : 100; }
  /// Is there anywhere for the door to go? Open needs "not fully open", Close needs "not closed".
  bool can_(int k) const {
    return k == OPEN ? this->g_state_ == "closed" || this->position_() < 100 : this->g_state_ != "closed";
  }
  void send_(Garage cmd) {
    this->sent_ = 3;
    if (this->on_garage)
      this->on_garage(cmd);
    this->draw_garage_();
  }
  void redraw_garage_() {
    if (!this->garage_known_())
      this->hold_ = -1;
    if (this->started_)
      this->draw_garage_();
  }
  void draw_garage_() {
    const bool known = this->garage_known_(), moving = known && this->moving_();
    const bool warm = known && this->g_state_ != "closed";
    bg_(this->g_.tile, !known ? 0x16393A : warm ? 0xFF7F5C : 0x1D4A4B);
    ink_(this->g_.title, !known ? 0x6F918D : warm ? 0x3A0F04 : 0xEAF6F3);
    ink_(this->g_.state, !known ? 0x5B7D79 : warm ? 0x5E1C0A : 0x8FC0B9);
    ink_(this->g_.hint, warm ? 0x5E1C0A : 0xB5D8D2);
    tint_(this->g_.house, !known ? 0x24504F : warm ? 0xC94F2F : 0x2F6B6A);
    std::string text = "No response";
    if (known) {
      text = this->g_state_;
      text[0] = (char) (text[0] - 32);
      if (this->g_state_ == "open" && this->position_() > 0 && this->position_() < 100)
        text += " " + std::to_string(this->position_()) + "%";
    }
    set_text_(this->g_.state, text);
    set_text_(this->g_.hint, !known                          ? ""
                             : moving && this->can_stop_     ? "Tap to stop"
                             : moving                        ? "Door is moving"
                             : this->hold_ >= 0              ? "Keep holding"
                             : this->sent_ > 0               ? "Sent"
                                                             : "Hold for one second");
    const int pos = this->position_();
    cat.set_garage(warm, moving);
    lv_obj_set_hidden(this->g_.door, !known);
    lv_obj_set_hidden(this->g_.unknown, known);
    lv_obj_set_hidden(this->g_.eyes, !known || pos <= 45);
    lv_obj_set_hidden(this->guest_, !known || pos <= 45 || !this->guest_here_);
    lv_obj_set_y(this->g_.door, -(pos * (DOOR_H - 12) + 50) / 100);
    for (int k = 0; k < 2; k++) {
      const bool can = known && (moving ? this->can_stop_ : this->can_(k));
      bg_(this->btn_[k].obj, !known ? 0x24504F : warm ? (can ? 0x3A0F04 : 0xC86043) : (can ? 0xDCEFEB : 0x527878));
      ink_(this->btn_[k].label, !known ? 0x4F7371 : warm ? (can ? 0xFFE3D9 : 0xD7856D) : (can ? 0x10292B : 0x406263));
      set_text_(this->btn_[k].label, moving ? "Stop" : k == OPEN ? "Open" : "Close");
    }
    this->draw_hold_();
  }
  void draw_hold_() {
    for (int k = 0; k < 2; k++) {
      const bool held = this->hold_ == k;
      lv_obj_set_hidden(this->btn_[k].fill, !held);
      if (held)
        lv_obj_set_width(this->btn_[k].fill, std::max(4, (int) (GB_W * std::min(1.f, this->hold_t_))));
    }
  }

  // -------------------------------------------------------------------- tick --
  void tick_() {
    const uint32_t gap = lv_tick_elaps(this->last_tick_);
    this->last_tick_ = lv_tick_get();
    this->steps_++;
    this->worst_ = std::max(this->worst_, gap);
    const float dt = std::min(.06f, gap / 1000.f);  // a stall must not fling the cat, or finish a hold early
    const bool visible = this->screen_on_ && lv_screen_active() == this->page_;
    cat.set_active(visible);
    if (!visible) {
      if (this->hold_ >= 0)
        this->garage_release();
      return;
    }
    if (this->pet_wait_ >= 0 && (this->pet_wait_ += dt) > .5f) {
      this->pet_wait_ = -1;
      if (this->armed_ >= 0) {
        this->armed_ = -1;
        this->petting_ = true;
        cat.pet(true);
      }
    }
    if (cat.digit_away() != this->digit_away_)
      this->draw_clock_();
    if ((this->guest_t_ -= dt) <= 0) {  // sometimes there are two of them in there
      this->guest_here_ = !this->guest_here_;
      this->guest_t_ = this->guest_here_ ? 8 + esphome::random_float() * 12 : 60 + esphome::random_float() * 240;
      this->draw_garage_();
    }
    const bool wink = this->last_tick_ % 2300 < 130;
    if (wink != this->guest_blink_) {
      this->guest_blink_ = wink;
      for (auto *eye : this->guest_eye_) {
        lv_obj_set_height(eye, wink ? 2 : 12);
        lv_obj_set_y(eye, wink ? 5 : 0);
      }
    }
    if (this->hold_ >= 0) {
      const bool first = this->hold_t_ == 0;
      this->hold_t_ += dt;
      if (this->hold_t_ >= 1) {
        const auto cmd = (Garage) this->hold_;
        this->hold_ = -1;
        this->send_(cmd);
      } else if (first) {
        this->draw_garage_();
      } else {
        this->draw_hold_();
      }
    }
    if (this->sent_ > 0 && (this->sent_ -= dt) <= 0)
      this->draw_garage_();
    const bool blink = this->last_tick_ % 3400 < 140;
    if (blink != this->blink_) {
      this->blink_ = blink;
      for (auto *eye : this->g_.eye) {
        lv_obj_set_height(eye, blink ? 2 : 16);
        lv_obj_set_y(eye, blink ? 7 : 0);
      }
    }
    cat.tick(dt);
  }
  static void on_render_(lv_event_t *e) {
    auto *self = static_cast<HousePanel *>(lv_event_get_user_data(e));
    if (lv_event_get_code(e) == LV_EVENT_RENDER_START) {
      self->render_t0_ = esphome::micros();
    } else {
      self->busy_us_ += esphome::micros() - self->render_t0_;
      self->frames_++;
    }
  }
};

inline HousePanel house;
