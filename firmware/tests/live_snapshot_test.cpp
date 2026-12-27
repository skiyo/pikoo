// SPDX-License-Identifier: Apache-2.0
#include "live_snapshot.hpp"
#include <cassert>
#include <cstdio>
#include <thread>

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
  im.burst_limit=pool.burst_limit();
  im.bytes=42;
  im.wire_order=true;
  im.at=n;
  return im;
}
// Model a fast button task, a slower write and an asynchronous receipt.
// The sole producer must never overwrite a JPEG the worker still owns.
static void bursts() {
  Snapshots camera;
  JpegPool pool;
  pool.open(true,allocate);
  constexpr unsigned count=4000;
  std::thread writer([&] {
    for (unsigned i=1; i<=count; ++i) {
      Snapshot s;
      while (!camera.take(s)) std::this_thread::yield();
      assert(s.serial==i && s.frame==i && s.card==1 && s.lens==7);
      if (i%3==1) std::this_thread::yield();
      assert(s.jpeg && s.jpeg.get()[0]==uint8_t(i));
      s.jpeg.reset();
      assert(camera.complete(i));
      assert(!camera.complete(i));  // duplicate receipt
    }
  });
  for (unsigned i=1; i<=count; ++i) {
    while (camera.pending()>=pool.burst_limit()) std::this_thread::yield();
    auto image=frame(pool,i);
    camera.publish(7,&image);
    camera.down(i+1,1,7,1,{},0);
    auto s=camera.release(1,7,1,100);
    assert(s.serial==i && camera.submit(std::move(s)));
    assert(camera.pending()<=JpegPool::Burst);
  }
  writer.join();
  assert(!camera.pending() && camera.peak()<=JpegPool::Burst);
}
static void pressure() {
  JpegPool pool;
  Snapshots camera;
  pool.open(true,allocate);
  unsigned attempts=0;
  for (unsigned i=1;i<=JpegPool::Burst;++i) {
    auto image=frame(pool,i);
    pool.rebalance(allocate);
    image.burst_limit=pool.burst_limit();
    camera.publish(1,&image);
    camera.down(100,2,1,3,{},0);
    auto s=camera.release(2,1,3,100);
    assert(s.jpeg && camera.submit(std::move(s)));
  }
  assert(camera.pending()==JpegPool::Burst && pool.burst_limit()==JpegPool::Burst);
  auto active=frame(pool,80);
  auto waiting=frame(pool,81);
  auto decoding=frame(pool,82);
  assert(!pool.acquire());
  camera.publish(1,&active);
  camera.down(100,2,1,3,{},0);
  assert(!camera.release(2,1,3,100).serial);
  for (unsigned i=1;i<=JpegPool::Burst;++i) {
    Snapshot s;
    assert(camera.take(s) && s.frame==i && s.jpeg.get()[0]==i);
    assert(camera.complete(s.serial));
  }
  assert(active.jpeg.get()[0]==80 && decoding.jpeg.get()[0]==82);
  camera.publish(0,nullptr);
  active=waiting=decoding={};
  pool.rebalance(allocate);
  assert(pool.burst_limit()==JpegPool::Base);
  std::array<std::shared_ptr<uint8_t>,4> busy;
  for (auto &p:busy) p=pool.acquire();
  for (unsigned i=0;i<60;++i)
    pool.rebalance([&](size_t){ ++attempts; return std::shared_ptr<uint8_t>{}; });
  assert(attempts==1 && pool.burst_limit()==JpegPool::Base);
  busy[0].reset();
  pool.rebalance(allocate);
  busy[0]=pool.acquire();
  pool.rebalance(allocate);
  assert(pool.burst_limit()==JpegPool::Base+1);
}
int main() {
  pressure();
  bursts();
  static_assert(album_divisor(224,168,false)==1 && album_divisor(320,240,false)==1 &&
                album_divisor(640,480,false)==2 && album_divisor(224,168,true)==2);
  JpegPool pool;
  for (unsigned limit=0;limit<=JpegPool::Slots;++limit) {
    unsigned n=0;
    pool.open(true,[&](size_t sz) { return n++==limit ? nullptr : allocate(sz); });
    assert(pool.retaining()==(limit>=4));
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
    // A slow card must not discard a second press. Each one freezes the
    // image that was visible on its own down edge.
    auto second=camera.release(9,7,42,90);
    assert(second.jpeg && second.jpeg.get()[0]==80 && second.serial!=kept.serial);
    auto next=frame(pool,221);
    camera.publish(7,&next);
    camera.down(230,9,7,42,{},0);
    auto third=camera.release(9,7,42,90);
    next=frame(pool,222);
    camera.publish(7,&next);
    camera.down(240,9,7,42,{},0);
    auto fourth=camera.release(9,7,42,90);
    assert(kept.serial && second.serial && third.serial && fourth.serial && camera.pending()==4);
    auto second_id=second.serial;
    auto third_id=third.serial;
    auto fourth_id=fourth.serial;
    assert(camera.submit(std::move(second)) && camera.submit(std::move(third))
           && camera.submit(std::move(fourth)));
    next=frame(pool,223);
    camera.publish(7,&next);
    camera.down(250,9,7,42,{},0);
    assert(!camera.release(9,7,42,90).jpeg && std::string(camera.failure)=="busy");
    assert(camera.peak()==4 && camera.pending()==4 && !camera.complete(0));
    assert(!camera.complete(fourth_id+1));
    Snapshot receipt;
    assert(camera.take(receipt) && receipt.serial==second_id && receipt.jpeg.get()[0]==80);
    assert(camera.take(receipt) && receipt.serial==third_id && receipt.jpeg.get()[0]==221);
    assert(camera.take(receipt) && receipt.serial==fourth_id && receipt.jpeg.get()[0]==222);
    assert(!camera.take(receipt));
    assert(camera.complete(third_id) && !camera.complete(third_id) && camera.pending()==3);
    assert(camera.complete(fourth_id) && camera.complete(second_id) && camera.pending()==1);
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
  for (unsigned budget=1;budget<=JpegPool::Slots;budget++) {
    pool.open(true,allocate,budget);
    assert(pool.burst_limit()==(budget>3 ? budget-3 : 0));
    if (!pool.retaining()) continue;
    auto im=frame(pool,110);
    camera.publish(9,&im);
    for (unsigned n=0;n<pool.burst_limit();++n) {
      camera.down(120,1,9,21,{},0);
      auto s=camera.release(1,9,21,100);
      assert(s.serial && camera.submit(std::move(s)));
    }
    camera.down(120,1,9,21,{},0);
    assert(!camera.release(1,9,21,100).jpeg);
    Snapshot s;
    while (camera.take(s)) assert(camera.complete(s.serial));
    assert(!camera.pending());
  }
  puts("Live snapshots: 4,000 concurrent saves, 500 frozen frames, slow SD, no slot, LCD failures, lens/card changes and stale receipts passed");
}
