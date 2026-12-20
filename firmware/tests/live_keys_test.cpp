// SPDX-License-Identifier: Apache-2.0
#include "pikoo_live_keys.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace pikoo::live_media;

static Action gesture(unsigned mask,unsigned duration,View initial,View after,bool gap=false) {
  Controls control;
  Action result=Action::None;
  for (unsigned n=0;n<=duration+200;n+=5) {
    if (gap && n>=120 && n<250) continue;
    auto key=n>=100 && n<100+duration ? mask : 0;
    auto action=control.update(n>=145 ? after : initial,key&1,key&2,key&4,n);
    if (action!=Action::None) {
      assert(result==Action::None);
      result=action;
    }
  }
  return result;
}

int main() {
  using A=Action;
  View idle, dial, call, closed, paused, gallery, job;
  dial.page=Page::Dialing;
  dial.call=2;
  call=dial;
  call.page=Page::Call;
  call.video=call.writable=true;
  call.lens=Share::State::Active;
  closed=paused=call;
  closed.lens=Share::State::Off;
  paused.lens=Share::State::Suspended;
  gallery.page=Page::Library;
  gallery.confirm=true;
  job.page=Page::LocalJob;
  struct Row {View v; A voice,camera,tap,hold;};
  for (Row row : {Row{idle,A::Dial,A::None,A::None,A::OpenLibrary},
                  Row{dial,A::End,A::None,A::None,A::None},
                  Row{call,A::End,A::DisableLens,A::TakeStill,A::None},
                  Row{closed,A::End,A::EnableLens,A::None,A::None},
                  Row{paused,A::End,A::DisableLens,A::None,A::None},
                  Row{gallery,A::Dial,A::None,A::Confirm,A::None},
                  Row{job,A::CancelJob,A::None,A::None,A::None}}) {
    assert(gesture(1,1200,row.v,row.v)==row.voice);
    assert(gesture(2,1200,row.v,row.v)==row.camera);
    assert(gesture(4,95,row.v,row.v)==row.tap);
    assert(gesture(4,1000,row.v,row.v)==row.hold);
    assert(gesture(4,2000,row.v,row.v)==row.hold);
    for (unsigned mask:{1u,2u,4u,5u,6u,7u})
      assert(gesture(mask,1200,row.v,row.v,true)==A::None);
  }
  assert(gesture(3,3100,idle,idle)==A::Setup);
  assert(gesture(1,1500,call,idle)==A::None);
  assert(gesture(2,1100,dial,closed)==A::None);
  assert(gesture(2,1100,paused,closed)==A::None);
  assert(gesture(4,100,call,gallery)==A::None);
  assert(gesture(4,100,gallery,call)==A::None);
  assert(gesture(4,1200,idle,gallery)==A::None);
  closed.video=false;
  assert(gesture(2,1100,closed,closed)==A::VoiceOnly);
  idle.muted=true;
  assert(gesture(1,1200,idle,idle)==A::None);
  assert(gesture(4,1200,idle,idle)==A::OpenLibrary);
  call.writable=false;
  assert(gesture(4,100,call,call)==A::CardUnavailable);
  call.busy=true;
  assert(gesture(4,100,call,call)==A::None);
  for (unsigned i=0;i<500;i++) {
    auto changed=gallery;
    ++changed.revision;
    assert(gesture(4,100,gallery,changed)==A::None);
    assert(gesture(4,100,changed,changed)==A::Confirm);
    gallery=changed;
  }
  puts("Live controls: dial, sharing, SD-only stills and 500 gallery revision changes passed");
}
