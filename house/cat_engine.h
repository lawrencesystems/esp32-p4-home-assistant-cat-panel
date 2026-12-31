#pragma once
// =============================================================================
//  CAT ENGINE - everything the cat, the yarn, the paw and the loose icons do.
//
//  RULE: this file never talks to Home Assistant and has no way to. It is handed
//  LVGL objects and told about taps; house_panel.h decides what a tap means.
//
//  Behaviours are ports of the generator functions in the kit's prototype.html,
//  written as C++20 coroutines:  co_yield 0  = "wait for the next frame",
//  co_await other()  = "run this behaviour to its end first".
//  All times are seconds, all distances pixels, all speeds pixels per second.
// =============================================================================
#include <cmath>
#include <coroutine>
#include <cstring>
#include <initializer_list>
#include <vector>
#include "esphome/components/image/image.h"
#include "esphome/components/lvgl/lvgl_proxy.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

enum class Pose : uint8_t { WALK, RUN, SIT, LOOK, GROOM, BAT, CROUCH, JUMP, CLIMB, STRETCH, SLEEP, PEEK, PAW, YARN, PURR, YAWN, COUNT };

// ---- layout shared with house_panel.h (home positions; touch always uses these)
static constexpr int SCR_W = 1024, SCR_H = 600, TILES = 9;
static constexpr int TILE_W = 238, TILE_H = 148, TILE_X0 = 20, TILE_Y0 = 104, TILE_PX = 252, TILE_PY = 162;
static constexpr int FLOOR_Y = 596;
static constexpr int SHELF[4] = {104, 266, 428, FLOOR_Y};
static constexpr int ICON_BOX = 78;  // icon images are 78x78 with a 66 px glyph in the middle

class CatEngine {
 public:
  // ------------------------------------------------------------------- setup --
  void load_pose(Pose p, int fps, int ax, int ay, std::initializer_list<esphome::image::Image *> frames) {
    Sprite &s = this->sprites_[(int) p];
    s.fps = fps;
    s.ax = ax;
    s.ay = ay;
    s.n = 0;
    for (auto *f : frames)
      s.right[s.n++] = f->get_lv_image_dsc();
    s.w = s.right[0]->header.w;
  }
  void set_stage(lv_obj_t *clip0, lv_obj_t *clip1, lv_obj_t *clip2, lv_obj_t *front, lv_obj_t *cat_img,
                 lv_obj_t *paw_img, lv_obj_t *yarn_img, lv_obj_t *yarn_line, lv_obj_t *z0, lv_obj_t *z1, lv_obj_t *z2) {
    this->clip_[0] = clip0;
    this->clip_[1] = clip1;
    this->clip_[2] = clip2;
    this->front_ = front;
    this->cat_img_.obj = cat_img;
    this->paw_img_.obj = paw_img;
    this->yarn_img_.obj = yarn_img;
    this->yarn_line_ = yarn_line;
    this->z_[0] = z0;
    this->z_[1] = z1;
    this->z_[2] = z2;
  }
  /// Hearts for petting, eyes for the dark, and the clock digit she can knock off (pictures of 0-9).
  void set_extras(lv_obj_t *h0, lv_obj_t *h1, lv_obj_t *h2, lv_obj_t *eye0, lv_obj_t *eye1, lv_obj_t *digit,
                  std::initializer_list<esphome::image::Image *> digits) {
    this->heart_[0].obj = h0;
    this->heart_[1].obj = h1;
    this->heart_[2].obj = h2;
    this->eye_[0].obj = eye0;
    this->eye_[1].obj = eye1;
    this->digit_img_.obj = digit;
    lv_obj_set_hidden(eye0, true);
    lv_obj_set_hidden(eye1, true);
    int n = 0;
    for (auto *d : digits)
      this->digits_[n++] = d->get_lv_image_dsc();
    lv_image_set_pivot(digit, 24, 30);
  }
  void add_tile(int i, lv_obj_t *tile, lv_obj_t *icon, lv_obj_t *loose_layer, esphome::image::Image *loose_off,
                esphome::image::Image *loose_on) {
    Tile &t = this->tiles_[i];
    t.col = i % 3;
    t.row = i / 3;
    t.x = TILE_X0 + t.col * TILE_PX;
    t.y = TILE_Y0 + t.row * TILE_PY;
    t.obj = tile;
    t.icon = icon;
    t.src[0] = loose_off->get_lv_image_dsc();
    t.src[1] = loose_on->get_lv_image_dsc();
    t.ic.hx = t.ic.x = t.x + 50;
    t.ic.hy = t.ic.y = t.y + TILE_H - 44;
    t.loose.obj = lv_image_create(loose_layer);
    lv_obj_set_clickable(t.loose.obj, false);
    lv_obj_set_hidden(t.loose.obj, true);
    lv_image_set_src(t.loose.obj, t.src[0]);
    t.loose.src = t.src[0];
    lv_image_set_pivot(t.loose.obj, ICON_BOX / 2, ICON_BOX / 2);
    lv_image_set_pivot(t.icon, ICON_BOX / 2, ICON_BOX / 2);
  }
  void ready() { this->ready_ = true; }

  // ---------------------------------------------------------------- settings --
  void set_enabled(bool v) {
    if (v == this->enabled_)
      return;
    this->enabled_ = v;
    this->restart_();
  }
  void set_idle_seconds(float s) { this->idle_s_ = s; }
  void set_quiet(bool v) { this->quiet_ = v; }
  /// False while the screen is asleep or another page is showing: nothing moves, nothing is redrawn.
  void set_active(bool v) {
    if (v == this->active_)
      return;
    this->active_ = v;
    this->restart_();
  }
  bool is_active() const { return this->active_ && this->enabled_ && this->ready_; }
  void set_tile_on(int i, bool on) { this->tiles_[i].on = on; }

  // ------------------------------------------------------- news from the house --
  /// The last light just went out: she yawns, curls up, and only her eyes show.
  void lights_out() {
    this->house_dark_ = true;
    if (this->is_active())
      this->start_(this->lights_out_());
  }
  void lights_on() {
    this->house_dark_ = false;
    if (this->is_active() && this->dark_)
      this->start_(this->good_morning_());
  }
  /// Kept up to date by the panel; only ever used to decide where to look.
  void set_garage(bool open, bool moving) {
    this->garage_open_ = open;
    this->garage_moving_ = moving;
  }
  /// A closed door started to open: run over and look.
  void garage_opened() {
    if (this->is_active())
      this->start_(this->look_garage_());
  }
  /// Top of the hour. x is where the clock's last digit starts.
  void clock_struck(int digit, int x) {
    this->set_digit(digit, x);
    if (this->is_active() && !this->quiet_ && !this->dark_ && !this->petting_)
      this->start_(this->knock_clock_());
  }
  void set_digit(int digit, int x) {
    this->digit_n_ = digit;
    this->digit_.hx = x + 14;
    this->digit_.hy = 58;
  }
  bool digit_away() const { return this->digit_.st != HOME; }

  // ------------------------------------------------------------------- touch --
  /// Is this point on the cat, and is she in a mood to be petted? Not while leaping, bolting or hiding.
  bool hit(int x, int y) const {
    const Cat &c = this->cat_;
    if (!this->is_active() || !c.on || c.behind >= 0 || c.y != SHELF[c.row])
      return false;
    switch (c.pose) {
      case Pose::WALK: case Pose::SIT: case Pose::LOOK: case Pose::GROOM: case Pose::SLEEP:
      case Pose::STRETCH: case Pose::PURR: case Pose::YAWN:
        break;
      default:
        return false;
    }
    const Sprite &s = this->sprites_[(int) c.pose];
    const float left = c.x - (c.dir < 0 ? s.w - s.ax : s.ax), top = c.y - s.ay;
    return x > left + 8 && x < left + s.w - 8 && y > top + 4 && y < c.y + 4;
  }
  /// Finger on (or off) the cat. She purrs for as long as it stays, and a little longer.
  void pet(bool held) {
    this->pet_held_ = held;
    this->pet_t_ = 0;
    if (held && this->is_active() && this->cat_.on && !this->petting_)
      this->start_(this->pet_());
  }
  /// An icon is away, a tile is shifted, or yarn is out. Things already on their way home do not count.
  bool messy() const {
    if (this->yarn_.on && !this->yarn_.out)
      return true;
    for (auto &t : this->tiles_)
      if (t.ic.st == FLY || t.ic.st == DOWN || t.shifted)
        return true;
    return false;
  }
  /// Any touch at all: the wait for the cat starts over.
  void touched() { this->idle_t_ = 0; }
  /// First touch on a messy screen.
  void tidy_up() {
    this->tidy_();
    this->reset_pose_();
    if (this->is_active())
      this->start_(this->after_scare_(7));
  }
  /// A light was switched on a tidy screen. The caller has already done the switching.
  void tile_tapped(int i) {
    Tile &t = this->tiles_[i];
    t.hop = 1;
    if (!this->is_active() || this->quiet_ || this->dark_)
      return;
    if (this->cat_.on && this->cat_.row == t.row && this->cat_.y == t.y && std::fabs(this->cat_.x - perch_x_(t)) < 3) {
      this->start_(this->startled_());
    } else {
      this->reset_pose_();
      this->start_(this->react_(i, this->flip_++ % 2));
    }
  }
  /// A touch on empty space on a tidy screen.
  void background_tapped() {
    if (!this->is_active() || this->quiet_ || this->dark_ || !this->cat_.on)
      return;
    this->reset_pose_();
    this->start_(this->after_scare_(6));
  }
  /// Run one behaviour now (see show_ for the names). For testing and showing off.
  void play(const std::string &what, int i) {
    if (!this->is_active() || i < 0 || i >= TILES)
      return;
    this->reset_pose_();
    this->start_(this->show_(what, i));
  }

  // -------------------------------------------------------------------- tick --
  void tick(float dt) {
    if (!this->ready_ || !this->mirror_next_())
      return;
    this->dt_ = dt;
    if (this->is_active()) {
      this->time_ += dt;
      this->cat_.ft += dt;
      if (this->stack_.empty())
        this->start_(this->from_idle_());
      this->run_script_();
      this->step_yarn_();
    }
    for (auto &t : this->tiles_)
      this->step_tile_(t);
    this->step_digit_();
    this->sync_();
  }

  // for tests and diagnostics
  float cat_x() const { return this->cat_.x; }
  float cat_y() const { return this->cat_.y; }
  bool cat_visible() const { return this->cat_.on; }
  int cat_pose() const { return (int) this->cat_.pose; }
  bool cat_dark() const { return this->dark_; }

 protected:
  static constexpr const char *TAG = "cat";

  // --------------------------------------------------------- coroutine plumbing
  struct Task {
    struct promise_type {
      Task get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
      std::suspend_always initial_suspend() noexcept { return {}; }
      std::suspend_always final_suspend() noexcept { return {}; }
      std::suspend_always yield_value(int) { return {}; }
      void return_void() {}
      void unhandled_exception() {}
    };
    std::coroutine_handle<promise_type> h;
    // co_await task: hand the child to the engine's stack and suspend; it resumes us when the child is done.
    bool await_ready() const { return false; }
    void await_suspend(std::coroutine_handle<>) const { current_->stack_.push_back(this->h); }
    void await_resume() const {}
  };
  static inline CatEngine *current_ = nullptr;
  std::vector<std::coroutine_handle<Task::promise_type>> stack_;

  void cancel_() {
    this->dark_ = this->petting_ = false;
    while (!this->stack_.empty()) {
      auto h = this->stack_.back();
      this->stack_.pop_back();
      h.destroy();
    }
  }
  void start_(Task t) {
    this->cancel_();
    this->stack_.reserve(8);
    this->stack_.push_back(t.h);
  }
  void run_script_() {
    current_ = this;
    while (!this->stack_.empty()) {
      auto top = this->stack_.back();
      size_t depth = this->stack_.size();
      top.resume();
      if (top.done()) {
        this->stack_.pop_back();
        top.destroy();
      } else if (this->stack_.size() == depth) {
        return;  // yielded until the next frame
      }
    }
  }

  // --------------------------------------------------------------------- state
  enum IconState : uint8_t { HOME, FLY, DOWN, BACK, HOPPING };
  struct Sprite {
    const lv_image_dsc_t *right[10]{};
    lv_image_dsc_t left[10]{};
    uint8_t n{0}, fps{1};
    int16_t ax{0}, ay{0}, w{0};
    bool mirrored{false};
  };
  struct Icon {
    IconState st{HOME};
    float x{0}, y{0}, hx{0}, hy{0}, a{0}, vx{0}, vy{0}, va{0}, gy{0}, ra{0}, t{0}, sx{0}, sy{0}, sa{0};
  };
  struct Placed {  // what LVGL was last told, so unchanged objects are never touched
    lv_obj_t *obj{nullptr}, *parent{nullptr};
    const void *src{nullptr};
    int x{-9999}, y{-9999}, rot{0};
    bool shown{false};
  };
  struct Tile {
    int col{0}, row{0}, x{0}, y{0};
    lv_obj_t *obj{nullptr}, *icon{nullptr};
    const lv_image_dsc_t *src[2]{};
    bool on{false}, icon_shown{true}, shifted{false};  // shifted: from the first paw of a climb until tidied
    float tx{0}, dx{0}, dy{0}, dip{0}, hop{0}, wob{0};
    int px{0}, py{0}, icon_dy{0}, icon_rot{0};
    Icon ic;
    Placed loose;
  };
  struct Cat {
    bool on{false};
    float x{-90}, y{266}, ft{0};
    int dir{1}, row{1}, behind{-1};
    Pose pose{Pose::SIT};
  };
  struct Yarn {
    bool on{false}, out{false};
    float x{0}, vx{0};
    int n{0};
    float trail[13]{};
  };

  Sprite sprites_[(int) Pose::COUNT];
  Tile tiles_[TILES];
  Cat cat_;
  Yarn yarn_;
  int paw_tile_{-1};
  float paw_t_{0};
  lv_obj_t *clip_[3]{}, *front_{nullptr}, *yarn_line_{nullptr}, *z_[3]{};
  Placed cat_img_, paw_img_, yarn_img_, z_pos_[3];
  lv_point_precise_t line_pts_[14]{};
  int line_key_{-1};
  bool ready_{false}, enabled_{true}, active_{false}, quiet_{false};
  float idle_s_{60}, idle_t_{0}, dt_{0}, time_{0};
  bool house_dark_{false}, dark_{false}, eyes_open_{false}, garage_open_{false}, garage_moving_{false};
  bool pet_held_{false}, petting_{false}, dark_drawn_{false};
  float pet_t_{0};
  Placed heart_[3], eye_[2], digit_img_;
  const lv_image_dsc_t *digits_[10]{};
  Icon digit_;
  int digit_n_{0}, digit_leg_{0}, eye_h_{16};
  int flip_{0}, mirror_pose_{0}, last_act_{-1};

  static constexpr float PI = 3.14159265f;
  static float rnd_(float a, float b) { return a + esphome::random_float() * (b - a); }
  static int pick_(int n) { return (int) (esphome::random_uint32() % (uint32_t) n); }
  static float lerp_(float a, float b, float t) { return a + (b - a) * t; }
  static float perch_x_(const Tile &t) { return t.x + TILE_W - 62; }
  void pose_(Pose p) {
    if (this->cat_.pose != p) {
      this->cat_.pose = p;
      this->cat_.ft = 0;
    }
  }

  // ---------------------------------------------------------------- behaviours
  Task wait_(float s, Pose p) {
    this->pose_(p);
    for (float t = 0; t < s; t += this->dt_)
      co_yield 0;
  }
  Task pause_(float s) {
    for (float t = 0; t < s; t += this->dt_)
      co_yield 0;
  }
  Task go_(float x, float speed = 95, Pose p = Pose::WALK) {
    Cat &c = this->cat_;
    c.dir = x < c.x ? -1 : 1;
    this->pose_(p);
    while (std::fabs(x - c.x) > speed * this->dt_ + .5f) {
      c.x += c.dir * speed * this->dt_;
      co_yield 0;
    }
    c.x = x;
  }
  Task leap_(float x, int row, float d = .5f, float windup = .4f) {
    Cat &c = this->cat_;
    const float x0 = c.x, y0 = c.y, y1 = SHELF[row];
    if (std::fabs(x - x0) > 2)
      c.dir = x < x0 ? -1 : 1;
    co_await this->wait_(windup, Pose::CROUCH);
    const float hgt = y1 < y0 ? 46 : 34;
    for (float t = 0; t < d; t += this->dt_) {
      const float k = t / d;
      c.x = lerp_(x0, x, k);
      c.y = lerp_(y0, y1, k) - std::sin(k * PI) * hgt;
      this->pose_(Pose::JUMP);
      c.ft = k < .5f ? 0 : .34f;
      co_yield 0;
    }
    c.x = x;
    c.y = y1;
    c.row = row;
    for (auto &t : this->tiles_)
      if (t.row == row && x > t.x - 7 && x < t.x + TILE_W + 7)
        t.dip = 1;
    co_await this->wait_(.15f, Pose::CROUCH);
  }
  Task to_row_(int row) {
    Cat &c = this->cat_;
    while (c.row != row) {
      if (c.x > 715)
        co_await this->go_(690);
      else if (c.x < 60)
        co_await this->go_(80);
      const int next = c.row + (row > c.row ? 1 : -1);
      const float x = std::min(720.f, std::max(40.f, c.x + c.dir * rnd_(20, 60)));
      co_await this->leap_(x, next);
    }
  }
  Task enter_() {
    Cat &c = this->cat_;
    const int row = pick_(4);
    const bool right = (row == 0 || row == 3) && pick_(2);
    c.on = true;
    c.row = row;
    c.y = SHELF[row];
    c.behind = -1;
    c.x = right ? SCR_W + 90 : -90;
    const float to = right ? rnd_(560, 700) : rnd_(90, 300);
    co_await this->go_(to);
  }
  Task duck_() {
    Cat &c = this->cat_;
    const float y = c.y;
    for (float t = 0; t < .18f; t += this->dt_) {
      c.y = y + t / .18f * 110;
      co_yield 0;
    }
    c.on = false;
    c.behind = -1;
  }
  Task bolt_() {
    Cat &c = this->cat_;
    if (!c.on)
      co_return;
    if (c.behind >= 0 || c.pose == Pose::PEEK) {
      co_await this->duck_();
      co_return;
    }
    const bool right = (c.row == 0 || c.row == 3) && c.x > SCR_W / 2;
    c.y = SHELF[c.row];
    co_await this->go_(right ? SCR_W + 110 : -110, 1150, Pose::RUN);
    c.on = false;
  }
  Task knock_(int i) {
    Tile &t = this->tiles_[i];
    Cat &c = this->cat_;
    if (t.ic.st != HOME)
      co_return;
    co_await this->to_row_(t.row + 1);
    co_await this->go_(t.ic.hx + 74);
    c.dir = -1;
    co_await this->wait_(.7f, Pose::CROUCH);
    for (int k = 0; k < 2; k++) {
      this->pose_(Pose::BAT);
      c.ft = 0;
      co_await this->pause_(.2f);
      if (k == 0) {
        t.wob = 1;
      } else {
        Icon &ic = t.ic;
        ic.st = FLY;
        ic.vx = -rnd_(30, 90) * (t.col ? 1.f : -.3f);
        ic.vy = -170;
        ic.va = -rnd_(5, 8);
        ic.gy = (t.row == 0 && pick_(2) ? SHELF[2] : FLOOR_Y) - 24;
      }
      co_await this->pause_(.3f);
    }
    co_await this->wait_(1.6f, Pose::LOOK);
  }
  Task climb_(int i) {
    Tile &t = this->tiles_[i];
    Cat &c = this->cat_;
    co_await this->to_row_(t.row + 1);
    co_await this->go_(perch_x_(t));
    co_await this->wait_(.5f, Pose::CROUCH);
    this->pose_(Pose::CLIMB);
    t.shifted = true;
    while (c.y > t.y + 34) {
      c.y -= 82 * this->dt_;
      t.tx = std::sin(c.y / 9) * 3;
      co_yield 0;
    }
    t.tx = pick_(2) ? 9 : -9;
    c.row = t.row;
    const float y1 = c.y;
    this->pose_(Pose::JUMP);
    for (float s = 0; s < .25f; s += this->dt_) {
      c.y = lerp_(y1, t.y, s / .25f);
      co_yield 0;
    }
    c.y = t.y;
    t.dip = 1;
    co_await this->wait_(.9f, Pose::STRETCH);
    co_await this->wait_(2, Pose::SIT);
  }
  Task play_yarn_() {
    Cat &c = this->cat_;
    Yarn &y = this->yarn_;
    co_await this->to_row_(3);
    const bool left = c.x < SCR_W / 2;
    y = Yarn{};
    y.on = true;
    y.x = left ? SCR_W + 30 : -30;
    y.vx = left ? -430 : 430;
    co_await this->wait_(1.5f, Pose::LOOK);
    for (int k = 0; k < 4; k++) {
      const int s = y.x > c.x ? 1 : -1;
      const float stalk = std::min(960.f, std::max(60.f, y.x - s * 118));
      co_await this->go_(stalk, 190);
      c.dir = s;
      co_await this->wait_(.6f, Pose::CROUCH);
      co_await this->go_(y.x - s * 52, 460, Pose::RUN);
      c.dir = s;
      this->pose_(Pose::BAT);
      co_await this->pause_(.18f);
      const int wall = y.x < 150 ? 1 : y.x > 870 ? -1 : s;
      y.vx = wall * rnd_(330, 520);
      co_await this->pause_(.45f);
    }
    co_await this->wait_(2, Pose::SIT);
  }
  Task nap_() {
    co_await this->to_row_(0);
    const float x = esphome::random_float() < .4f ? 890 : rnd_(560, 660);  // garage roof or top shelf
    co_await this->go_(x);
    co_await this->wait_(1, Pose::STRETCH);
    do {
      co_await this->wait_(9, Pose::SLEEP);
    } while (this->quiet_ && !this->garage_open_);
    co_await this->wait_(1.1f, Pose::STRETCH);
  }
  Task perch_(int i) {
    Tile &t = this->tiles_[i];
    Cat &c = this->cat_;
    c.on = true;
    c.behind = c.row = t.row;
    c.x = perch_x_(t);
    c.dir = 1;
    c.y = t.y + 100;
    this->pose_(Pose::SIT);
    for (float s = 0; s < .32f; s += this->dt_) {
      const float k = s / .32f;
      c.y = t.y + 100 * (1 - k) * (1 - k) - std::sin(k * PI) * 16;
      co_yield 0;
    }
    c.y = t.y;
    c.behind = -1;
    t.dip = 1;
    co_await this->wait_(3.5f, Pose::SIT);
    co_await this->wait_(2.4f, Pose::GROOM);
    co_await this->wait_(4, Pose::SIT);
  }
  Task swipe_(int i) {
    Tile &t = this->tiles_[i];
    Cat &c = this->cat_;
    c.on = true;
    c.behind = c.row = t.row;
    c.x = t.x + 122;
    c.dir = 1;
    this->pose_(Pose::PEEK);
    for (float s = 0; s < .22f; s += this->dt_) {
      c.y = t.y + 70 * (1 - s / .22f) + 6;
      co_yield 0;
    }
    c.y = t.y + 6;
    co_await this->pause_(.45f);
    for (int k = 0; k < 2; k++) {
      this->paw_tile_ = i;
      this->paw_t_ = 0;
      bool hit = false;
      while (this->paw_t_ < .43f) {
        this->paw_t_ += this->dt_;
        if (!hit && this->paw_t_ > .24f) {
          hit = true;
          t.wob = 1;
        }
        co_yield 0;
      }
      this->paw_tile_ = -1;
      co_await this->pause_(.22f);
    }
    co_await this->pause_(.9f);
    co_await this->duck_();
  }
  /// Whatever she was doing, end up standing on a shelf (or gone, if she was hiding behind a tile).
  Task land_() {
    Cat &c = this->cat_;
    this->paw_tile_ = -1;
    if (c.on && (c.behind >= 0 || c.pose == Pose::PEEK))
      co_await this->duck_();
    if (c.on)
      c.y = SHELF[c.row];
  }
  /// Flat out, rattling every icon she passes.
  Task zip_(float x) {
    Cat &c = this->cat_;
    c.dir = x < c.x ? -1 : 1;
    this->pose_(Pose::RUN);
    while (std::fabs(x - c.x) > 1000 * this->dt_ + .5f) {
      c.x += c.dir * 1000 * this->dt_;
      for (auto &t : this->tiles_)
        if (t.row == c.row - 1 && t.ic.st == HOME && std::fabs(t.ic.hx - c.x) < 30)
          t.wob = 1;
      co_yield 0;
    }
    c.x = x;
  }
  Task zoomies_() {
    Cat &c = this->cat_;
    co_await this->land_();
    if (c.on) {
      co_await this->wait_(.5f, Pose::CROUCH);
      const bool right = (c.row == 0 || c.row == 3) && c.x > SCR_W / 2;
      const float out = right ? SCR_W + 110 : -110;
      co_await this->zip_(out);
      co_await this->pause_(.25f);
    }
    c.on = true;
    c.row = 0;               // across the top ...
    c.y = SHELF[0];
    c.x = -110;
    co_await this->zip_(SCR_W + 110);
    co_await this->pause_(.25f);
    c.row = 1;               // ... in on the second shelf, down a level, straight back out ...
    c.y = SHELF[1];
    c.x = -110;
    co_await this->zip_(640);
    co_await this->leap_(560, 2, .25f, 0);
    co_await this->zip_(-110);
    co_await this->pause_(.35f);
    c.row = 3;               // ... and a skid to a halt on the floor
    c.y = SHELF[3];
    c.x = -110;
    co_await this->zip_(480);
    co_await this->wait_(.3f, Pose::CROUCH);
    co_await this->wait_(1.4f, Pose::LOOK);
    co_await this->wait_(2.6f, Pose::GROOM);  // nothing happened
  }
  /// On the floor just left of the garage, facing it, clear of its buttons.
  Task to_garage_(bool hurry) {
    Cat &c = this->cat_;
    co_await this->land_();
    if (!c.on) {
      c.on = true;
      c.row = 3;
      c.y = SHELF[3];
      c.x = -90;
    }
    co_await this->to_row_(3);
    if (hurry)
      co_await this->go_(700, 520, Pose::RUN);
    else
      co_await this->go_(700);
    c.dir = 1;
  }
  Task look_garage_() {
    co_await this->to_garage_(true);
    this->pose_(Pose::LOOK);
    for (float t = 0; t < 4 || (this->garage_moving_ && t < 40); t += this->dt_)
      co_yield 0;
    co_await this->wait_(1, Pose::CROUCH);
    co_await this->wait_(3, Pose::SIT);
    co_await this->carry_on_();
  }
  /// Quiet hours with the garage still open: sit by it and stare until somebody notices.
  Task stare_() {
    co_await this->to_garage_(false);
    while (this->quiet_ && this->garage_open_) {
      const float a = rnd_(4, 9);
      co_await this->wait_(a, Pose::SIT);
      co_await this->wait_(2.8f, Pose::LOOK);
      if (pick_(3) == 0) {
        this->pose_(Pose::BAT);
        co_await this->pause_(.5f);
      }
    }
    co_await this->wait_(1.1f, Pose::STRETCH);
  }
  Task lights_out_() {
    Cat &c = this->cat_;
    co_await this->land_();
    if (!c.on) {
      c.on = true;
      c.row = 0;
      c.y = SHELF[0];
      c.x = -90;
    }
    for (;;) {
      if (this->quiet_ && this->garage_open_)
        co_await this->stare_();
      co_await this->to_row_(0);
      co_await this->go_(600);
      c.dir = 1;
      co_await this->wait_(1.6f, Pose::YAWN);
      co_await this->wait_(2.5f, Pose::SLEEP);
      this->dark_ = true;
      // All night in quiet hours. By day just a couple of minutes, or she would never play in daylight.
      for (float t = 0; (this->quiet_ && !this->garage_open_) || (!this->quiet_ && t < 150);) {
        this->eyes_open_ = !this->eyes_open_;
        const float s = this->eyes_open_ ? rnd_(3, 6) : rnd_(4, 10);
        co_await this->pause_(s);
        t += s;
      }
      this->dark_ = this->eyes_open_ = false;
      if (!this->quiet_)
        break;
    }
    this->house_dark_ = false;
    co_await this->wait_(1.1f, Pose::STRETCH);
    co_await this->wander_();
  }
  Task good_morning_() {
    co_await this->wait_(1.2f, Pose::YAWN);
    co_await this->wait_(1.2f, Pose::STRETCH);
    co_await this->wait_(1.5f, Pose::LOOK);
    co_await this->wander_();
  }
  Task pet_() {
    this->petting_ = true;
    const bool asleep = this->cat_.pose == Pose::SLEEP;
    this->pose_(asleep ? Pose::SLEEP : Pose::PURR);
    for (this->pet_t_ = 0; this->pet_held_ || this->pet_t_ < 2.5f; this->pet_t_ += this->dt_)
      co_yield 0;
    this->petting_ = false;
    if (asleep) {
      co_await this->wait_(6, Pose::SLEEP);
      if (!this->house_dark_)
        co_await this->wait_(1.1f, Pose::STRETCH);
    } else if (!this->quiet_ && !this->house_dark_ && pick_(4) == 0) {
      co_await this->zoomies_();  // cats
    } else {
      co_await this->wait_(2, Pose::SIT);
    }
    co_await this->carry_on_();
  }
  /// After an interruption: back to bed if the house is dark, otherwise back to mischief.
  Task carry_on_() {
    if (this->house_dark_)
      co_await this->lights_out_();
    else
      co_await this->wander_();
  }
  Task knock_clock_() {
    Cat &c = this->cat_;
    co_await this->land_();
    if (!c.on) {
      c.on = true;
      c.row = 0;
      c.y = SHELF[0];
      c.x = SCR_W + 90;
    }
    co_await this->to_row_(0);
    co_await this->go_(this->digit_.hx + 74);
    c.dir = -1;
    co_await this->wait_(.7f, Pose::CROUCH);
    for (int k = 0; k < 2; k++) {
      this->pose_(Pose::BAT);
      c.ft = 0;
      co_await this->pause_(.2f);
      if (k == 1 && this->digit_.st == HOME) {
        Icon &d = this->digit_;
        d.st = FLY;
        d.x = d.hx;
        d.y = d.hy;
        d.a = 0;
        d.vx = 25;
        d.vy = -150;
        d.va = 6;
        d.gy = FLOOR_Y - 20;
      }
      co_await this->pause_(.3f);
    }
    co_await this->wait_(2.2f, Pose::LOOK);
    co_await this->wander_();
  }
  Task wander_() {
    enum { YARN, KNOCK, CLIMB, NAP, GROOM, STROLL, ZOOM };
    static constexpr uint8_t BAG[8] = {YARN, KNOCK, KNOCK, CLIMB, NAP, GROOM, STROLL, ZOOM};
    for (;;) {
      if (!this->cat_.on)
        co_await this->enter_();
      if (this->quiet_) {
        if (this->garage_open_)
          co_await this->stare_();
        else
          co_await this->nap_();
        this->last_act_ = NAP;
        continue;
      }
      int act;
      do {
        act = BAG[pick_(8)];
      } while (act == this->last_act_ || (act == YARN && this->yarn_.on));
      this->last_act_ = act;
      int home[TILES], n = 0;
      for (int i = 0; i < TILES; i++)
        if (this->tiles_[i].ic.st == HOME)
          home[n++] = i;
      if (act == YARN) {
        co_await this->play_yarn_();
      } else if (act == KNOCK && n > 4) {  // never more than five icons down
        const int i = home[pick_(n)];
        co_await this->knock_(i);
      } else if (act == CLIMB) {
        const int i = pick_(TILES);
        co_await this->climb_(i);
      } else if (act == ZOOM) {
        co_await this->zoomies_();
      } else if (act == NAP) {
        co_await this->nap_();
      } else if (act == GROOM) {
        co_await this->wait_(3, Pose::GROOM);
      } else {
        const float x = rnd_(80, 680);
        co_await this->go_(x);
        co_await this->wait_(1.5f, Pose::LOOK);
      }
      const float rest = rnd_(.6f, 1.6f);
      co_await this->wait_(rest, Pose::SIT);
    }
  }
  // ---- scripts: what the engine is currently up to
  Task from_idle_() {
    // compared every step, so a new setting or a touch counts at once
    for (this->idle_t_ = 0; this->idle_t_ < this->idle_s_; this->idle_t_ += this->dt_)
      co_yield 0;
    co_await this->wander_();
  }
  Task after_scare_(float calm) {
    co_await this->bolt_();
    co_await this->pause_(calm);
    co_await this->carry_on_();
  }
  Task startled_() {
    co_await this->wait_(.35f, Pose::CROUCH);
    co_await this->wait_(6, Pose::SIT);
    co_await this->wander_();
  }
  Task react_(int i, bool swipe) {
    co_await this->bolt_();
    co_await this->pause_(.12f);
    if (swipe) {
      co_await this->swipe_(i);
      co_await this->pause_(5);
    } else {
      co_await this->perch_(i);
    }
    co_await this->wander_();
  }
  Task show_(std::string what, int i) {
    if (what == "perch" || what == "swipe") {
      co_await this->bolt_();
      if (what == "perch")
        co_await this->perch_(i);
      else
        co_await this->swipe_(i);
    } else if (what == "zoomies") {
      co_await this->zoomies_();
    } else if (what == "garage") {
      co_await this->look_garage_();
    } else if (what == "clock") {
      co_await this->knock_clock_();
    } else if (what == "lights_out") {
      co_await this->lights_out_();
    } else {
      if (!this->cat_.on)
        co_await this->enter_();
      if (what == "knock")
        co_await this->knock_(i);
      else if (what == "climb")
        co_await this->climb_(i);
      else if (what == "yarn")
        co_await this->play_yarn_();
      else if (what == "nap")
        co_await this->nap_();
    }
    co_await this->wander_();
  }

  // ------------------------------------------------------------------ tidying
  void reset_pose_() {
    this->paw_tile_ = -1;
    Cat &c = this->cat_;
    if (c.on && c.behind < 0 && c.pose != Pose::CLIMB)
      c.y = SHELF[c.row];
  }
  void tidy_() {
    for (auto &t : this->tiles_) {
      t.tx = 0;
      t.shifted = false;
      Icon &ic = t.ic;
      if (ic.st == FLY || ic.st == DOWN) {
        ic.st = BACK;
        ic.t = 0;
        ic.sx = ic.x;
        ic.sy = ic.y;
        ic.sa = ic.a;
      }
    }
    Icon &d = this->digit_;
    if (d.st != HOME && d.st != BACK) {
      d.st = BACK;
      d.t = 0;
      d.sx = d.x;
      d.sy = d.y;
      d.sa = d.a;
    }
    if (this->yarn_.on) {
      this->yarn_.vx = this->yarn_.x < SCR_W / 2 ? -1300 : 1300;
      this->yarn_.out = true;
    }
  }
  /// Back to a clean screen with no cat, at once.
  void restart_() {
    this->cancel_();
    this->cat_.on = false;
    this->cat_.behind = -1;
    this->paw_tile_ = -1;
    this->yarn_ = Yarn{};
    this->digit_.st = HOME;
    for (auto &t : this->tiles_) {
      t.tx = t.dx = t.dip = t.hop = t.wob = 0;
      t.shifted = false;
      t.ic.st = HOME;
      t.ic.x = t.ic.hx;
      t.ic.y = t.ic.hy;
      t.ic.a = 0;
    }
    if (this->ready_)
      this->sync_();
  }

  // ------------------------------------------------------------------ physics
  void step_tile_(Tile &t) {
    const float dt = this->dt_;
    t.dx += (t.tx - t.dx) * std::min(1.f, dt * 12);
    t.dip = std::max(0.f, t.dip - dt * 3);
    t.dy = std::sin(t.dip * PI) * 5;
    t.hop = std::max(0.f, t.hop - dt * 4);
    t.wob = std::max(0.f, t.wob - dt * 1.8f);
    if (step_icon_(t.ic, dt))
      t.dip = .5f;
  }
  /// Falling, lying about, flying home. True on the step it arrives.
  static bool step_icon_(Icon &c, float dt) {
    if (c.st == FLY) {
      c.vy += 900 * dt;
      c.x = std::max(34.f, std::min(730.f, c.x + c.vx * dt));
      c.y += c.vy * dt;
      c.a += c.va * dt;
      if (c.y > c.gy) {
        c.y = c.gy;
        if (c.vy > 140) {
          c.vy *= -.38f;
          c.vx *= .6f;
          c.va *= .5f;
        } else {
          c.st = DOWN;
          c.ra = std::round((c.a - PI / 2) / PI) * PI + PI / 2;  // settle lying on a side
        }
      }
    } else if (c.st == DOWN) {
      c.a += (c.ra - c.a) * std::min(1.f, dt * 14);
    } else if (c.st == BACK) {
      c.t = std::min(1.f, c.t + dt / .45f);
      const float k = 1 - std::pow(1 - c.t, 3.f);
      c.x = lerp_(c.sx, c.hx, k);
      c.y = lerp_(c.sy, c.hy, k) - std::sin(k * PI) * 24;
      c.a = lerp_(c.sa, 0, k);
      if (c.t >= 1) {
        c.st = HOME;
        c.x = c.hx;
        c.y = c.hy;
        c.a = 0;
        return true;
      }
    }
    return false;
  }
  /// The clock digit falls like an icon, lies there a while, then hops back up the shelves by itself.
  void step_digit_() {
    Icon &d = this->digit_;
    static constexpr int LEGS = 4;
    if (d.st == DOWN) {
      if ((d.t += this->dt_) > 4) {
        d.st = HOPPING;
        d.t = this->digit_leg_ = 0;
        d.sx = d.x;
        d.sy = d.y;
        d.sa = d.a;
      }
    } else if (d.st == FLY) {
      d.t = 0;
    } else if (d.st == HOPPING) {
      const bool last = this->digit_leg_ == LEGS - 1;
      const float tx = last ? d.hx : 60 + (this->digit_leg_ % 2) * 40;
      const float ty = last ? d.hy : SHELF[2 - this->digit_leg_] - 20;
      d.t += this->dt_;
      const float k = std::min(1.f, d.t / .4f);
      d.x = lerp_(d.sx, tx, k);
      d.y = lerp_(d.sy, ty, k) - std::sin(k * PI) * 34;
      d.a = lerp_(d.sa, 0, k);
      if (d.t > .75f || (last && k >= 1)) {  // a breather on every shelf
        d.t = 0;
        d.sx = tx;
        d.sy = ty;
        d.sa = d.a = 0;
        if (++this->digit_leg_ == LEGS)
          d.st = HOME;
      }
      return;
    }
    step_icon_(d, this->dt_);
  }
  void step_yarn_() {
    Yarn &y = this->yarn_;
    if (!y.on)
      return;
    y.x += y.vx * this->dt_;
    if (!y.out) {
      y.vx *= 1 - 1.1f * this->dt_;
      if ((y.x < 22 && y.vx < 0) || (y.x > 1002 && y.vx > 0))
        y.vx *= -.7f;
    }
    if (std::fabs(y.vx) < 6)
      y.vx = 0;
    if (y.n == 0 || std::fabs(y.trail[y.n - 1] - y.x) > 9) {
      if (y.n == 13) {
        memmove(y.trail, y.trail + 1, 12 * sizeof(float));
        y.n = 12;
      }
      y.trail[y.n++] = y.x;
    }
    if (y.out && (y.x < -60 || y.x > 1084))
      y = Yarn{};
  }

  // ------------------------------------------- state -> LVGL, only what changed
  static void show_obj_(Placed &p, bool shown) {
    if (p.shown == shown)
      return;
    p.shown = shown;
    lv_obj_set_hidden(p.obj, !shown);
  }
  static void place_(Placed &p, int x, int y) {
    if (p.x == x && p.y == y)
      return;
    p.x = x;
    p.y = y;
    lv_obj_set_pos(p.obj, x, y);
  }
  static void source_(Placed &p, const void *src) {
    if (p.src == src)
      return;
    p.src = src;
    lv_image_set_src(p.obj, src);
  }
  static int degrees10_(float a, int step) { return (int) std::lround(a * 1800.f / PI / step) * step; }

  void sync_() {
    // tiles and the icons that are at home
    for (auto &t : this->tiles_) {
      const int px = (int) std::lround(t.dx), py = (int) std::lround(t.dy);
      if (px != t.px || py != t.py) {
        t.px = px;
        t.py = py;
        lv_obj_set_pos(t.obj, t.x + px, t.y + py);
      }
      const bool home = t.ic.st == HOME;
      if (home != t.icon_shown) {
        t.icon_shown = home;
        lv_obj_set_hidden(t.icon, !home);
      }
      const int hop = -(int) std::lround(std::sin(t.hop * PI) * 12);
      if (hop != t.icon_dy) {
        t.icon_dy = hop;
        lv_obj_set_style_translate_y(t.icon, hop, 0);
      }
      const int rot = degrees10_(std::sin(t.wob * 18) * t.wob * .35f, 10);
      if (rot != t.icon_rot) {
        t.icon_rot = rot;
        lv_image_set_rotation(t.icon, rot);
      }
      // the loose copy, outlined so it reads against any tile
      show_obj_(t.loose, !home);
      if (!home) {
        source_(t.loose, t.src[t.on]);
        place_(t.loose, (int) std::lround(t.ic.x) - ICON_BOX / 2, (int) std::lround(t.ic.y) - ICON_BOX / 2);
        const int a = degrees10_(t.ic.a, 50);
        if (a != t.loose.rot) {
          t.loose.rot = a;
          lv_image_set_rotation(t.loose.obj, a);
        }
      }
    }
    // the cat: behind a row she lives in that row's clip box, otherwise in front of everything
    const Cat &c = this->cat_;
    show_obj_(this->cat_img_, c.on);
    if (c.on) {
      lv_obj_t *parent = c.behind >= 0 ? this->clip_[c.behind] : this->front_;
      if (parent != this->cat_img_.parent) {
        this->cat_img_.parent = parent;
        lv_obj_set_parent(this->cat_img_.obj, parent);
        if (parent == this->front_)
          lv_obj_move_to_index(this->cat_img_.obj, 0);  // eyes, hearts and z's stay above her
      }
      const Sprite &s = this->sprites_[(int) c.pose];
      const int f = (int) (c.ft * s.fps) % s.n;
      const bool left = c.dir < 0 && s.mirrored;
      source_(this->cat_img_, left ? &s.left[f] : s.right[f]);
      place_(this->cat_img_, (int) std::lround(c.x) - (left ? s.w - s.ax : s.ax), (int) std::lround(c.y) - s.ay);
    }
    // the paw is a child of the tile, so the tile clips it
    show_obj_(this->paw_img_, this->paw_tile_ >= 0);
    if (this->paw_tile_ >= 0) {
      lv_obj_t *parent = this->tiles_[this->paw_tile_].obj;
      if (parent != this->paw_img_.parent) {
        this->paw_img_.parent = parent;
        lv_obj_set_parent(this->paw_img_.obj, parent);
      }
      const Sprite &s = this->sprites_[(int) Pose::PAW];
      source_(this->paw_img_, s.right[std::min(5, (int) (this->paw_t_ * s.fps))]);
      place_(this->paw_img_, 108 - s.ax, -s.ay);
    }
    this->sync_yarn_();
    this->sync_extras_();
    // floating z's
    const bool asleep = c.on && c.pose == Pose::SLEEP && !this->petting_ && !(this->dark_ && this->eyes_open_);
    for (int k = 0; k < 3; k++) {
      Placed &p = this->z_pos_[k];
      p.obj = this->z_[k];
      show_obj_(p, asleep);
      if (asleep) {
        const float q = std::fmod(this->time_ * .45f + k / 3.f, 1.f);
        place_(p, (int) (c.x + 44 + q * 18 + k * 3), (int) (c.y - 64 - q * 34));
      }
    }
  }
  void sync_extras_() {
    const Cat &c = this->cat_;
    for (int k = 0; k < 3; k++) {
      show_obj_(this->heart_[k], this->petting_);
      if (this->petting_) {
        const float q = std::fmod(this->time_ * .6f + k / 3.f, 1.f);
        place_(this->heart_[k], (int) (c.x - 45 + k * 34 + std::sin((q + k) * 7) * 7), (int) (c.y - 78 - q * 44));
      }
    }
    // in the dark she is a shape with two eyes
    const bool dark = this->dark_ && c.on;
    if (dark != this->dark_drawn_) {
      this->dark_drawn_ = dark;
      lv_obj_set_style_image_recolor(this->cat_img_.obj, lv_color_hex(0x061517), 0);
      lv_obj_set_style_image_recolor_opa(this->cat_img_.obj, dark ? 225 : 0, 0);
    }
    const bool eyes = dark && this->eyes_open_;
    const int h = std::fmod(this->time_, 2.7f) < .13f ? 2 : 16;
    for (int k = 0; k < 2; k++) {
      show_obj_(this->eye_[k], eyes);
      if (eyes) {
        place_(this->eye_[k], (int) c.x + 1 + k * 26, (int) c.y - 34 + k * 3 + (16 - h) / 2);
        if (h != this->eye_h_)
          lv_obj_set_height(this->eye_[k].obj, h);
      }
    }
    if (eyes)
      this->eye_h_ = h;
    const Icon &d = this->digit_;
    show_obj_(this->digit_img_, d.st != HOME);
    if (d.st != HOME) {
      source_(this->digit_img_, this->digits_[this->digit_n_]);
      place_(this->digit_img_, (int) std::lround(d.x) - 24, (int) std::lround(d.y) - 30);
      const int a = degrees10_(d.a, 50);
      if (a != this->digit_img_.rot) {
        this->digit_img_.rot = a;
        lv_image_set_rotation(this->digit_img_.obj, a);
      }
    }
  }
  void sync_yarn_() {
    const Yarn &y = this->yarn_;
    show_obj_(this->yarn_img_, y.on);
    const bool line = y.on && y.n > 1;
    const int key = line ? (int) std::lround(y.x) : -1;
    if (key != this->line_key_) {
      this->line_key_ = key;
      lv_obj_set_hidden(this->yarn_line_, !line);
      if (line) {
        float x0 = y.x;
        for (int i = 0; i < y.n; i++)
          x0 = std::min(x0, y.trail[i]);
        const int ox = (int) x0 - 3, oy = FLOOR_Y - 13;
        for (int i = 0; i < y.n; i++)
          this->line_pts_[i] = {(lv_value_precise_t) (y.trail[i] - ox),
                                (lv_value_precise_t) (10 - std::fabs(std::sin(y.trail[i] / 23)) * 7)};
        this->line_pts_[y.n] = {(lv_value_precise_t) (y.x - ox), (lv_value_precise_t) 9};
        lv_obj_set_pos(this->yarn_line_, ox, oy);
        lv_line_set_points_mutable(this->yarn_line_, this->line_pts_, y.n + 1);
      }
    }
    if (y.on) {
      const Sprite &s = this->sprites_[(int) Pose::YARN];
      source_(this->yarn_img_, s.right[(((int) (y.x / 14)) % 8 + 8) % 8]);
      place_(this->yarn_img_, (int) std::lround(y.x) - s.ax, FLOOR_Y - s.ay);
    }
  }

  // ------------------------------------------------ left-facing copies in PSRAM
  /// Mirrors one pose per tick after boot. Returns true once all are done.
  bool mirror_next_() {
    static constexpr Pose WANTED[] = {Pose::WALK, Pose::RUN,   Pose::BAT,  Pose::CROUCH, Pose::JUMP,
                                      Pose::STRETCH, Pose::SIT, Pose::LOOK, Pose::GROOM,  Pose::SLEEP,
                                      Pose::PURR, Pose::YAWN};
    static constexpr int N = sizeof(WANTED) / sizeof(WANTED[0]);
    if (this->mirror_pose_ >= N)
      return true;
    Sprite &s = this->sprites_[(int) WANTED[this->mirror_pose_++]];
    const size_t w = s.right[0]->header.w, h = s.right[0]->header.h, bytes = w * h * 3;
    esphome::RAMAllocator<uint8_t> alloc(esphome::RAMAllocator<uint8_t>::ALLOC_EXTERNAL);
    uint8_t *buf = alloc.allocate(bytes * s.n);
    if (buf == nullptr) {
      ESP_LOGE(TAG, "No memory for mirrored frames; pose will always face right");
      return false;
    }
    for (int f = 0; f < s.n; f++) {
      const auto *src_px = reinterpret_cast<const uint16_t *>(s.right[f]->data);
      const uint8_t *src_a = s.right[f]->data + w * h * 2;
      auto *dst_px = reinterpret_cast<uint16_t *>(buf + f * bytes);
      uint8_t *dst_a = buf + f * bytes + w * h * 2;
      for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++) {
          dst_px[y * w + x] = src_px[y * w + w - 1 - x];
          dst_a[y * w + x] = src_a[y * w + w - 1 - x];
        }
      s.left[f] = *s.right[f];
      s.left[f].data = buf + f * bytes;
    }
    s.mirrored = true;
    if (this->mirror_pose_ == N)
      ESP_LOGI(TAG, "Sprites ready");
    return false;
  }
};

inline CatEngine cat;
