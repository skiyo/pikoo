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

// Round preset. A chord consumes both clicks until both switches have
// settled up. The conversation hold remains an unconditional exit.
struct KeyEvents {
  bool camera_down = false, camera_up = false, voice_down = false, voice_up = false;
  Button::Action camera = Button::None, voice = Button::None;
  bool chord = false;
  uint32_t duration = 0;
};

class KeyPair {
 public:
  void reset(uint64_t at) {
    *this = KeyPair{};
    active_at_ = at;
  }
  KeyEvents update(bool camera, bool voice, uint64_t at) {
    KeyEvents e;
    // Release debounce starts on the first poll that sees both keys up.
    // Clearing the chord at the last down poll can leak a late short click.
    if (camera || voice || camera_ || voice_)
      active_at_ = at;
    if (!armed_) {
      if (!camera && !voice && at - active_at_ >= 25)
        armed_ = true;
      return e;
    }
    // Bind a new gesture to the first physical down edge. Contact bounce
    // must not move it past the review guard or into another photo.
    e.camera_down = camera && !camera_ && (!released_ || at - released_ >= 25);
    if (!camera && camera_)
      released_ = at;
    e.voice_down = voice && !voice_;
    e.camera_up = !camera && camera_;
    e.voice_up = !voice && voice_;
    if ((camera || camera_) && (voice || voice_))
      overlap_ = true;
    camera_ = camera;
    voice_ = voice;
    e.camera = shutter_.update(camera, at);
    e.voice = talk_.update(voice, at);
    if (e.voice == Button::Press) e.duration = talk_.duration();
    if (overlap_) {
      e.chord = true;
      e.camera = Button::None;
      if (e.voice != Button::Hold)
        e.voice = Button::None;
      if (!camera && !voice && at - active_at_ >= 25)
        overlap_ = false;
    }
    return e;
  }
 private:
  Button shutter_{true}, talk_{true};
  uint64_t active_at_ = 0, released_ = 0;
  bool armed_ = false, overlap_ = false, camera_ = false, voice_ = false;
};
} // namespace pikoo
