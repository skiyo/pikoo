// SPDX-License-Identifier: Apache-2.0
// Linked photos are not episodes and must not inherit legacy "erase whole
// episode" behavior. Run with the real memory manager, file store and SQLite.
namespace moments_test {
void sql(const S &path, const char *statement) {
  sqlite3 *raw=nullptr;
  assert(sqlite3_open(path.c_str(), &raw)==SQLITE_OK);
  assert(sqlite3_exec(raw,statement,nullptr,nullptr,nullptr)==SQLITE_OK);
  assert(sqlite3_close(raw)==SQLITE_OK);
}
EpisodePhoto entry(const FileEntry &e,const PhotoTarget &target) {
  return {e.seal.substr(0,32),target.id,e.seal,e.id,e.created};
}
void test(const S &dir) {
  auto path=dir+"/linked.db";
  S backup,ep,old;
  FileService::Key key{};
  key[0]=42;
  unsigned card=17;
  FileService sd(dir+"/SNAPS",key,[&] {return card==17;});
  assert(sd.begin());
  FileEntry a,b,c;
  unsigned counter=0;
  for (auto *e : {&a,&b,&c}) {
    e->kind=FileKind::Photo;
    e->width=224;e->height=168;
    e->title="Pikoo";
    e->created = 1800000000 + counter*86400;
    assert(sd.save(*e,S("\xff\xd8")+std::to_string(++counter)+"\xff\xd9"));
  }
  PhotoTarget frozen;
  {
    SqlMemory db;
    assert(db.open(path.c_str(),true));
    FamilyStore family(nullptr);
    assert(family.attach([&](StoreOp &q){return db.run(q);}));
    MemoryManager m(family);
    m.begin(16000,true);
    m.allow_links(true);
    m.addressed("你好");
    assert(!m.photo_target());
    m.addressed("我们一起搭城堡");
    auto fragment=parse(R"({"delta":"《城堡》。我们搭好了高塔，下一步是加吊桥。","start_ms":0,"end_ms":1000})");
    m.transcript(fragment.get(),101);
    m.queued(9,16000,true,105);
    assert(!m.photo_target());
    m.played(9,0,1500);
    assert(m.photo_target());
    frozen=*m.photo_target();
    ep=frozen.id;
    assert(frozen.turn && frozen.revision==1 && family.episodes().size()==1);
    m.addressed("改玩纸飞机吧");
    assert(!m.photo_target());
    m.addressed("接着搭城堡");
    assert(m.photo_target() && m.photo_target()->id==ep);
    m.interrupt();
    assert(!m.photo_target());
    m.addressed("记住我不吃辣");
    assert(!m.photo_target());
    m.stop();
    PhotoLinks pending;
    assert(pending.enqueue({entry(b,frozen),frozen,17,2}));
    assert(!pending.enqueue({entry(b,frozen),frozen,17,2}));
    assert(pending.enqueue({entry(a,frozen),frozen,17,1}));
    assert(!family.photo(a.seal,a.id).revision);
    // An unrelated explicit change cannot destroy a pending link.
    assert(family.call("x","memory_save",R"({"value":"蓝色"})").find("saved")!=S::npos);
    auto memory=family.maintenance("list");
    auto listing=parse(memory);
    auto id=text(cJSON_GetArrayItem(field(listing.get(),"entries"),0),"id");
    assert(!id.empty() && family.maintenance("forget "+id).find("error")==S::npos);
    assert(family.maintenance("list").find(id)==S::npos);
    auto current=family.episodes().front();
    current.progress="吊桥装好了";
    assert(family.put_episode(current) && current.revision==2);
    int ok=0,skipped=0;
    auto tick=[&] {
      pending.tick(family,[&](unsigned id){return id==card;},[&](auto &,bool result){
        if (result) ++ok; else ++skipped;
      });
    };
    tick();tick();
    assert(ok==2 && !skipped && pending.count()==0);
    assert(family.link_photo(entry(b,frozen),frozen.revision)); // duplicate acknowledgment
    auto collision=entry(c,frozen);
    collision.photo_uid=entry(b,frozen).photo_uid;
    assert(!family.link_photo(collision,1));
    assert(!family.link_photo(entry(c,frozen),3)); // future revision
    assert(pending.enqueue({entry(c,frozen),frozen,17,3}));
    card=19;tick();card=17;
    assert(skipped==1);
    assert(pending.enqueue({entry(c,frozen),frozen,17,4}));
    pending.cancel(c.seal);
    tick();
    assert(skipped==2);
    assert(pending.enqueue({entry(c,frozen),frozen,17,5}));
    assert(family.maintenance("auto off").find("\"ok\":true")!=S::npos && !family.automatic());
    assert(family.maintenance("auto on").find("\"ok\":true")!=S::npos && family.automatic());
    tick();
    assert(skipped==3 && pending.count()==0 && family.photo(c.seal,c.id).id.empty());
    for (auto *e : {&a,&b}) {
      auto row=family.photo(e->seal,e->id);
      assert(row.id==ep && row.photo_uid.empty() && row.revision==2);
      assert(family.photo(e->seal,e->id+1).id.empty());
    }
    assert(family.photo(c.seal,a.id).id.empty());
    assert(family.episodes().size()==1 && family.episodes()[0].revision==2);
    Episode picked;
    auto context=family.recall("上次拍了什么",false,&picked);
    assert(picked.id.empty() && context.find("activity_only")!=S::npos &&
           context.find("城堡")!=S::npos && context.find("not analyzed")!=S::npos &&
           context.find(a.seal)==S::npos && context.find(ep)==S::npos);
    for (auto day:{a.created,b.created,c.created}) {
      StoreOp day_photos(StoreOp::Episodes);
      day_photos.key="photos"; day_photos.day=day;
      assert(db.run(day_photos) && day_photos.rows.size()==(day==c.created ? 0 : 1));
    }
    StoreOp children(StoreOp::PhotosOf);
    children.key=ep;
    assert(db.run(children) && children.links.size()==2);
    StoreOp check(StoreOp::Check),out(StoreOp::Export);
    assert(db.run(check) && check.schema==4 && check.photo_links==2);
    assert(db.run(out) && out.base.rfind("PIKOO4\n",0)==0 &&
           out.base.find("image/jpeg")==S::npos && out.base.find("改玩纸飞机")==S::npos);
    backup=out.base;
    auto first=backup.find("{\"photo_uid\":");
    assert(first!=S::npos);
    old=backup.substr(0,first);
    old[5]='3';
    StoreOp restore(StoreOp::Restore);
    for(auto tail:{backup.substr(first),S("{}\n")}) {
      restore.base=backup+tail;
      assert(!db.run(restore) && db.run(check) && check.photo_links==2);
    }
    for (auto pair : {std::make_pair(S("\"episode_id\":\"")+ep+"\"",S("\"episode_id\":\"ep_98765\"")),
                      std::make_pair(S("\"file_seal\":\""),S("\"file_seal\":\"!")),
                      std::make_pair(S("\"captured_at\":"),S("\"extra\":2,\"captured_at\":"))}) {
      restore.base=backup;
      restore.base.replace(restore.base.find(pair.first,first),pair.first.size(),pair.second);
      assert(!db.run(restore) && db.run(check) && check.photo_links==2);
    }
    restore.base=backup;
    assert(db.run(restore));
  }
  {
    SqlMemory db;
    assert(db.open(path.c_str(),false));
    FamilyStore f(nullptr);
    assert(f.attach([&](StoreOp &op){return db.run(op);}));
    auto e=f.photo(a.seal,a.id);
    assert(e.id==ep);
    assert(!f.unlink_photo(ep,1,a.seal,a.id));
    assert(f.unlink_photo(ep,2,a.seal,a.id));
    S data;
    assert(sd.read(a,data) && f.photo(a.seal,a.id).id.empty());
    assert(f.photo(b.seal,b.id).id==ep && f.episodes().size()==1);
    assert(sd.erase(a) && sd.read(b,data));
    auto duplicate=e;
    duplicate.id.clear();
    duplicate.goal="另一个目标";
    assert(f.put_episode(duplicate));
    f.focus(e.id);
    MemoryManager manager(f);
    manager.begin(16000,true);
    manager.allow_links(true);
    manager.addressed("继续搭城堡");
    assert(!manager.photo_target());
    assert(f.erase_episode(ep,e.revision));
    assert(f.photo(b.seal,b.id).id.empty() && sd.read(b,data));
    assert(!f.link_photo(entry(c,frozen),1));
    StoreOp check(StoreOp::Check),restore(StoreOp::Restore);
    assert(db.run(check) && check.photo_links==0);
    restore.base=old;
    assert(db.run(restore) && db.run(check) && check.episodes==1 && check.photo_links==0);
  }
  // Recreate exactly the old on-disk tables, including an interrupted
  // attempt. A reboot must either see v3 or the complete v4 schema.
  sql(path, "DROP TABLE episode_photos; UPDATE metadata SET version=3;"
            "PRAGMA user_version=3; BEGIN IMMEDIATE; UPDATE metadata SET version=4;"
            "CREATE TABLE episode_photos(failed);PRAGMA user_version=4;");
  {
    SqlMemory upgraded;
    assert(upgraded.open(path.c_str(),false));
    StoreOp out(StoreOp::Export),restore(StoreOp::Restore);
    assert(upgraded.run(out) && out.base.substr(7)==old.substr(7));
    restore.base=backup;
    assert(upgraded.run(restore));
  }
  sql(path,"UPDATE episode_photos SET episode_id='ep_98765'");
  {
    SqlMemory corrupted;
    assert(corrupted.open(path.c_str(),false));
    StoreOp check(StoreOp::Check),out(StoreOp::Export);
    assert(!corrupted.run(check) && !corrupted.run(out) && out.base.empty());
  }
  puts("PASS: K2 photos, ordinary episodes, unambiguous resumption, reverse receipts, v3 upgrade, v4 backup, corrupt links and unlink vs forget");
}
} // namespace moments_test
