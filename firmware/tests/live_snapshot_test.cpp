// SPDX-License-Identifier: Apache-2.0
#include "live_snapshot.hpp"
#include <cassert>
#include <cstdio>

using namespace pikoo::camera;
static std::shared_ptr<uint8_t> allocate(size_t n) {
  return {new uint8_t[n], std::default_delete<uint8_t[]>()};
}
static Image frame(const JpegPool &pool, unsigned n) {
  auto bytes=pool.acquire();
  assert(bytes);
  bytes.get()[0]=uint8_t(n);
  Image im;
  im.jpeg=bytes;
  im.jpeg_width=im.width=224;
  im.jpeg_height=im.height=168;
  im.bytes=42;
  im.wire_order=true;
  im.at=n;
  return im;
}
int main() {
  static_assert(album_divisor(224,168,false)==1 && album_divisor(320,240,false)==1 &&
                album_divisor(640,480,false)==2 && album_divisor(224,168,true)==2);
  JpegPool pool;
  for (unsigned limit=0;limit<=4;++limit) {
    unsigned n=0;
    pool.open(true,[&](size_t sz) { return n++==limit ? nullptr : allocate(sz); });
    assert(pool.retaining()==(limit==4));
    auto first=pool.acquire();
    assert(bool(first)==(limit>0));
    assert(bool(pool.acquire())==pool.retaining());
  }
  Snapshots camera;
  for (unsigned i=0;i<500;++i) {
    auto a=frame(pool,40);
    camera.publish(7,&a);
    auto target=std::make_shared<pikoo::PhotoTarget>();
    target->turn=8;
    camera.down(200,9,7,42,target,1800000000);
    a={};
    for(unsigned j=41;j<81;j++) {
      auto b=frame(pool,j);
      camera.publish(7,&b);
    }
    auto kept=camera.release(9,7,42,999);
    assert(kept.serial && kept.jpeg.get()[0]==40 && kept.frame==40 && kept.target==target);
    camera.down(220,9,7,42,{},0);
    assert(!camera.release(9,7,42,90).jpeg && !camera.complete(kept.serial+1));
    pool.clear();
    assert(kept.jpeg.get()[0]==40 && camera.complete(kept.serial) && !camera.complete(kept.serial));
    pool.open(true,allocate);
    auto b=frame(pool,711);
    camera.publish(7,&b);
    for(unsigned reason=0;reason<13;++reason) {
      camera.down(reason==6 ? 1711 : 750,9,7,reason==7 ? 0 : 42,{},0);
      if(reason==0) camera.publish(7,nullptr);
      if(reason==4) camera.cancel();
      if(reason==9) camera.publish(0,nullptr);
      if(reason>=10) {
        auto invalid=b;
        if(reason==10) invalid.bytes=0;
        if(reason==11) invalid.wire_order=false;
        if(reason==12) invalid.jpeg_width=123;
        camera.publish(7,&invalid);
      }
      camera.publish(7,&b);
      assert(!camera.release(reason==1?11:9,reason==2?8:7,reason==3?43:42,
                 reason==5 ? 1000 : reason==8 ? 20 : 120).serial);
    }
    // Lack of slots cannot substitute a previous frame.
    b.jpeg.reset();
    camera.publish(7,&b);
    camera.down(800,9,7,42,{},0);
    assert(!camera.release(9,7,42,100).serial);
  }
  puts("Live snapshots: 500 frozen frames, slow SD, no slot, LCD failures, lens/card changes and stale receipts passed");
}
