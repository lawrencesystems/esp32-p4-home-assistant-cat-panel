#pragma once
// =============================================================================
//  COLOURS PAGE - pick a light, then give it a colour, a white or a brightness.
//
//  Shows what Home Assistant reports. While a finger is dragging, and for a
//  moment after, it shows the finger's choice instead, so the two do not fight.
//  It decides; colours.yaml makes the Home Assistant calls.
// =============================================================================
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include "house_panel.h"

class ColourPage {
 public:
  static constexpr int LIGHTS = 3, PRESETS = 10;
  static constexpr int FIELD_X = 292, FIELD_Y = 176, FIELD_W = 692, FIELD_H = 190, BAR_X = 292, BAR_W = 692;
  std::function<void(std::string, int, int, int)> on_rgb;
  std::function<void(std::string, int)> on_kelvin, on_brightness;
  std::function<void(std::string, bool)> on_power;

  void add_light(int k, const char *entity, lv_obj_t *tile, lv_obj_t *name, lv_obj_t *state, lv_obj_t *swatch) {
    this->l_[k].entity = entity;
    this->l_[k].tile = tile;
    this->l_[k].name = name;
    this->l_[k].state = state;
    this->l_[k].swatch = swatch;
  }
  void set_controls(lv_obj_t *title, lv_obj_t *hint, lv_obj_t *power, lv_obj_t *power_text, lv_obj_t *knob,
                    lv_obj_t *fill, lv_obj_t *percent, lv_obj_t *bar_name) {
    this->title_ = title;
    this->hint_ = hint;
    this->power_ = power;
    this->power_text_ = power_text;
    this->knob_ = knob;
    this->fill_ = fill;
    this->percent_ = percent;
    this->bar_name_ = bar_name;
    this->ready_ = true;
    this->draw_();
  }

  // ------------------------------------------------------------ from the house --
  void set_connected(bool v) {
    if (v == this->connected_)
      return;
    this->connected_ = v;
    if (!v)
      for (auto &l : this->l_)
        l.st = -1;
    this->draw_();
  }
  void set_state(int k, const std::string &s) {
    this->l_[k].st = s == "on" ? 1 : s == "off" ? 0 : -1;
    this->draw_();
  }
  void set_brightness(int k, const std::string &s) {  // 0-255, or nothing while the light is off
    char *end;
    const float v = strtof(s.c_str(), &end);
    if (end != s.c_str() && v > 0)
      this->l_[k].bri = std::max(1, (int) std::lround(v * 100 / 255));
    this->draw_();
  }
  void set_rgb(int k, const std::string &s) {  // "(255, 180, 90)", or nothing while the light is off
    int v[3], n = 0;
    for (const char *p = s.c_str(); *p && n < 3;) {
      if (*p >= '0' && *p <= '9') {
        char *end;
        v[n++] = strtol(p, &end, 10);
        p = end;
      } else {
        p++;
      }
    }
    if (n == 3)
      this->l_[k].rgb = rgb_(v[0], v[1], v[2]);
    this->draw_();
  }
  /// Once a second: when the finger's choice has had time to come back round, show the truth again.
  void poll() {
    if (this->holding_ && !this->dragging_ && lv_tick_elaps(this->touched_) > HOLD_MS) {
      this->holding_ = false;
      this->draw_();
    }
  }

  // ------------------------------------------------------------------- touch --
  void down() { lv_indev_get_point(lv_indev_active(), &this->down_); }
  /// True if the finger came up near where it went down: a tap, not a swipe.
  bool tapped() const {
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    return std::abs(p.x - this->down_.x) <= 25 && std::abs(p.y - this->down_.y) <= 25;
  }
  void select(int k) {
    if (!this->tapped())
      return;
    this->sel_ = k;
    this->holding_ = false;
    this->draw_();
  }
  void toggle_power() {
    if (this->tapped() && this->usable_())
      this->on_power(this->cur_().entity, this->cur_().st != 1);
  }
  void preset(int n) {
    if (!this->tapped() || !this->usable_())
      return;
    const Preset &p = PRESET[n];
    this->hold_();
    this->sent_rgb_ = 0xFFFFFFFF;  // a preset is always sent, even twice
    this->ui_rgb_ = p.rgb;
    if (p.kelvin)
      this->on_kelvin(this->cur_().entity, p.kelvin);
    else
      this->send_rgb_(true);
    this->draw_();
  }
  /// phase: 0 finger down, 1 moving, 2 up. The last position is always sent.
  void field(int phase) {
    if (!this->drag_(phase))
      return;
    const float x = clamp01_((this->p_.x - FIELD_X) / (float) (FIELD_W - 1));
    const float y = clamp01_((this->p_.y - FIELD_Y) / (float) (FIELD_H - 1));
    this->ui_rgb_ = from_hs_(x * 360, 1 - y);
    this->send_rgb_(phase == 2);
    this->draw_();
  }
  void brightness(int phase) {
    if (!this->drag_(phase))
      return;
    this->ui_bri_ = std::max(1, (int) std::lround(clamp01_((this->p_.x - BAR_X) / (float) BAR_W) * 100));
    if (this->due_(phase == 2) && this->ui_bri_ != this->sent_bri_) {
      this->sent_bri_ = this->ui_bri_;
      this->on_brightness(this->cur_().entity, this->ui_bri_);
    }
    this->draw_();
  }

 protected:
  struct Light {
    const char *entity{};
    lv_obj_t *tile{}, *name{}, *state{}, *swatch{};
    int st{-1}, bri{100};  // -1 no response, 0 off, 1 on
    uint32_t rgb{0xFFD9A0};
  };
  struct Preset {
    uint32_t rgb;
    int kelvin;
  };
  // Same order and colours as the circles in colours.yaml.
  static constexpr Preset PRESET[PRESETS] = {{0xFFB25E, 2200}, {0xFFD9A0, 2700}, {0xFFF0DA, 4000}, {0xE6F0FF, 6500},
                                             {0xFF1E10, 0},    {0xFF7A00, 0},    {0x14E03C, 0},    {0x1E50FF, 0},
                                             {0x9A2BFF, 0},    {0xFF3C96, 0}};
  static constexpr uint32_t HOLD_MS = 2000, SEND_MS = 250;

  Light l_[LIGHTS];
  lv_obj_t *title_{}, *hint_{}, *power_{}, *power_text_{}, *knob_{}, *fill_{}, *percent_{}, *bar_name_{};
  bool ready_{false}, connected_{false}, holding_{false}, dragging_{false};
  int sel_{1}, ui_bri_{100}, sent_bri_{-1};
  uint32_t ui_rgb_{0}, sent_rgb_{0xFFFFFFFF}, touched_{0}, sent_at_{0};
  lv_point_t down_{}, p_{};

  static uint32_t rgb_(int r, int g, int b) { return (uint32_t) ((r & 255) << 16 | (g & 255) << 8 | (b & 255)); }
  static float clamp01_(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
  static uint32_t from_hs_(float h, float s) {
    auto ch = [&](float n) {
      const float k = std::fmod(n + h / 60, 6.f);
      return (int) std::lround(255 * (1 - s * std::max(0.f, std::min({k, 4 - k, 1.f}))));
    };
    return rgb_(ch(5), ch(3), ch(1));
  }
  static void to_hs_(uint32_t c, float &h, float &s) {
    const float r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    const float hi = std::max({r, g, b}), d = hi - std::min({r, g, b});
    s = hi > 0 ? d / hi : 0;
    h = d == 0 ? 0 : hi == r ? 60 * std::fmod((g - b) / d + 6, 6.f) : hi == g ? 60 * ((b - r) / d + 2) : 60 * ((r - g) / d + 4);
  }
  Light &cur_() { return this->l_[this->sel_]; }
  bool usable_() const { return this->connected_ && this->l_[this->sel_].st >= 0; }
  void hold_() {
    if (!this->holding_) {
      this->ui_rgb_ = this->cur_().rgb;
      this->ui_bri_ = this->cur_().bri;
    }
    this->holding_ = true;
    this->touched_ = lv_tick_get();
  }
  bool drag_(int phase) {
    if (!this->usable_()) {
      this->dragging_ = false;
      return false;
    }
    if (phase == 0) {
      this->dragging_ = true;
      this->sent_rgb_ = 0xFFFFFFFF;
      this->sent_bri_ = -1;
      this->sent_at_ = 0;
    } else if (!this->dragging_) {
      return false;
    }
    if (phase == 2)
      this->dragging_ = false;
    lv_indev_get_point(lv_indev_active(), &this->p_);
    this->hold_();
    return true;
  }
  bool due_(bool last) {
    if (!last && this->sent_at_ != 0 && lv_tick_elaps(this->sent_at_) < SEND_MS)
      return false;
    this->sent_at_ = lv_tick_get();
    return true;
  }
  void send_rgb_(bool last) {
    const uint32_t c = this->ui_rgb_;
    if (!this->due_(last) || c == this->sent_rgb_)
      return;
    this->sent_rgb_ = c;
    this->on_rgb(this->cur_().entity, c >> 16 & 255, c >> 8 & 255, c & 255);
  }
  static void text_(lv_obj_t *o, const std::string &s) {
    if (s != lv_label_get_text(o))
      lv_label_set_text(o, s.c_str());
  }
  static void bg_(lv_obj_t *o, uint32_t c) { lv_obj_set_style_bg_color(o, lv_color_hex(c), 0); }
  static void ink_(lv_obj_t *o, uint32_t c) { lv_obj_set_style_text_color(o, lv_color_hex(c), 0); }

  void draw_() {
    if (!this->ready_)
      return;
    for (int k = 0; k < LIGHTS; k++) {
      Light &l = this->l_[k];
      const int st = this->connected_ ? l.st : -1;
      const bool sel = k == this->sel_, live = sel && this->holding_;
      bg_(l.tile, st < 0 ? 0x16393A : 0x1D4A4B);
      ink_(l.name, st < 0 ? 0x6F918D : 0xEAF6F3);
      ink_(l.state, st < 0 ? 0x5B7D79 : 0x8FC0B9);
      lv_obj_set_style_border_color(l.tile, lv_color_hex(sel ? 0xFFD56B : 0x0F2A2C), 0);
      text_(l.state, st < 0 ? "No response" : st == 0 ? "Off" : "On, " + std::to_string(live ? this->ui_bri_ : l.bri) + "%");
      bg_(l.swatch, st == 1 ? (live ? this->ui_rgb_ : l.rgb) : 0x2F6B6A);
    }
    const Light &l = this->cur_();
    const bool ok = this->usable_(), on = ok && l.st == 1;
    const uint32_t c = this->holding_ ? this->ui_rgb_ : l.rgb;
    const int bri = this->holding_ ? this->ui_bri_ : l.bri;
    text_(this->title_, lv_label_get_text(l.name));
    text_(this->hint_, !ok ? "No response" : on ? "Drag for any colour, or pick one below" : "Off. Pick a colour to turn it on");
    text_(this->power_text_, on ? "Turn off" : "Turn on");
    bg_(this->power_, !ok ? 0x24504F : on ? 0xFFD56B : 0xDCEFEB);
    ink_(this->power_text_, !ok ? 0x4F7371 : on ? 0x2E1C00 : 0x10292B);
    const bool show = ok && (on || this->holding_);
    lv_obj_set_hidden(this->knob_, !show);
    if (show) {
      float h, s;
      to_hs_(c, h, s);
      lv_obj_set_pos(this->knob_, FIELD_X + (int) (h / 360 * (FIELD_W - 1)) - 22, FIELD_Y + std::clamp((int) ((1 - s) * (FIELD_H - 1)), 14, FIELD_H - 14) - 22);
      bg_(this->knob_, c);
    }
    const int fill = show ? std::max(64, BAR_W * bri / 100) : 64;
    const bool inside = fill >= 230;  // room for the bar's name next to the percentage
    lv_obj_set_width(this->fill_, fill);
    lv_obj_set_x(this->bar_name_, inside ? 24 : fill + 20);
    ink_(this->bar_name_, inside ? 0x2E1C00 : 0x8FC0B9);
    bg_(this->fill_, show ? 0xFFD56B : 0x2F6B6A);
    ink_(this->percent_, show ? 0x2E1C00 : 0x8FC0B9);
    text_(this->percent_, show ? std::to_string(bri) + "%" : "--");
  }
};

inline ColourPage colours;
