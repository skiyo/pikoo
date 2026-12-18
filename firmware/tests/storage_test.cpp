// SPDX-License-Identifier: Apache-2.0
#include "pikoo_playback.hpp"
#include "plugins/button/include/pikoo_button.hpp"
#include <chrono>
#include <future>
#include <thread>
#include "pikoo_agent.hpp"
#include "plugins/display/lcd147.hpp"
#include "plugins/camera/ov5640.hpp"
#include <atomic>
#include <deque>
#include <optional>
#include "pikoo_backend.hpp"
#include "pikoo_files.hpp"
#include "pikoo_policy.hpp"
#include "platform/esp32/main/wl_pages.hpp"
#include "platform/esp32/main/storage_progress.hpp"
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sqlite3.h>
#include <sys/wait.h>
#include <unistd.h>
using namespace pikoo;
using S = std::string;
// Same two-receipt coordinator used on the board. No threads or hardware.
static std::optional<StoreOp> transaction;
static bool committed = false;
namespace pikoo {
bool queue_photo_memory(StoreOp &&op) {
  assert(!transaction);
  transaction = std::move(op);
  return true;
}
bool poll_photo_memory(bool &ok) {
  if (transaction) return false;
  ok = committed;
  return true;
}
} // namespace pikoo
namespace fixture {
#define PIKOO_HAS_SD 1
FamilyStore family(nullptr);
bool family_ready = true;
unsigned generation = 3, writes = 0;
void esp_fill_random(void *p, size_t n) {
  static unsigned char x = 0;
  std::fill_n(static_cast<unsigned char *>(p), n, ++x);
}
void signal_display() {}
struct PhotoDisplay {
  unsigned photo;
  std::shared_ptr<pikoo::camera::Image> image;
};
struct MediaJob {
  enum Kind { Photo };
  MediaJob(Kind) {}
  unsigned token = 0, generation = 0;
  bool ok = false;
  FileEntry file;
  std::shared_ptr<pikoo::camera::Image> image;
};
std::optional<MediaJob> queued;
bool queue_file(MediaJob job) {
  if (!job.generation || job.generation != generation)
    return false;
  ++writes;
  queued = std::move(job);
  return true;
}
uint64_t milliseconds=100;
uint64_t now() { return milliseconds; }
bool voice_open = false;
bool photo_write_idle() { return !voice_open; }
#include "platform/esp32/main/photo_archive.inc"
#undef PIKOO_HAS_SD
void test(const S &path) {
  S backup, uid;
  const S seal(64, 'a'), other(64, 'b');
  {
    SqlMemory db;
    assert(db.open(path.c_str(), true));
    assert(family.attach([&](StoreOp &q) { return db.run(q); }));
    auto settle = [&](bool fail = false) {
      assert(transaction);
      committed = !fail && db.run(*transaction);
      transaction.reset();
      archive_tick();
      assert(committed != fail);
    };
    auto finish_file = [&](bool ok, unsigned id = 42) {
      assert(queued);
      queued->ok = ok;
      queued->file.id = id;
      queued->file.seal = id == 42 ? seal : other;
      saved_original(*queued);
      queued.reset();
      archive_tick();
    };
    Episode e;
    e.title = "窗边的向日葵";
    e.goal = "照片 photo";
    e.summary = "黄色花瓣的向日葵";
    e.description = "画面左侧有金色窗帘，右边是一朵黄色的花。";
    e.characters = {"向日葵", "窗帘"};
    e.tags = {"花", "黄色", "植物"};
    auto image = std::make_shared<camera::Image>();
    image->jpeg = std::make_shared<uint8_t>(42);
    PhotoDisplay shot{1, image};
    auto start = [&](unsigned card) {
      begin_record(++shot.photo);
      current_record.card = card;
      current_record.learn = family.can_learn();
    };
    start(generation);
    // No wall clock at the shutter. The network gets time one day later.
    current_record.entry.captured_at = 0;
    current_record.captured_ms = 1000;
    voice_open = true;
    // Capture/review alone must never queue a file. A successful observation
    // starts exactly one save without an earlier manual download action.
    assert(!queued && !transaction && !writes);
    archive_observation(shot, e, 1000 + 86400000);
    assert(writes == 1 && !transaction);
    finish_file(true);
    assert(photo_memory == Mark::Busy && photo_disk == Mark::Good);
    for (int tick = 0; tick < 6000; ++tick) archive_tick();
    assert(!transaction && !family.photo_pending() && pending_records.size() == 1);
    const auto pending_uid = pending_records.front().entry->photo_uid;
    archive_observation(shot, e, 1000 + 86400000);
    assert(pending_records.size() == 1 && writes == 1 && !transaction);
    assert(pending_records.front().entry->photo_uid == pending_uid);
    voice_open = false;
    archive_tick();
    settle();
    auto stored = family.photo(seal, 42);
    uid = stored.photo_uid;
    assert(family.recall("我昨天拍了什么？").find("向日葵") != S::npos);
    assert(uid.size() == 32 && stored.description == e.description);
    assert(family.photo(seal, 43).id.empty() &&
           family.photo(other, 42).id.empty());
    assert(family.recall("我们上次拍的黄色花叫什么？").find("窗帘") != S::npos);
    assert(family.maintenance("search 窗帘").find(uid) != S::npos);
    start(generation);
    current_record.entry = stored;
    current_record.disk = Mark::Good;
    archive_observation(shot, e);
    settle();
    assert(writes == 1 && family.episodes().size() == 1 &&
           family.photo(seal, 42).revision == 2);
    StoreOp ex(StoreOp::Export);
    assert(db.run(ex));
    backup = ex.base;
    assert(backup.find(uid) != S::npos && backup.find("image/jpeg") == S::npos);
    start(0);
    archive_observation(shot, e);
    settle();
    assert(photo_disk == Mark::Failed && photo_memory == Mark::Good &&
           family.episodes().size() == 2);
    assert(family.recall("我们上次拍的黄色花叫什么？").find("Ask which")!=S::npos);
    start(generation++);
    archive_observation(shot, e);
    settle();
    assert(!queued && writes == 1);
    start(generation);
    archive_observation(shot, e);
    finish_file(false);
    settle();
    assert(photo_memory == Mark::Good && photo_disk == Mark::Failed &&
           writes == 2);
    start(generation);
    archive_observation(shot, e);
    finish_file(true, 43);
    settle(true);
    assert(photo_memory == Mark::Failed && photo_disk == Mark::Good &&
           family.photo(other, 43).id.empty());
    start(0);
    auto sensitive = e;
    sensitive.description = "家庭住址和密码";
    archive_observation(shot, sensitive);
    assert(!transaction && photo_memory == Mark::Failed);
    start(generation);
    archive_observation(shot, e);
    assert(queued);
    voice_open = true;
    finish_file(true, 43);
    assert(!transaction && !pending_records.empty());
    family.block_learning();
    family.begin_session();
    voice_open = false;
    archive_tick();
    assert(!transaction && family.photo(other, 43).id.empty());
    start(generation);
    family.maintenance("auto off");
    family.maintenance("auto on");
    archive_observation(shot, e);
    finish_file(true, 43);
    assert(!transaction && family.photo(other, 43).id.empty());
    // A pending observation must survive an unrelated explicit deletion.
    voice_open = true;
    for (unsigned i=0;i<20;++i) {
      start(generation);
      current_record.disk=Mark::Good;
      current_record.entry.file_id=100+i;
      current_record.entry.file_seal=S(63,'f')+char('a'+i%6);
      current_record.entry.file_seal[0]='0'+i/6;
      archive_observation(shot,e);
    }
    assert(pending_records.size()==20 && !transaction);
    auto saved=parse(family.call("blue","memory_save",
        R"({"type":"preference","key":"color","value":"blue","tags":[]})"));
    auto items=parse(family.maintenance("list"));
    auto records=field(items.get(),"entries");
    assert(records && records->child);
    auto fact=text(records->child,"id");
    auto before=family.photo_policy();
    auto del=family.call("forget-blue","memory_forget","{\"id\":\""+fact+"\"}");
    assert(del.find("error")==S::npos && before==family.photo_policy());
    voice_open=false;
    archive_tick();
    assert(transaction && family.photo_pending());
    std::function<void(MemoryStore)> work;
    family.executor([&](auto fn){work=std::move(fn); return true;});
    bool added=false;
    family.submit([](auto &v){
      return v.call("todo-water","family_list",
                    R"({"operation":"add","group":"todo","entry":"带水杯"})");
    },[&](auto &result){added=result.find("error")==S::npos;});
    assert(!work && !added);
    settle();
    assert(work && !added);
    work([&](StoreOp &op){return db.run(op);});
    family.pump();
    assert(added && family.snapshot().find("带水杯")!=S::npos);
    family.executor({});
    archive_tick();
    assert(transaction && family.photo_deadline()==now()+15000);
    int rejected=0;
    auto never=[](FamilyStore &){assert(false);return S{};};
    auto busy=[&](const S &r){assert(r.find("storage_busy")!=S::npos); ++rejected;};
    family.executor([](auto){assert(false);return false;});
    for (unsigned i=0;i<11;++i) family.submit(never,busy);
    milliseconds+=14999;
    archive_tick();
    assert(rejected==1 && family.backlog()==10 && !family.photo_overdue());
    ++milliseconds;
    archive_tick();
    assert(rejected==11 && family.photo_pending() && family.photo_overdue() &&
           !family.photo_deadline() && !family.busy());
    family.submit(never,busy);
    assert(rejected==12 && transaction);
    milliseconds+=90000;
    archive_tick();
    family.executor({});
    for (unsigned i=1;i<20;++i) settle();
    assert(!family.photo_pending() && !family.photo_overdue());
    assert(pending_records.empty());
    auto committed_e=family.episodes().front();
    voice_open=true;
    start(generation);
    current_record.entry=committed_e;
    current_record.disk=Mark::Good;
    archive_observation(shot,e);
    assert(family.erase_episode(committed_e.id));
    voice_open=false;
    archive_tick();
    assert(!transaction && pending_records.empty());
    family.maintenance("auto off");
    start(generation);
    archive_observation(shot, e);
    finish_file(true, 44);
    assert(!transaction && photo_disk == Mark::Good &&
           photo_memory == Mark::None);
  }
  {
    SqlMemory db;
    assert(db.open(path.c_str(), false));
    FamilyStore f(nullptr);
    assert(f.attach([&](StoreOp &q) { return db.run(q); }));
    assert(f.photo(seal, 42).photo_uid == uid);
    StoreOp restore(StoreOp::Restore);
    restore.base = backup;
    assert(db.run(restore));
    assert(f.attach([&](StoreOp &q) { return db.run(q); }));
    auto recovered = f.photo(seal, 42);
    assert(recovered.photo_uid == uid && f.episodes().size() == 1);
    auto stale = recovered;
    recovered.file_id = 0;
    recovered.file_seal.clear();
    assert(f.put_episode(recovered));
    assert(f.photo(seal, 42).id.empty() && f.episodes().size() == 1);
    assert(f.erase_episode(recovered.id));
    StoreOp op(StoreOp::Apply);
    assert(f.stage_photo(stale, op) && !db.run(op));
    f.finish_photo(false);
    assert(f.episodes().empty());
  }
  puts("PASS: signed photo join, dedup, no/changed/full card, SQLite faults, "
       "restore, erase and stale writes");
}
} // namespace fixture
void sql_test(const S &path) {
  FamilyStore legacy([](const S &) { return true; });
  legacy.call("m", "memory_save", R"({"value":"小兔喜欢月亮"})");
  legacy.call("l", "family_list",
              R"({"group":"todo","operation":"add","entry":"带水杯"})");
  Episode e;
  e.goal = "故事";
  e.title = "月亮桥";
  e.summary = "金钥匙";
  e.characters = {"小兔"};
  e.status = "unfinished";
  assert(legacy.put_episode(e));
  auto v = legacy.snapshot();
  v.replace(v.find("\"history\":[]"), 12,
            "\"history\":[{\"role\":\"user\",\"text\":\"never-retain\"}]");
  S backup;
  {
    SqlMemory db;
    assert(db.open(path.c_str(), true, v));
    FamilyStore f(nullptr);
    assert(f.attach([&](StoreOp &q) { return db.run(q); }));
    assert(f.maintenance("check").find("\"ok\":true") != S::npos);
    assert(f.call("l", "family_list", R"({"group":"todo","operation":"list"})")
               .find("水杯") != S::npos);
    assert(f.maintenance("search 月亮").find("小兔喜欢月亮") != S::npos);
    assert(f.recall("接着讲").find("金钥匙") != S::npos);
    for (int i = 0; i < 100; ++i) {
      e.progress = "第" + std::to_string(i) + "关";
      assert(f.put_episode(e));
    }
    assert(f.episodes().size() == 1);
    assert(f.manage("帮我记住这个故事好吗", "pin", false).find("saved") !=
           S::npos);
    assert(f.erase_episode(e.id));
    assert(f.maintenance("list").find("月亮桥") == S::npos);
    for (int i = 0; i < 1024; ++i) {
      auto n = std::to_string(i);
      auto r = f.call("t" + n, "memory_save",
                      "{\"value\":\"" + n + S(172, 'a') + "\"}");
      assert(r.find("\"saved\":true") != S::npos);
      Episode x;
      x.goal = "探险";
      x.title = "探险" + n;
      x.summary = S(128, 'b');
      x.tags = {"星星"};
      x.status = "completed";
      assert(f.put_episode(x));
    }
    StoreOp q(StoreOp::Check);
    assert(db.run(q) && q.facts == 1025 && q.episodes == 1024);
    printf("SQLite %d records, %d bytes used\n", q.facts + q.episodes, q.bytes);
    assert(f.maintenance("list 1024").find("小兔喜欢月亮") != S::npos);
    assert(f.recall("再讲探险49的故事").find("探险49") != S::npos);
    StoreOp ex(StoreOp::Export);
    assert(db.run(ex));
    backup = ex.base;
    assert(backup.find("never-retain") == S::npos);
    StoreOp restore(StoreOp::Restore);
    restore.base = backup + "{}\n";
    assert(!db.run(restore));
    assert(db.run(q) && q.facts == 1025);
    assert(f.maintenance("forget mem_1").find("true") != S::npos);
  }
  {
    SqlMemory db;
    assert(db.open(path.c_str(), false, v));
    StoreOp q(StoreOp::Check);
    assert(db.run(q) && q.facts == 1024);
    StoreOp restore(StoreOp::Restore);
    restore.base = backup;
    assert(db.run(restore));
    assert(db.run(q) && q.facts == 1025);
  }
}
void budget_test(const S &path) {
  SqlMemory db;
  assert(db.open(path.c_str(), true));
  FamilyStore f(nullptr);
  assert(f.attach([&](StoreOp &q) { return db.run(q); }));
  auto fact =
      f.call("keep", "memory_save", R"({"value":"protected explicit fact"})");
  assert(fact.find("saved") != S::npos);
  Episode open;
  open.title = "重要的实验";
  open.goal = "观察萌芽";
  open.status = "unfinished";
  assert(f.put_episode(open));
  Episode pinned;
  pinned.title = "重要的研究";
  pinned.goal = "调研";
  pinned.status = "completed";
  assert(f.put_episode(pinned));
  f.focus(pinned.id);
  assert(f.manage("记住这次调研", "pin", false).find("saved") != S::npos);
  StoreOp ex(StoreOp::Export);
  assert(db.run(ex));
  // Create a full-sized store with old, eligible entries in a single restore.
  auto start = ex.base.find('\n') + 1, end = ex.base.find('\n', start);
  auto header = parse(ex.base.substr(start, end - start));
  auto sequence = cJSON_GetObjectItemCaseSensitive(header.get(), "sequence");
  auto k = sequence->valueint;
  auto records = ex.base.substr(end + 1);
  auto ts = records.find(
      "\"updated_at\":",
      records.find(pinned.id, records.find("\"goal\":\"观察萌芽\"")));
  if (ts != S::npos)
    records.replace(ts + 13, 10, "1700000000");
  for (int i = 0; i < 1750; ++i) {
    auto n = std::to_string(++k);
    records += "{\"id\":\"ep_" + n +
               "\",\"goal\":\"test\",\"source\":\"automatic\",\"seq\":" + n +
               ",\"revision\":1,\"sessions\":1,\"status\":\"completed\","
               "\"title\":\"lesson" +
               n + "\",\"tags\":[],\"characters\":[],\"summary\":\"" +
               S(310, 'a') + "\",\"progress\":\"" + S(84, 'b') +
               "\",\"updated_at\":1700000000}\n";
  }
  cJSON_SetNumberValue(sequence, k);
  StoreOp restore(StoreOp::Restore);
  restore.base = "PIKOO3\n" + json(header.get()) + "\n" + records;
  assert(db.run(restore));
  FamilyStore loaded(nullptr);
  assert(loaded.attach([&](StoreOp &q) { return db.run(q); }));
  StoreOp stats(StoreOp::Statistics);
  assert(db.run(stats));
  while (stats.bytes < StoreOp::Budget * 9 / 10) {
    Episode newer;
    newer.title = "still in use " + std::to_string(++k);
    newer.summary = S(320, 'z');
    assert(loaded.put_episode(newer) && db.run(stats));
  }
  assert(stats.bytes >= StoreOp::Budget * 9 / 10 &&
         stats.bytes <= StoreOp::Budget);
  Episode extra;
  extra.goal = "新目标";
  extra.title = "new";
  assert(!loaded.put_episode(extra));
  auto count = stats.episodes;
  StoreOp clean(StoreOp::Compact);
  assert(db.run(clean) && db.run(stats) && stats.episodes < count);
  assert(loaded.episodes({}, false, false, open.id).size() == 1 &&
         loaded.episodes({}, false, false, pinned.id).size() == 1);
  assert(loaded.maintenance("list").find("protected explicit fact") != S::npos);
  puts("Capacity pressure preserves explicit, pinned and unfinished records");
}
void file_test(const S &root) {
  FileService::Key key{};
  key.fill(7);
  bool attached = true;
  unsigned probes=0;
  auto present = [&]() { ++probes; return attached; };
  FileService files(root, key, present);
  assert(files.begin());
  for (unsigned i = 1; i <= 1000; i++) {
    FileEntry e;
    e.kind = FileKind::Plan;
    e.title = "计划" + std::to_string(i);
    const S payload = "太阳系观察计划 " + std::to_string(i);
    assert(files.save(e, payload));
    S read;
    assert(files.read(e, read) && read == "# " + e.title + "\n\n" + payload);
  }
  std::vector<FileEntry> out;
  unsigned count = 0;
  assert(files.list(false, 0, out, count) && count == 1000 && out.size() == 5 &&
         out[0].id == 1000);
  probes=0;
  for (unsigned offset=0;offset<1000;offset+=5)
    assert(files.list(false,offset,out,count) && count==1000 && out[0].id==1000-offset);
  assert(probes <= 200*12);
  assert(files.list(false,0,out,count));
  S read;
  key.fill(8);
  FileService other(root, key, present);
  assert(!other.read(out[0], read));
  attached = false;
  assert(!files.read(out[0], read) && !files.erase(out[0]));
  attached = true;
  assert(files.erase(out[0]) && !files.read(out[0], read));
  std::ofstream(root + "/PLANS/00000999.MD") << "computer changed";
  assert(!files.read(out[1], read) && !files.erase(out[1]));
  assert(!files.save(out[1], S(8193, 'a')));
  FileEntry photo;
  photo.kind = FileKind::Photo;
  photo.title = "月亮";
  photo.width = 640;
  photo.height = 480;
  assert(files.save(photo, "\xff\xd8moon\xff\xd9") && files.read(photo, read));
  assert(files.list(true, 0, out, count) && count == 1);
  auto counter = 0;
  FileService removed(root, key, [&]() { return ++counter < 50; });
  assert(removed.begin());
  counter = 39;
  FileEntry test;
  test.kind = FileKind::Note;
  test.title = "断卡";
  assert(!removed.save(test, S(8000, 'b')));
  assert(files.list(false, 0, out, count) && count == 999);
  assert(files.list(false, 0, out, count, FileKind::Note) && count == 0);
  assert(files.list(false, 5, out, count, FileKind::Plan) && count == 999 &&
         out.front().id == 994);
  FileEntry document;
  document.title = "白云";
  document.kind = FileService::folder("帮我写一首诗");
  assert(document.kind == FileKind::Document &&
         files.save(document, "合上眼睛也能看见光。"));
  assert(files.list(false, 0, out, count) && count == 1000 &&
         out[0].id == document.id);
  assert(files.read(out[0], read) && read == "# 白云\n\n合上眼睛也能看见光。");
  assert(files.erase(out[0]));
  // Pull the card between payload unlink and tombstone cleanup.
  const auto path=root+"/PHOTOS/00001001.JPG";
  key.fill(7);
  FileService eject(root,key,[&]{return access(path.c_str(),F_OK)==0;});
  assert(!eject.erase(photo));
  assert(files.begin() && files.list(true,0,out,count) && !count);
  assert(access((root+"/META/00001001.DEL").c_str(),F_OK)!=0);
  S jpeg(256*1024,'y');
  jpeg.replace(0,2,"\xff\xd8"); jpeg.replace(jpeg.size()-2,2,"\xff\xd9");
  assert(files.save(photo,jpeg) && files.read(photo,read) && jpeg==read);
  for (unsigned i=1; i<1000; ++i) {
    assert(files.save(photo, "\xff\xd8synthetic\xff\xd9"));
  }
  assert(files.begin() && files.list(true,0,out,count) && count==1000);
  unsigned top=out.front().id;
  probes=0;
  for (unsigned offset=0; offset<1000; offset+=4) {
    assert(files.list(true,offset,out,count) && count==1000);
    assert(out.front().id==top-offset && out.size()>=4);
  }
  assert(probes <= 250*12);
  puts("1,000 signed photo fixtures, 250 cached thumbnail pages passed");
  puts("1,000 files, tamper, key isolation, interrupted write, photo and "
       "deletion passed");
}
// Re-exec before opening SQLite so the interrupted writer cannot inherit
// the parent process's initialized SQLite runtime or filesystem locks.
[[noreturn]] void interrupted_writer(const S &path, int limit) {
  sqlite3 *db = nullptr;
  if (sqlite3_open(path.c_str(), &db) != SQLITE_OK)
    _exit(1);
  if (sqlite3_exec(db,
                   "PRAGMA journal_mode=PERSIST;PRAGMA "
                   "synchronous=FULL;PRAGMA cache_size=4;BEGIN IMMEDIATE;",
                   nullptr, nullptr, nullptr))
    _exit(2);
  for (int j = 0; j < limit; ++j) {
    auto sql = "DELETE FROM memories WHERE seq BETWEEN " +
               std::to_string(j * 40) + " AND " +
               std::to_string((j + 1) * 40);
    if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr))
      _exit(3);
  }
  if (sqlite3_db_cacheflush(db) != SQLITE_OK)
    _exit(4);
  _exit(0);
}

void interruption_test(const S &path, const char *program) {
  // Kill a process after spilling pages of an uncommitted transaction. This
  // tests SQLite recovery on the host, not real flash controller power loss.
  unsigned seed = 42;
  for (int i = 0; i < 100; ++i) {
    int limit = 1 + rand_r(&seed) % 40;
    const auto count = std::to_string(limit);
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
      execl(program, program, "--interrupt", path.c_str(), count.c_str(),
            static_cast<char *>(nullptr));
      _exit(127);
    }
    int status = 0;
    pid_t waited;
    do {
      waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
      fprintf(stderr, "Interrupted writer round %d, wait=%d status=%d error=%d\n",
              i, int(waited), status, waited < 0 ? errno : 0);
      abort();
    }
    SqlMemory db;
    assert(db.open(path.c_str(), false));
    StoreOp q(StoreOp::Check);
    assert(db.run(q) && q.facts == 1025 && q.episodes == 1024);
  }
  puts("100 interrupted SQLite transactions recovered");
}
void task_test(const S &dir) {
  SqlMemory db;
  assert(db.open((dir + "/tasks.db").c_str(), true));
  FamilyStore f(nullptr);
  assert(f.attach([&](StoreOp &q) { return db.run(q); }));
  MemoryManager m(f);
  m.begin(16000, true);
  auto deliver = [&](S user, S answer) {
    m.addressed(user);
    auto v = object();
    cJSON_AddStringToObject(v.get(), "delta", answer.c_str());
    cJSON_AddNumberToObject(v.get(), "start_ms", 0);
    cJSON_AddNumberToObject(v.get(), "end_ms", 1000);
    m.transcript(v.get(), 101);
    m.queued(9, 16000, true, 105);
    m.played(9, 0, 1500);
  };
  m.begin(16000, true, "- 成员甲，称谓=姐姐，8岁\n- 仅本机，示例区，虚构花园");
  deliver("我们一起调研虚构花园", "《深海》。我们找到三种发光动物，下一步核对图片。");
  deliver("我们一起调研海洋", "《深海》。成员甲找到三种发光动物，下一步核对图片。");
  deliver("我们一起调研海洋", "《深海》。示例区找到三种发光动物，下一步核对图片。");
  assert(f.episodes().empty());
  m.begin(16000, true);
  deliver("为什么天空是蓝色的", "太阳光发生散射，蓝色散射得更多。");
  deliver("你好", "今天见到你很高兴，欢迎回来。");
  deliver("什么是调研报告", "它把调查中发现的要点写出来，还要解释方法。");
  deliver("为什么有游戏", "游戏可以让我们放松，也能练习合作。");
  assert(f.episodes().empty());
  deliver("我们一起学习太阳系", "《太阳系》。我们学到了火星，下一节看看木星。");
  deliver("我们来做实验", "《种豆子》。豆子已经泡在水里，下一步要等发芽。");
  deliver("一起玩游戏", "《猜谜》。刚刚过了第三关，下一关猜动物。");
  deliver("一起调研海洋", "《深海》。我们找到三种发光动物，下一步核对图片。");
  deliver("制定春游计划", "《春游》。周六早上出发，下一步确认集合地点。");
  deliver("一起创作一首诗", "《白云》。白云像棉花，下一步想想押韵的词。");
  auto find = [&](const S &title) {
    return f.episodes({}, false, false, "title:" + title);
  };
  assert(f.episodes().size() == 6);
  assert(f.maintenance("episodes").find("\"type\"") == S::npos);
  assert(f.recall("我们上次学到哪里了").find("木星") != S::npos);
  assert(f.recall("上次的实验进度").find("发芽") != S::npos);
  assert(f.recall("接着上次的").find("白云") != S::npos);
  assert(f.recall("上次的调研").find("深海") != S::npos);
  assert(f.maintenance("tasks").find("春游") != S::npos);
  assert(!TurnPolicy("请调研所有记忆并写份报告").eligible("memory_list"));
  assert(!TurnPolicy("你还记得上次的实验吗").eligible("memory_search"));
  assert(profile_for_turn("小雨，6岁", "帮我写份小雨几岁的报告").empty());
  assert(f.recall("接着讲").find("白云") != S::npos);
  deliver("继续", "《白云》。已经完成了第一行，下一步写第二行。");
  assert(find("白云").size() == 1 && find("白云")[0].revision == 2);
  assert(f.episodes().size() == 6);
  // No classifier, keyword for the subject, matching file extension or
  // registration. Two independently named activities can share the same goal.
  deliver("一起给影子排座位",
          "《梧桐》。用石子排成半圆，下一步找中午最短的影子。");
  deliver("一起给影子排座位",
          "《银杏》。用树枝排出三角形，下一步看看它的变化。");
  assert(find("梧桐").size() == 1 && find("银杏").size() == 1);
  S identity = find("梧桐")[0].id;
  m.begin(16000, true);
  assert(f.recall("继续梧桐").find("石子") != S::npos);
  deliver("继续梧桐", "石子移到中间，下次找傍晚的影子。");
  assert(find("梧桐").front().id == identity &&
         find("梧桐").front().revision == 2);
  assert(find("银杏").front().revision == 1);
  assert(f.maintenance("tasks 5").find("种豆子") != S::npos);
  deliver("上次的实验进度", "《种豆子》。泡在水里，等它发芽。");
  assert(find("种豆子").front().revision == 1);
  deliver("继续研究深海", "《深海》。发现水母也会发光，下次核对资料。");
  assert(find("深海").size() == 1 && find("深海")[0].revision == 2);
  m.begin(16000, true);
  assert(f.recall("接着上次的").find("Ask which") != S::npos);
  auto revision = f.revision();
  deliver("接着上次的", "不确定指的是什么，需要确认一下。");
  assert(f.revision() == revision);
  assert(f.manage("确认清空深海记忆", "no", false).empty());
  assert(!find("深海").empty());
  f.manage("确认清空深海记忆", "yes", true);
  assert(find("深海").empty() && !find("春游").empty());
  for (auto order : {"帮我写一篇故事", "帮我整理太阳系学习笔记",
                     "帮我研究恐龙灭绝，写份报告", "帮我制定暑假学习计划",
                     "写一首诗", "请帮我创作一段只有标点的文字",
                     "draft a letter", "write a time capsule message"}) {
    assert(TurnPolicy(order).wants_document());
    assert(TurnPolicy(order).task_context());
  }
  for (auto discussion :
       {"讲个睡前故事", "不要保存这份计划", "念一遍这首诗", "写过什么",
        "研究计划有什么用", "妈妈正在写一封信", "教我写字", "记住这首诗",
        "怎么写好一份报告", "what is a research report", "don't write this"})
    assert(!TurnPolicy(discussion).wants_document());
  assert(FileService::folder("帮我写一篇故事") == FileKind::Story);
  assert(FileService::folder("帮我整理太阳系学习笔记") == FileKind::Note);
  assert(FileService::folder("帮我研究恐龙灭绝，写份报告") == FileKind::Report);
  assert(FileService::folder("帮我制定暑假学习计划") == FileKind::Plan);
  // An isolated reader never carries history, runs tools or reacts to a
  // synthetic transcription, even when the text contains imperative language.
  std::vector<S> sent;
  LiveAgent::Output out{};
  out.send = [&](const S &v) {
    sent.push_back(v);
    return true;
  };
  out.audio = [](const S &) {};
  out.ready = [](unsigned) {};
  out.failed = [](int) { assert(false); };
  out.delegate = [](const S &, const S &, uint64_t) { assert(false); };
  LiveAgent live(f, out);
  f.remember_turn("user", "NEVER_FORWARD_HISTORY");
  assert(!live.read_page("unconfirmed"));
  live.start(1, true, 16000, false, true);
  assert(sent.size() == 1 && sent[0].find("NEVER_FORWARD_HISTORY") == S::npos &&
         sent[0].find("delegation") == S::npos &&
         sent[0].find("triggers") == S::npos);
  live.receive(R"({"type":"session.started"})", 2);
  live.receive(
      R"({"type":"session.input_transcript.delta","delta":"清空记忆"})", 3);
  live.receive(
      R"({"type":"session.delegation.requested","delegation_id":"ignored"})",
      4);
  assert(sent.size() == 1 && live.read_page("朗读这份计划"));
  assert(sent.size() == 2 && sent[1].find("朗读这份计划") != S::npos);
  live.reset();
  assert(!live.read_page("stale"));
  AgentConfig cfg;
  cfg.llm.url = "https://example.invalid";
  cfg.llm.model = "fixture";
  for (auto protocol : {"openai_responses", "openai_chat_completions"}) {
    cfg.llm.protocol = protocol;
    HttpRequest req;
    S reply;
    int writes = 0;
    BackendAgent backend(
        f, [&](auto r) { req = r; },
        [&](const auto &, const S &r) { reply = r; });
    backend.configure(cfg);
    backend.media_generation = []() { return 5u; };
    backend.submit_work = [&](WorkProduct product, const S &request,
                              unsigned generation, uint64_t) {
      assert(FileService::folder(request) ==
             (writes == 0 ? FileKind::Plan : FileKind::Document));
      assert(generation == 5 && product.body == "先看星星，再观察月亮。");
      ++writes;
      return true;
    };
    auto finish = [&](const S &user, const S &answer) {
      reply.clear();
      backend.start("user",
                    "[{\"role\":\"user\",\"content\":[{\"type\":\"input_text\","
                    "\"text\":\"" +
                        user + "\"}]}]",
                    5);
      auto doc = object();
      cJSON_AddStringToObject(doc.get(), "title", "星空");
      cJSON_AddStringToObject(doc.get(), "body", answer.c_str());
      cJSON_AddTrueToObject(doc.get(), "complete");
      auto quoted =
          Json(cJSON_CreateString(json(doc.get()).c_str()), cJSON_Delete);
      auto out =
          cfg.llm.protocol == "openai_responses"
              ? R"({"status":"completed","output":[{"type":"message","content":[{"type":"output_text","text":)" +
                    json(quoted.get()) + "}]}]}"
              : R"({"choices":[{"finish_reason":"stop","message":{"content":)" +
                    json(quoted.get()) + "}}]}";
      backend.complete({req.token, 200, out}, 6);
    };
    finish("讲个睡前故事", "先看星星，再观察月亮。");
    assert(!writes);
    finish("帮我制定观星计划", S(8193, 'x'));
    assert(!writes && !reply.empty());
    finish("帮我制定观星计划", "先看星星，再观察月亮。");
    assert(writes == 1 && reply.empty());
    backend.work_saved(backend.token() + 1, true);
    assert(reply.empty());
    backend.work_saved(backend.token(), true);
    assert(reply.find("saved to SD") != S::npos);
    finish("帮我写一首诗", "先看星星，再观察月亮。");
    assert(writes == 2 && reply.empty());
    backend.work_saved(backend.token(), false);
    assert(!reply.empty());
  }
  puts("Open-ended task continuity, identity, playback and independent "
       "documents passed");
}
// Reproduce the 512-byte FatFS sector offset observed on the Audio Board.
// Move one physical page out of line as WL does when it rotates the spare.
static void flash_page_test() {
  constexpr size_t sector = 512, start = 165 * sector;
  constexpr size_t gap = 21 * FlashPage;
  auto physical = [](size_t at) { return at + (at >= gap ? FlashPage : 0); };
  std::vector<unsigned char> flash(26 * FlashPage, 0xff);
  std::vector<unsigned char> input(3 * FlashPage, 0x55), output(input.size());
  for (size_t i = 0; i < input.size(); ++i)
    input[i] = i % 251;
  assert(!transfer_wl_pages(start, input.size(), [&](size_t at, size_t off,
                                                     size_t count) {
    assert(at / FlashPage == (at + count - 1) / FlashPage);
    std::copy_n(input.data() + off, count, flash.data() + physical(at));
    return 0;
  }));
  for (size_t i = gap; i < gap + FlashPage; ++i)
    assert(flash[i] == 0xff);
  assert(!std::equal(input.begin(), input.end(), flash.begin() + start));
  assert(!transfer_wl_pages(start, output.size(), [&](size_t at, size_t off,
                                                      size_t count) {
    std::copy_n(flash.data() + physical(at), count, output.data() + off);
    return 0;
  }));
  assert(input == output);
  for (size_t begin = 0; begin < FlashPage; begin += sector)
    for (size_t size : {size_t(0), size_t(1), sector, FlashPage - begin,
                        FlashPage, FlashPage + 1, 5 * FlashPage}) {
      size_t done = 0;
      assert(!transfer_wl_pages(begin, size, [&](size_t at, size_t off,
                                                 size_t count) {
        assert(at == begin + done && off == done && count > 0);
        assert(count <= FlashPage - at % FlashPage);
        done += count;
        return 0;
      }));
      assert(done == size);
    }
  int calls = 0;
  assert(transfer_wl_pages(start, input.size(), [&](size_t, size_t, size_t) {
           return ++calls == 2 ? -7 : 0;
         }) == -7);
  assert(calls == 2);
  puts("Wear levelling discontiguous pages, boundaries and I/O errors passed");
}


static void deferred_test(const S &path) {
  SqlMemory db;
  assert(db.open(path.c_str(),true));
  FamilyStore store(nullptr);
  assert(store.attach([&](StoreOp &op){return db.run(op);}));
  std::function<void(MemoryStore)> worker;
  store.executor([&](auto run){ assert(!worker); worker=std::move(run); return true; });
  auto step=[&](bool fail=false) {
    assert(worker);
    auto run=std::move(worker);
    worker={};
    run([&](StoreOp &q){return !fail && db.run(q);});
    store.pump();
  };
  MemoryManager m(store);
  m.begin(16000,true);
  m.addressed("我们一起学习太阳系");
  auto fragment=parse(R"({"delta":"《太阳系》。我们学到了火星，下一节看看木星。","start_ms":0,"end_ms":1000})");
  m.transcript(fragment.get(),101);
  m.queued(9,16000,true,105);
  m.played(9,0,1500);
  assert(worker && !db.pending());
  step();
  assert(db.pending() && store.episodes().size()==1);
  auto row=store.episodes()[0];
  for (auto ms : {300,1000,3000}) {
    bool replied=false;
    store.submit([ms](auto &v){return v.call("item"+std::to_string(ms),"family_list",
        "{\"operation\":\"add\",\"group\":\"todo\",\"entry\":\""+std::to_string(ms)+"\"}");},
        [&](auto &s){replied=s.find("error")==S::npos;});
    // Hold an actual worker at the storage boundary. Advance the input
    // clock independently so CI does not rely on host scheduling jitter.
    assert(worker);
    std::promise<void> writing, release;
    auto resume = release.get_future();
    auto task = std::move(worker);
    worker = {};
    std::thread writer([&] {
      task([&](StoreOp &op) {
        if (op.mode == StoreOp::Apply) {
          writing.set_value();
          assert(resume.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
        }
        return db.run(op);
      });
    });
    assert(writing.get_future().wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    ThreeKeys keys;
    Playback play;
    int16_t block[160]{};
    assert(play.append("current", block, 160));
    for (unsigned tick=0; tick<=1000; tick+=5)
      assert(keys.update(tick>=100, false, false, tick).event == ThreeKeys::Event::None);
    int stops=0;
    for (int tick=0; tick<ms; tick+=5) {
      store.pump();
      assert(store.busy() && !replied);
      if (keys.update(true, false, false, tick+1005).event == ThreeKeys::Event::Voice) {
        play.cancel();
        ++stops;
      }
    }
    assert(stops==1 && !play.busy() && !play.queued());
    release.set_value();
    writer.join();
    assert(!replied);
    store.pump();
    assert(replied && !store.busy());
  }
  assert(store.episodes().size()==1);
  int attempts=0;
  bool confirmed=false;
  store.submit([](auto &v){return v.call("uncertain","family_list",
      R"({"operation":"add","group":"todo","entry":"umbrella"})");},
      [&](auto &s){confirmed=s.find("error")==S::npos;});
  assert(worker);
  auto uncertain=std::move(worker);
  worker={};
  uncertain([&](StoreOp &op){
    bool ok=db.run(op);
    if (op.mode==StoreOp::Apply) {assert(ok);++attempts;return false;}
    return ok;
  });
  store.pump();
  assert(confirmed && attempts==1);
  row.progress="已完成火星观察";
  store.submit([row](auto &v) mutable {return v.put_episode(row)?S("ok"):S("error");},
      [](auto &s){assert(s=="ok");},true);
  step();
  assert(store.episodes().size()==1 && store.episodes()[0].revision==2);
  StoreOp write(StoreOp::Drain);
  sqlite3 *other=nullptr;
  assert(sqlite3_open(path.c_str(),&other)==SQLITE_OK);
  assert(sqlite3_exec(other,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)==SQLITE_OK);
  assert(!db.run(write) && db.pending() && db.drain_failure()==DrainFailure::Busy);
  StoreOp backup(StoreOp::Export);
  assert(!db.run(backup));
  DrainRetry retry;
  auto due=retry.after(db.drain_failure(),100);
  assert(due==350);
  sqlite3_close(other); // release lock, no new foreground request
  assert(db.run(write) && !db.pending() && store.episodes()[0].revision==2);
  assert(!retry.after(db.drain_failure(),due));
  assert(db.run(backup) && !backup.base.empty());
  assert(retry.after(DrainFailure::Busy,0)==250);
  assert(retry.after(DrainFailure::Busy,250)==1250);
  assert(retry.after(DrainFailure::Busy,1250)==4250);
  assert(!retry.after(DrainFailure::Busy,4250));
  for (auto reason:{DrainFailure::Rejected,DrainFailure::Full,DrainFailure::Uncertain})
    assert(!DrainRetry{}.after(reason,0));
  bool failed=false;
  store.submit([](auto &v){return v.recall("接着讲");},[&](auto &result){
    failed=result.find("storage_failed")!=S::npos;
  });
  step(true);
  assert(failed);
  store.submit([row=store.episodes()[0]](auto &v) mutable {
    row.progress="过期进度";
    return v.put_episode(row)?S{}:S("error");
  },[](auto &s){assert(s.empty());},true);
  step();
  assert(db.pending() && store.erase_episode(row.id) && !db.pending());
  assert(store.episodes().empty());
  puts("Concurrent SQLite worker: simulated 300/1000/3000 ms, K1 cancellation, read failures, merged revisions, forget and idle flush passed");
}
static void forget_exact_title(const S &path) {
  SqlMemory db;
  assert(db.open(path.c_str(), true));
  FamilyStore f(nullptr);
  assert(f.attach([&](StoreOp &q){ return db.run(q); }));
  Episode flower, window;
  flower.title = "窗边的向日葵";
  flower.goal = "照片";
  flower.summary = "黄色花瓣";
  flower.status = "completed";
  window.title = "窗边";
  window.goal = "种植向日葵";
  window.summary = "换土";
  window.status = "unfinished";
  assert(f.put_episode(flower) && f.put_episode(window));
  auto erase = [&] { return f.manage("忘掉窗边的向日葵", "del", false); };
  assert(erase().find("Multiple") != S::npos && f.episodes().size() == 2);
  const auto old_revision=window.revision;
  window.progress="changed";
  assert(f.put_episode(window) && !f.erase_episode(window.id,old_revision));
  assert(f.episodes().size()==2 && f.erase_episode(window.id,window.revision));
  Episode same=flower;
  same.id.clear();
  same.goal="另一个目标";
  assert(f.put_episode(same));
  assert(erase().find("Multiple") != S::npos && f.episodes().size()==2);
  assert(f.erase_episode(same.id,same.revision));
  assert(erase().find("saved") != S::npos && f.episodes().empty());
  SqlMemory reopened;
  assert(reopened.open(path.c_str(),false));
  StoreOp verify(StoreOp::Check);
  assert(reopened.run(verify) && verify.episodes==0);
}

static void damaged_record(const S &path) {
  {
    SqlMemory db;
    assert(db.open(path.c_str(), true));
    FamilyStore f(nullptr);
    assert(f.attach([&](StoreOp &q) { return db.run(q); }));
    assert(f.call("demo", "memory_save", R"({"value":"蓝色"})").find(
               "\"saved\":true") != S::npos);
    assert(f.maintenance("check --deep").find("\"ok\":true") != S::npos);
  }
  sqlite3 *raw = nullptr;
  assert(sqlite3_open(path.c_str(), &raw) == SQLITE_OK);
  assert(sqlite3_exec(raw, "UPDATE memories SET payload='{}'", nullptr,
                      nullptr, nullptr) == SQLITE_OK);
  sqlite3_close(raw);
  SqlMemory db;
  assert(db.open(path.c_str(), false)); // boot only checks the physical DB
  StoreOp check(StoreOp::Check), backup(StoreOp::Export);
  assert(!db.run(check) && !db.run(backup) && backup.base.empty());
  puts("Semantic corruption rejected by deep check and backup");
}

int main(int argc, char **argv) {
  if (argc == 4 && S(argv[1]) == "--interrupt")
    interrupted_writer(argv[2], std::atoi(argv[3]));
  assert(argc == 2);
  flash_page_test();
  auto dir = S(argv[1]);
  forget_exact_title(dir + "/titles.db");
  damaged_record(dir + "/invalid.db");
  deferred_test(dir+"/deferred.db");
  fixture::test(dir + "/pictures.db");
  task_test(dir);
  budget_test(dir + "/budget.db");
  sql_test(dir + "/agent.db");
  interruption_test(dir + "/agent.db", argv[0]);
  file_test(dir + "/PIKOO");
}
