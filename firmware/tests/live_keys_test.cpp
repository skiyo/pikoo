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
  call.video=true;
  call.lens=12;
  library.revision=7;
  library.confirm=true;
  for (unsigned i=0; i<100; ++i) {
    for (unsigned ms : {999u,1000u,1001u,10000u}) {
      const bool held = ms>=1000;
      assert(gesture(1,ms,idle,idle)==(held?Action::Dial:Action::None));
      assert(gesture(1,ms,call,call)==(held?Action::End:Action::None));
      assert(gesture(2,ms,call,call)==(held?Action::None:Action::Shutter));
      assert(gesture(4,ms,idle,idle)==(held?Action::None:Action::OpenLibrary));
      assert(gesture(4,ms,library,library)==(held?Action::None:Action::CloseLibrary));
      assert(gesture(4,ms,call,call)==Action::None);
    }
    // Account for every possible relative phase of a 100 ms tap against
    // the 50 ms standby sampler, then poll at 5 ms until the key is up.
    Controls keys;
    int opened=0;
    for (unsigned t=0;t<600;t+=keys.idle()?50u:5u) {
      auto a=keys.update(idle,false,false,t>=100+i && t<200+i,t);
      if (a==Action::OpenLibrary) ++opened;
      else assert(a==Action::None);
    }
    assert(opened==1);
  }
  for (auto v : {idle,dialing,call,ending,library,blocked}) {
    for (unsigned mask : {1u,2u,4u}) {
      assert(gesture(mask,20,v,v)==Action::None);
      assert(gesture(mask,500,v,v,true)==Action::None);
      assert(gesture(mask,1500,v,v,true)==Action::None);
    }
    for (unsigned mask : {5u,6u,7u}) assert(gesture(mask,3600,v,v)==Action::None);
    if (v.page!=Page::Idle) {
      assert(gesture(4,180,v,idle)==Action::None);
      assert(gesture(1,1500,v,idle)==Action::None);
      assert(gesture(3,3400,v,idle)==Action::None);
    }
    if (v.page!=Page::Call) {
      assert(gesture(2,300,v,v)==Action::None);
      assert(gesture(2,300,call,v)==Action::None);
      assert(gesture(2,300,v,call)==Action::None);
    }
  }
  for (auto v : {dialing,call,ending}) {
    assert(gesture(1,1000,v,v)==Action::End);
    assert(gesture(1,4000,v,ending)==Action::End);
    assert(gesture(3,3500,v,v)==Action::None);
  }
  assert(gesture(1,1200,dialing,call)==Action::End);
  assert(gesture(3,2995,idle,idle)==Action::None);
  assert(gesture(3,3005,idle,idle)==Action::Setup);
  assert(gesture(1,1300,library,library)==Action::None);
  assert(gesture(1,150,library,library)==Action::Confirm);
  auto other=library;
  ++other.revision;
  assert(gesture(4,150,library,other)==Action::None);
  assert(gesture(1,150,library,other)==Action::None);
  other=library;
  other.confirm=false;
  assert(gesture(1,150,other,library)==Action::None);
  other.reading=true;
  assert(gesture(1,1100,other,other)==Action::StopReading);
  auto changed=call;
  ++changed.lens;
  assert(gesture(2,120,call,changed)==Action::None);
  changed.video=false;
  assert(gesture(2,120,changed,changed)==Action::None);
  changed=call; ++changed.call;
  assert(gesture(1,1200,call,changed)==Action::None);
  assert(gesture(2,200,call,changed)==Action::None);
  changed=call; changed.muted=true;
  assert(gesture(2,120,call,changed)==Action::None);
  assert(gesture(2,120,changed,call)==Action::None);
  auto muted=idle;
  muted.muted=true;
  assert(gesture(1,1200,muted,idle)==Action::None);
  assert(gesture(1,1200,idle,muted)==Action::None);
  assert(gesture(4,100,muted,muted)==Action::OpenLibrary);
  puts("K1 call, K2 snapshot, K3 album and edge-bound consent passed");
}
