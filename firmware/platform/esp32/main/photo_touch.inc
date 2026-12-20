// SPDX-License-Identifier: Apache-2.0
// Touch and K3 produce the same revision-bound local action. Neither
// dispatches HTTP directly. An input begun before review is never armed.
PhotoAction photo_touch(board::lcd147::Gesture &gesture, const PhotoDisplay &shot,
                        int angle, bool down, board::lcd147::Point point,
                        uint64_t at) {
  using board::lcd147::Screen;
  using Control = board::lcd147::Action;
  Screen page;
  bool ready = true;
  switch (shot.stage) {
  case PhotoStage::Preview:
    page = Screen::Preview;
    ready = preview_ready(at);
    break;
  case PhotoStage::Review:
    page = Screen::Review;
    ready = review_ready(shot, at);
    break;
  case PhotoStage::Sending:
    page = Screen::Sending;
    break;
  case PhotoStage::Answer:
    page = Screen::Answer;
    break;
  default:
    gesture.cancel();
    return PhotoAction::None;
  }
  const auto key = down ? touch_action(board::lcd147::panel(angle), page, point)
                        : Control::None;
  // Even tokens belong to the camera. The library uses odd tokens.
  const auto token = ready ? uint64_t(shot.revision) << 1 : 0;
  const auto released = Control(gesture.update(down, point, char(key), token, false));
  switch (released) {
  case Control::Snap: return PhotoAction::Shutter;
  case Control::Continue: return PhotoAction::Open;
#if PIKOO_LIVE_VIDEO
  case Control::Retake: return PhotoAction::Library;
#else
  case Control::Retake: return PhotoAction::Retake;
#endif
  case Control::Confirm:
    return page == Screen::Review ? PhotoAction::Send : PhotoAction::None;
  case Control::Cancel: return PhotoAction::StopSending;
#if PIKOO_LIBRARY
  case Control::Library: return PhotoAction::Library;
#endif
  default: return PhotoAction::None;
  }
}
