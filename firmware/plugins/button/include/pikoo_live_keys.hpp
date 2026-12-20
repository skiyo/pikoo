// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_button.hpp"
#include "pikoo_live_media.hpp"

namespace pikoo::live_media {

// The caller advances revision on call, track, album, card or confirmation
// changes. Never reinterpret the release of a press on a different page.
enum class Page { Idle, Dialing, Call, Library, LocalJob };
enum class Action {
  None, Dial, End, Setup, OpenLibrary, Confirm, CancelJob,
  EnableLens, DisableLens, VoiceOnly, TakeStill, CardUnavailable
};
struct View {
  Page page=Page::Idle;
  Share::State lens=Share::State::Off;
  uint32_t revision=0, call=0;
  bool muted=false, video=false, writable=false, busy=false, confirm=false;
};

class Controls {
 public:
  void reset() { keys_.reset(); held_=false; down_=false; }
  Action update(const View &v,bool k1,bool k2,bool k3,uint64_t now) {
    using Event=ThreeKeys::Event;
    if (!down_ && (k1 || k2 || k3)) { start_=v; down_=true; }
    const auto e=keys_.update(k1,k2,k3,now);
    if (!e.blocked) down_=false;
    if (v.call!=start_.call) { held_=false; return Action::None; }
    if (e.event==Event::Voice) {
      if (v.page==Page::LocalJob) return Action::CancelJob;
      if (v.page==Page::Call || v.page==Page::Dialing) return Action::End;
      return v.muted || start_.muted || v.page!=start_.page ? Action::None : Action::Dial;
    }
    if (e.event==Event::Setup && v.page==Page::Idle && start_.page==v.page) return Action::Setup;
    if (e.event==Event::Camera && v.page==Page::Call && start_.page==v.page) {
      if (v.lens!=Share::State::Off) return Action::DisableLens;
      if (!v.muted && !start_.muted && start_.lens==v.lens)
        return v.video ? Action::EnableLens : Action::VoiceOnly;
    }
    if (e.shutter_down) {
      start_=v;
      held_=true;
    }
    if (held_ && (v.revision!=start_.revision || v.page!=start_.page ||
        v.lens!=start_.lens || v.muted!=start_.muted || k1 || k2))
      held_=false;
    if (!held_) return Action::None;
    if (e.duration>=1000 && (k3 || e.released==4)) {
      held_=false;
      return v.page==Page::Idle ? Action::OpenLibrary : Action::None;
    }
    if (e.event!=Event::Shutter) return Action::None;
    held_=false;
    if (v.page==Page::Library && v.confirm && start_.confirm) return Action::Confirm;
    if (v.page!=Page::Call || !v.video || !start_.video || v.muted ||
        v.lens!=Share::State::Active || start_.busy || v.busy) return Action::None;
    return v.writable && start_.writable ? Action::TakeStill : Action::CardUnavailable;
  }
 private:
  ThreeKeys keys_;
  bool held_=false, down_=false;
  View start_{};
};
} // namespace pikoo::live_media
