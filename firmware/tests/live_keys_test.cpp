// SPDX-License-Identifier: Apache-2.0
#include "pikoo_live_keys.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace pikoo::live_media;

static Action gesture(unsigned mask,unsigned duration,View initial,View after,bool gap=false) {
  Controls control;
  Action result=Action::None;
  for (unsigned n=0;n<=duration+200;n+=1) {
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
  View idle{Page::Idle}, dialing{Page::Dialing}, call{Page::Call}, ending{Page::Farewell},
       library{Page::Library}, blocked{};
  call.video = true;
  library.revision = 7;
  library.confirm = true;
  for (unsigned i=0;i<100;++i) {
    for (unsigned duration : {999u,1000u,1001u,10000u}) {
      bool hold=duration>=1000;
      assert(gesture(1,duration,idle,idle)==(hold?Action::OpenLibrary:Action::None));
      assert(gesture(2,duration,call,call)==(hold?Action::ToggleLens:Action::None));
      assert(gesture(4,duration,idle,idle)==(hold?Action::Dial:Action::None));
      assert(gesture(4,duration,call,call)==(hold?Action::End:Action::None));
    }
  }
  for (auto view : {idle, dialing, call, ending, library, blocked}) {
    for (unsigned ms : {20u, 50u, 995u}) {
      assert(gesture(4,ms,view,view) == Action::None);
      assert(gesture(2,ms,view,view) == Action::None);
    }
    assert(gesture(4,1500,view,view,true) == Action::None);
    for (unsigned mask : {5u,6u,7u}) assert(gesture(mask,3600,view,view) == Action::None);
    if (view.page!=Page::Idle) {
      assert(gesture(4,1300,view,idle)==Action::None);
      assert(gesture(3,3400,view,idle)==Action::None);
    }
  }
  for (auto v : {dialing,call,ending}) {
    assert(gesture(4,1000,v,v)==Action::End);
    assert(gesture(4,4000,v,ending)==Action::End);
    assert(gesture(1,1200,v,v)==Action::None);
  }
  assert(gesture(4,4500,idle,idle)==Action::Dial);
  assert(gesture(1,1200,idle,idle)==Action::OpenLibrary);
  assert(gesture(2,1200,idle,idle)==Action::None);
  assert(gesture(3,2995,idle,idle)==Action::None);
  assert(gesture(3,3005,idle,idle)==Action::Setup);
  assert(gesture(2,1200,call,call)==Action::ToggleLens);
  assert(gesture(2,1200,dialing,call)==Action::None);
  assert(gesture(4,1300,library,library)==Action::CloseLibrary);
  assert(gesture(1,1300,library,library)==Action::CloseLibrary);
  assert(gesture(1,150,library,library)==Action::Confirm);
  auto other=library;
  ++other.revision;
  assert(gesture(1,150,library,other)==Action::None);
  other=library;
  other.confirm=false;
  assert(gesture(1,150,other,library)==Action::None);
  auto voice=call;
  voice.video=false;
  assert(gesture(2,1200,voice,voice)==Action::VoiceOnly);
  ++voice.call;
  assert(gesture(4,1200,call,voice)==Action::None);
  auto muted=idle;
  muted.muted=true;
  assert(gesture(4,1200,muted,idle)==Action::None);
  assert(gesture(4,1200,idle,muted)==Action::None);
  puts("K3 call, K2 lens, K1 library and edge-bound consent passed");
}
