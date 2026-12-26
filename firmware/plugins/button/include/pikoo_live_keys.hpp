// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_button.hpp"

namespace pikoo::live_media {
enum class Page { Blocked, Idle, Dialing, Call, Farewell, Library };
enum class Action { None, Dial, End, Setup, OpenLibrary, CloseLibrary,
                    Confirm, Shutter, StopReading };
struct View {
  Page page = Page::Blocked;
  uint32_t revision = 0, call = 0;
  bool muted = false, video = false, confirm = false, reading = false;
  uint32_t lens = 0;
};

// Bind intent on the first raw down edge. In particular a held hangup
// cannot become a new call if the server disconnects before the threshold.
class Controls {
 public:
  void reset() { keys_.reset(); start_ = {}; }
  bool idle() const { return keys_.idle(); }
  ThreeKeys::Result edge{};
  Action update(const View &v, bool k1, bool k2, bool k3, uint64_t now) {
    using Event = ThreeKeys::Event;
    if (keys_.idle() && (k1 || k2 || k3)) start_ = v;
    edge = keys_.update(k1, k2, k3, now);
    if (v.call != start_.call) return Action::None;
    const bool same = v.page == start_.page;
    const bool idle = same && v.page == Page::Idle;
    const bool library = same && v.page == Page::Library;
    switch (edge.event) {
    case Event::Call:
      if (library && start_.reading && v.reading && v.revision == start_.revision)
        return Action::StopReading;
      if (idle && !v.muted && !start_.muted) return Action::Dial;
      if (calling(start_.page) && calling(v.page)) return Action::End;
      break;
    case Event::Library:
      if (library && v.revision == start_.revision) return Action::CloseLibrary;
      if (idle) return Action::OpenLibrary;
      break;
    case Event::Setup:
      if (idle) return Action::Setup;
      break;
    case Event::Shutter:
      if (same && v.page == Page::Call && !v.muted && !start_.muted &&
          v.video && start_.video && v.lens && v.lens == start_.lens)
        return Action::Shutter;
      break;
    case Event::Confirm:
      if (library && v.revision && v.revision == start_.revision &&
          v.confirm && start_.confirm) return Action::Confirm;
      break;
    case Event::None: break;
    }
    return Action::None;
  }
 private:
  static bool calling(Page p) {
    return p == Page::Dialing || p == Page::Call || p == Page::Farewell;
  }
  ThreeKeys keys_;
  View start_{};
};
} // namespace pikoo::live_media
