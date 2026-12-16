#pragma once
#include <cstdint>
namespace pikoo {
class Button {
 public:
  enum Action { None, Press, Double, Hold };
  explicit Button(bool release_click = false) : release_click_(release_click) {}
  uint32_t duration() const { return uint32_t(changed_ - pressed_); }
  Action update(bool down, uint64_t now) {
    if (release_click_)
      return update_release(down, now);
    if (down!=raw_) {raw_=down;changed_=now;}
    if (raw_!=stable_ && now-changed_>=25) {
      stable_=raw_;
      if(stable_) {
        pressed_=now;held_=false;
        if(have_click_ && now-last_click_<=350) {have_click_=false;return Double;}
        have_click_=true;last_click_=now;return Press;
      }
    }
    if(stable_ && !held_ && now-pressed_>=2000) {
      held_=true;have_click_=false;return Hold;
    }
    return None;
  }
 private:
   Action update_release(bool down, uint64_t now) {
     if (down != raw_) {
       raw_ = down;
       changed_ = now;
     }
     if (raw_ != stable_ && now - changed_ >= 25) {
       stable_ = raw_;
       if (stable_) {
         pressed_ = changed_;
         held_ = false;
       } else if (!held_) {
         return changed_ - pressed_ >= 1000 ? Hold : Press;
       }
     }
     if (raw_ && stable_ && !held_ && now - pressed_ >= 1000) {
       held_ = true;
       return Hold;
     }
     return None;
   }
   bool release_click_;
   bool raw_ = false, stable_ = false, held_ = false, have_click_ = false;
   uint64_t changed_ = 0, pressed_ = 0, last_click_ = 0;
};

// One gesture owns the entire interval through stable release. Remember
// the first raw edge so bounce cannot move K3 into a later confirmation.
class ThreeKeys {
 public:
  enum class Event { None, Voice, Camera, Shutter, Setup };
  struct Result {
    Event event = Event::None;
    bool shutter_down = false, blocked = true;
    // Debounced physical edges are diagnostic data even for inert taps.
    unsigned pressed = 0, released = 0;
    uint32_t duration = 0;
  };
  void reset() { *this = ThreeKeys{}; }
  bool idle() const { return armed_ && !key_; }
  Result update(bool voice, bool camera, bool shutter, uint64_t now) {
    if (!sampled_ || now - sample_ > 100) { reset(); edge_ = now; }
    sample_ = now;
    sampled_ = true;
    Result r;
    const unsigned mask = unsigned(voice) | (unsigned(camera) << 1) |
                          (unsigned(shutter) << 2);
    if (mask != raw_) {
      raw_ = mask;
      edge_ = now;
    }
    // An intentional K1+K2 chord owns both edges. A partial release,
    // a third key or a missed sample blocks every action until full release.
    if (mask == 3 && armed_ && !fired_ &&
        (key_ == 3 || !key_ || ((key_ == 1 || key_ == 2) && now - start_ <= 250))) {
      if (key_ != 3) {
        key_ = 3;
        start_ = now;
        valid_ = false;
      }
      if (now - start_ >= 3000) {
        r.duration = uint32_t(now - start_);
        r.event = Event::Setup;
        armed_ = false;
      }
      return r;
    }
    if (key_ == 3) armed_ = false;
    if ((mask & (mask - 1)) || (key_ && mask && key_ != mask))
      armed_ = false;
    if (!mask) {
      if (now - edge_ < 25) return r;
      if (armed_ && key_ && valid_) {
        r.released = key_;
        r.duration = uint32_t(edge_ - start_);
      }
      if (r.released && !fired_) {
        if (key_ == 4 && r.duration < 1000) r.event = Event::Shutter;
        if (key_ != 4 && r.duration >= 1000)
          r.event = key_ == 1 ? Event::Voice : Event::Camera;
      }
      key_ = 0;
      fired_ = valid_ = false;
      armed_ = true;
      r.blocked = false;
      return r;
    }
    if (!armed_) return r;
    if (!key_) {
      key_ = mask;
      start_ = now;
      r.shutter_down = mask == 4;
    }
    if (!valid_ && now - edge_ >= 25) {
      valid_ = true;
      r.pressed = key_;
    }
    if (valid_ && !fired_ && now - start_ >= 1000) {
      fired_ = true;
      r.duration = uint32_t(now - start_);
      if (key_ != 4) r.event = key_ == 1 ? Event::Voice : Event::Camera;
    }
    return r;
  }
 private:
  uint64_t sample_ = 0, edge_ = 0, start_ = 0;
  unsigned raw_ = 0, key_ = 0;
  bool sampled_ = false, armed_ = false, fired_ = false, valid_ = false;
};
} // namespace pikoo
