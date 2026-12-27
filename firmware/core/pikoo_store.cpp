// SPDX-License-Identifier: Apache-2.0
#include "pikoo_agent.hpp"
#include <algorithm>
#include <cstring>
#include <ctime>
#include <sqlite3.h>
#include <set>

namespace pikoo {
namespace {
using S = std::string;
using Op = StoreOp;

bool exec(sqlite3 *db, const char *sql) {
  return sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}
struct Stmt {
  sqlite3_stmt *p = nullptr;
  Stmt(sqlite3 *db, const S &sql, std::initializer_list<S> args = {}) {
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &p, nullptr) != SQLITE_OK)
      return;
    int i = 0;
    for (auto &a : args)
      if (sqlite3_bind_text(p, ++i, a.c_str(), int(a.size()),
                            SQLITE_TRANSIENT) != SQLITE_OK) {
        sqlite3_finalize(p);
        p = nullptr;
        break;
      }
  }
  ~Stmt() { sqlite3_finalize(p); }
  Stmt(const Stmt &) = delete;
  int step() { return p ? sqlite3_step(p) : SQLITE_ERROR; }
  S col(int i = 0) {
    const auto *v = sqlite3_column_text(p, i);
    return v ? S(reinterpret_cast<const char *>(v), sqlite3_column_bytes(p, i))
             : S{};
  }
};
S scalar(sqlite3 *db, const S &sql) {
  Stmt s(db, sql);
  return s.step() == SQLITE_ROW ? s.col() : "";
}
int number(sqlite3 *db, const S &sql) {
  Stmt s(db, sql);
  return s.step() == SQLITE_ROW ? sqlite3_column_int(s.p, 0) : -1;
}
bool change(sqlite3 *db, const S &sql, std::initializer_list<S> args) {
  Stmt s(db, sql, args);
  return s.step() == SQLITE_DONE;
}
struct Transaction {
  sqlite3 *db;
  bool active;
  DrainFailure *failure;
  bool committing = false;
  explicit Transaction(sqlite3 *d, DrainFailure *report=nullptr)
      : db(d), active(exec(d, "BEGIN IMMEDIATE")), failure(report) {}
  ~Transaction() {
    const int code = failure ? (sqlite3_errcode(db) & 255) : 0;
    if (active && !sqlite3_get_autocommit(db)) exec(db, "ROLLBACK");
    if (!failure) return;
    if (!sqlite3_get_autocommit(db)) *failure = DrainFailure::Uncertain;
    else if (code == SQLITE_BUSY || code == SQLITE_LOCKED)
      *failure = DrainFailure::Busy; // lock denied or rollback finished
    else if (code == SQLITE_FULL) *failure = DrainFailure::Full;
    else if (committing) *failure = DrainFailure::Uncertain;
  }
  bool commit() {
    committing = true;
    if (!active || !exec(db, "COMMIT")) return false;
    failure = nullptr;
    active = false;
    return true;
  }
};
constexpr char schema[] = R"SQL(
CREATE TABLE metadata(id INTEGER PRIMARY KEY CHECK(id=1), version INTEGER NOT NULL, header TEXT NOT NULL);
CREATE TABLE memories(seq INTEGER PRIMARY KEY, id TEXT NOT NULL UNIQUE, kind TEXT NOT NULL, payload TEXT NOT NULL);
CREATE TABLE episodes(seq INTEGER PRIMARY KEY, id TEXT NOT NULL UNIQUE, goal TEXT NOT NULL, state TEXT NOT NULL, payload TEXT NOT NULL);
CREATE INDEX by_progress ON episodes(state,seq);
CREATE INDEX by_goal ON episodes(goal,seq);
CREATE INDEX by_type ON memories(kind,seq);
CREATE TABLE topics(id TEXT PRIMARY KEY, sessions INTEGER NOT NULL) WITHOUT ROWID;
CREATE TABLE tags(tag TEXT PRIMARY KEY) WITHOUT ROWID;
CREATE TABLE record_tags(id TEXT, tag TEXT, PRIMARY KEY(id,tag)) WITHOUT ROWID;
CREATE INDEX by_topic ON record_tags(tag,id);
CREATE TABLE items(list TEXT, position INTEGER, entry TEXT NOT NULL, PRIMARY KEY(list,position)) WITHOUT ROWID;
CREATE TABLE operations(position INTEGER PRIMARY KEY, receipt TEXT NOT NULL);
)SQL";
void rank_func(sqlite3_context *ctx, int, sqlite3_value **a) {
  auto x = sqlite3_value_text(a[0]), y = sqlite3_value_text(a[1]);
  if (!x || !y) {
    sqlite3_result_error(ctx, "invalid record", -1);
    return;
  }
  sqlite3_result_int(ctx, rank_record(reinterpret_cast<const char *>(x),
                                      reinterpret_cast<const char *>(y),
                                      sqlite3_value_int(a[2])));
}
bool read_rows(Stmt &s, Op &q) {
  int rc;
  while ((rc = s.step()) == SQLITE_ROW) {
    auto v = s.col();
    if (v.empty())
      return false;
    q.rows.push_back(std::move(v));
  }
  return rc == SQLITE_DONE;
}
bool base(sqlite3 *db, S &out, bool old=false) {
  auto o =
      parse(scalar(db, old ? "SELECT header FROM metadata WHERE version=3 AND id=1"
                           : "SELECT header FROM metadata WHERE version=4 AND id=1"));
  if (!o)
    return false;
  for (auto k : {"shopping", "todo", "calls"}) {
    cJSON_DeleteItemFromObjectCaseSensitive(o.get(), k);
    auto a = cJSON_AddArrayToObject(o.get(), k);
    const bool calls = !strcmp(k, "calls");
    Stmt rows(db, calls ? "SELECT receipt FROM operations ORDER BY position"
                        : "SELECT entry FROM items WHERE list='" + S(k) +
                              "' ORDER BY position");
    int rc;
    while ((rc = rows.step()) == SQLITE_ROW) {
      auto v = rows.col();
      auto item =
          calls ? parse(v) : Json(cJSON_CreateString(v.c_str()), cJSON_Delete);
      if (!item || !cJSON_AddItemToArray(a, item.get()))
        return false;
      item.release();
    }
    if (rc != SQLITE_DONE)
      return false;
  }
  out = json(o.get());
  return !out.empty();
}
bool set_base(sqlite3 *db, const S &raw, const S &previous) {
  auto o = parse(raw);
  auto old = parse(previous);
  if (!o || !cJSON_IsNumber(field(o.get(), "sequence")))
    return false;
  for (auto k : {"shopping", "todo", "calls"}) {
    auto a = field(o.get(), k);
    if (!cJSON_IsArray(a) || cJSON_GetArraySize(a) > 32)
      return false;
    if (!old || !cJSON_Compare(a, field(old.get(), k), true)) {
      bool calls = !strcmp(k, "calls");
      if (!(calls ? exec(db, "DELETE FROM operations")
                  : change(db, "DELETE FROM items WHERE list=?", {k})))
        return false;
      int i = 0;
      for (auto r = a->child; r; r = r->next) {
        auto offset = std::to_string(i++);
        if (calls) {
          if (!change(db, "INSERT INTO operations VALUES(?,?)",
                      {offset, json(r)}))
            return false;
        } else if (!cJSON_IsString(r) ||
                   !change(db, "INSERT INTO items VALUES(?,?,?)",
                           {k, offset, r->valuestring}))
          return false;
      }
    }
    cJSON_DeleteItemFromObjectCaseSensitive(o.get(), k);
  }
  return change(db, "INSERT OR REPLACE INTO metadata VALUES(1,4,?)",
                {json(o.get())});
}
bool remove_record(sqlite3 *db, const S &id) {
  return (id.rfind("ep_",0)!=0 ||
          change(db,"DELETE FROM episode_photos WHERE episode_id=?",{id})) &&
         change(db,
                id.rfind("ep_", 0) == 0 ? "DELETE FROM episodes WHERE id=?"
                                        : "DELETE FROM memories WHERE id=?",
                {id}) &&
         change(db, "DELETE FROM topics WHERE id=?", {id}) &&
         change(db, "DELETE FROM record_tags WHERE id=?", {id});
}
bool put(sqlite3 *db, const S &row, int seq, bool replacing) {
  if (!validate_store_row(row, seq))
    return false;
  auto r = parse(row);
  auto id = text(r.get(), "id"), kind = text(r.get(), "type");
  auto n = std::to_string(field(r.get(), "seq")->valueint);
  if (replacing && !change(db,"DELETE FROM record_tags WHERE id=?",{id}))
    return false;
  if (id.rfind("ep_", 0) == 0) {
    // Preserve link rows across ordinary episode revisions.
    if (replacing && field(r.get(),"photo_uid")) {
      Stmt conflict(db,"SELECT 1 FROM episode_photos WHERE episode_id=? OR photo_uid=? OR file_seal=? LIMIT 1",
                    {id,text(r.get(),"photo_uid"),text(r.get(),"file_seal")});
      if (conflict.step()!=SQLITE_DONE) return false;
    }
    if (!change(db, replacing ? "INSERT INTO episodes VALUES(?,?,?,?,?) ON CONFLICT(id) DO UPDATE "
                      "SET seq=excluded.seq,goal=excluded.goal,state=excluded.state,payload=excluded.payload"
                    : "INSERT INTO episodes VALUES(?,?,?,?,?)",
                {n, id, text(r.get(), "goal"), text(r.get(), "status"), row}))
      return false;
    if (!change(db, replacing ? "INSERT OR REPLACE INTO topics VALUES(?,?)" : "INSERT INTO topics VALUES(?,?)",
                {id, std::to_string(field(r.get(), "sessions")->valueint)}))
      return false;
  } else if (!change(db, replacing ? "INSERT INTO memories VALUES(?,?,?,?) ON CONFLICT(id) DO UPDATE "
                       "SET seq=excluded.seq,kind=excluded.kind,payload=excluded.payload"
                     : "INSERT INTO memories VALUES(?,?,?,?)",
                     {n, id, kind, row}))
    return false;
  for (auto k : {"tags", "characters"}) {
    auto values = field(r.get(), k);
    for (auto t = values ? values->child : nullptr; t; t = t->next)
      if (!change(db, "INSERT OR IGNORE INTO tags VALUES(?)",
                  {t->valuestring}) ||
          !change(db, "INSERT OR IGNORE INTO record_tags VALUES(?,?)",
                  {id, t->valuestring}))
        return false;
  }
  if (!replacing) {
    // Migration/restore validates every imported payload before committing.
    Stmt verify(db,
                id.rfind("ep_", 0) == 0
                    ? "SELECT payload FROM episodes WHERE id=?"
                    : "SELECT payload FROM memories WHERE id=?",
                {id});
    if (verify.step() != SQLITE_ROW || verify.col() != row)
      return false;
  }
  return true;
}
bool clean_tags(sqlite3 *db) {
  return exec(db, "DELETE FROM tags WHERE NOT EXISTS(SELECT 1 FROM record_tags "
                  "WHERE tag=tags.tag)");
}
int used(sqlite3 *db) {
  auto pages = number(db, "PRAGMA page_count"),
       free = number(db, "PRAGMA freelist_count");
  if (free < 0 || pages < free)
    return -1;
  return (pages - free) * 4096;
}
#include "memory/photo_links.inc"

bool header_ok(const S &raw) {
  FamilyStore legacy([](const S &) { return false; });
  if (!legacy.load(raw))
    return false;
  auto o = parse(raw);
  for (auto k : {"memory", "episodes", "history"})
    if (cJSON_GetArraySize(field(o.get(), k)))
      return false;
  for (auto v = o->child; v; v = v->next) {
    if (!v->string || field(o.get(), v->string) != v)
      return false;
    bool ok = false;
    for (auto k : {"version", "sequence", "memory_auto", "shopping", "todo",
                   "memory", "calls", "history"})
      ok |= !strcmp(v->string, k);
    if (!ok)
      return false;
  }
  for (auto r = field(o.get(), "calls")->child; r; r = r->next)
    for (auto k = r->child; k; k = k->next)
      if (!k->string || !cJSON_IsString(k) ||
          (strcmp(k->string, "id") && strcmp(k->string, "memory_id")))
        return false;
  return true;
}
// Maintenance and backup use the same bounded validation as restore.
// Do not build a database-sized JSON tree, even during a USB export.
bool validate_snapshot(sqlite3 *db, S *backup, bool old=false) {
  S header;
  if (number(db,"PRAGMA user_version") != (old ? 3 : 4) ||
      scalar(db, "PRAGMA quick_check") != "ok" || !base(db, header, old) ||
      !header_ok(header))
    return false;
  auto root = parse(header);
  const int seq = field(root.get(), "sequence")->valueint;
  // Verify derived tables in both directions. NULL comparisons must fail closed.
  if (number(db, R"SQL(SELECT count(*) FROM (
      SELECT id FROM topics WHERE id NOT IN (SELECT id FROM episodes)
      UNION ALL SELECT id FROM record_tags
        WHERE id NOT IN (SELECT id FROM episodes UNION ALL SELECT id FROM memories)
           OR tag NOT IN (SELECT tag FROM tags)
      UNION ALL SELECT tag FROM tags WHERE tag NOT IN (SELECT tag FROM record_tags)
      UNION ALL SELECT id FROM memories WHERE kind='experience' AND
        NOT EXISTS(SELECT 1 FROM episodes e WHERE e.id=json_extract(memories.payload,'$.key'))
      UNION ALL SELECT id FROM episodes GROUP BY json_extract(payload,'$.photo_uid')
        HAVING json_extract(payload,'$.photo_uid') IS NOT NULL AND count(*)>1
      UNION ALL SELECT id FROM episodes GROUP BY json_extract(payload,'$.file_seal')
        HAVING json_extract(payload,'$.file_seal') IS NOT NULL AND count(*)>1
    ))SQL") != 0)
    return false;
  S stream;
  if (backup) stream = (old ? "PIKOO3\n" : "PIKOO4\n") + header + "\n";
  size_t size = 8 + header.size();
  Stmt rows(db, R"SQL(SELECT id,seq,kind,'',payload,0 FROM memories UNION ALL
                       SELECT id,seq,goal,state,payload,
                         (SELECT sessions FROM topics t WHERE t.id=e.id) FROM episodes e)SQL");
  int rc;
  while ((rc = rows.step()) == SQLITE_ROW) {
    const auto row = rows.col(4);
    if (!validate_store_row(row, seq) || row.find('\n') != S::npos ||
        (size += row.size() + 1) > Op::TransferLimit)
      return false;
    auto data = parse(row);
    auto id = text(data.get(), "id");
    const bool episode = id.rfind("ep_", 0) == 0;
    const auto n = field(data.get(), "seq"), sessions = field(data.get(), "sessions");
    if (rows.col() != id || !n || n->valueint != sqlite3_column_int64(rows.p, 1) ||
        rows.col(2) != text(data.get(), episode ? "goal" : "type") ||
        rows.col(3) != text(data.get(), "status") ||
        (episode && (!sessions || sessions->valueint != sqlite3_column_int(rows.p, 5))))
      return false;
    std::set<S> expected;
    for (auto k : {"tags", "characters"}) {
      auto a = field(data.get(), k);
      for (auto t = a ? a->child : nullptr; t; t = t->next)
        expected.insert(t->valuestring);
    }
    Stmt tags(db, "SELECT tag FROM record_tags WHERE id=?", {id});
    int step;
    while ((step = tags.step()) == SQLITE_ROW)
      if (!expected.erase(tags.col())) return false;
    if (step != SQLITE_DONE || !expected.empty()) return false;
    if (backup) stream += row + "\n";
  }
  if (rc != SQLITE_DONE) return false;
  if (!old && !check_links(db,backup ? &stream : nullptr,size)) return false;
  if (backup) backup->swap(stream);
  return true;
}
} // namespace

SqlMemory::~SqlMemory() {
  if (db_)
    sqlite3_close(db_);
}
bool SqlMemory::open(const char *path, bool initialize, const S &legacy) {
  if (db_ || sqlite3_open_v2(path, &db_,
                             SQLITE_OPEN_READWRITE |
                                 (initialize ? SQLITE_OPEN_CREATE : 0),
                             nullptr) != SQLITE_OK)
    return false;
  if (!exec(db_, "PRAGMA page_size=4096;PRAGMA synchronous=FULL;"
                 "PRAGMA cache_size=-32;PRAGMA temp_store=MEMORY;PRAGMA "
                 "secure_delete=ON;") ||
      scalar(db_, "PRAGMA journal_mode=PERSIST") != "persist" ||
      number(db_, "PRAGMA synchronous") != 2 ||
      number(db_, "PRAGMA page_size") != 4096 ||
      number(db_, "PRAGMA max_page_count=384") != 384 ||
      sqlite3_create_function(db_, "pikoo_rank", 3,
                              SQLITE_UTF8 | SQLITE_DETERMINISTIC, nullptr,
                              rank_func, nullptr, nullptr) != SQLITE_OK)
    return false;
  if (initialize && number(db_, "PRAGMA user_version") == 0) {
    if (!load_backup(legacy, true))
      return false;
  }
  if (number(db_,"PRAGMA user_version")==3) {
    bool upgraded=false;
    {
      Transaction tx(db_);
      if (!tx.active || !validate_snapshot(db_,nullptr,true) ||
          number(db_,"SELECT count(*) FROM sqlite_master WHERE name='episode_photos'")!=0) return false;
      upgraded=exec(db_,photo_schema) &&
          exec(db_,"UPDATE metadata SET version=4 WHERE id=1 AND version=3") &&
          validate_snapshot(db_,nullptr) && tx.commit();
    }
    if (!upgraded) {
      // A full v3 database remains available for reads and export. Never
      // create a replacement database or run a partial migration.
      read_only_v3_=validate_snapshot(db_,nullptr,true);
      return read_only_v3_;
    }
  }
  Op check(Op::QuickCheck);
  return number(db_, "PRAGMA user_version") == 4 && run(check) &&
         exec(db_, "CREATE UNIQUE INDEX IF NOT EXISTS photo_uid ON episodes("
                   "json_extract(payload,'$.photo_uid')) WHERE "
                   "json_extract(payload,'$.photo_uid') IS NOT NULL;"
                   "CREATE UNIQUE INDEX IF NOT EXISTS photo_seal ON episodes("
                   "json_extract(payload,'$.file_seal')) WHERE "
                   "json_extract(payload,'$.file_seal') IS NOT NULL;");
}

bool SqlMemory::load_backup(const S &raw, bool initial) {
  // The portable v3/v4 backup is newline-delimited, one bounded JSON object
  // per record. Never materialize a 2 MiB cJSON tree.
  constexpr char prefix[] = "PIKOO3\n";
  const bool linked = raw.rfind("PIKOO4\n",0)==0;
  bool stream = linked || raw.rfind(prefix, 0) == 0;
  if (raw.size() > Op::TransferLimit || (!initial && raw.empty()))
    return false;
  auto start = stream ? raw.find('\n', sizeof(prefix) - 1) : S::npos;
  S header;
  Json legacy(nullptr, cJSON_Delete);
  if (stream) {
    if (start == S::npos || raw.back() != '\n')
      return false;
    header = raw.substr(sizeof(prefix) - 1, start - (sizeof(prefix) - 1));
  } else {
    FamilyStore v2([](const S &) { return false; });
    if (!raw.empty() && !v2.load(raw))
      return false;
    legacy = parse(v2.snapshot());
    if (!legacy)
      return false;
    auto clean = parse(v2.snapshot());
    cJSON_DeleteItemFromObjectCaseSensitive(clean.get(), "episodes");
    cJSON_DeleteItemFromObjectCaseSensitive(clean.get(), "memory");
    cJSON_AddArrayToObject(clean.get(), "memory");
    header = json(clean.get());
  }
  if (!header_ok(header))
    return false;
  auto root = parse(header);
  int seq = field(root.get(), "sequence")->valueint;
  Transaction tx(db_);
  if (!tx.active ||
      !(initial
            ? (exec(db_, schema) && exec(db_,photo_schema))
            : exec(db_,
                   "DELETE FROM episode_photos;DELETE FROM memories;DELETE FROM episodes;DELETE FROM tags;"
                   "DELETE FROM record_tags;DELETE FROM topics;")) ||
      !set_base(db_, header, {}))
    return false;
  int count = 0, photos = 0;
  if (stream) {
    while (++start < raw.size()) {
      auto end = raw.find('\n', start);
      if (end == S::npos || end - start > 8192) return false;
      auto row=raw.substr(start,end-start);
      if (linked && field(parse(row).get(),"episode_id")) {
        EpisodePhoto p;
        if (!link_data(row,p) || !insert_link(db_,p)) return false;
        ++photos;
      } else {
        if (photos || !put(db_, row, seq, false)) return false;
        ++count;
      }
      start = end;
    }
  } else {
    for (auto k : {"memory", "episodes"}) {
      auto a = field(legacy.get(), k);
      for (auto v = a ? a->child : nullptr; v; v = v->next) {
        if (!put(db_, json(v), seq, false))
          return false;
        ++count;
      }
    }
  }
  S verified;
  return number(db_, "SELECT (SELECT count(*) FROM memories)+(SELECT count(*) "
                     "FROM episodes)") == count &&
         base(db_, verified) && header_ok(verified) &&
         cJSON_Compare(root.get(), parse(verified).get(), true) &&
         number(db_,"SELECT count(*) FROM episode_photos")==photos &&
         validate_snapshot(db_,nullptr) && tx.commit();
}

// The private, memory-only TEMP table never participates in backups. It
// provides read-your-writes without touching the Flash journal during speech.
// Explicit changes and a pending row's removal commit together. A crash may
// leave a gap in the sequence but cannot revive a deleted draft.
bool SqlMemory::stage(const Op &q) {
  if (q.rows.size() != 1 || !q.clear.empty() || !q.erase.empty()) return false;
  auto next = parse(q.base), prev = parse(q.previous);
  auto seq = field(next.get(),"sequence"), old = field(prev.get(),"sequence");
  if (!cJSON_IsNumber(seq) || !cJSON_IsNumber(old) ||
      seq->valuedouble != old->valuedouble + 1 ||
      !validate_store_row(q.rows.front(),seq->valueint)) return false;
  auto record = parse(q.rows.front());
  const auto id = text(record.get(),"id");
  if (id.rfind("ep_",0) || !text(record.get(),"photo_uid").empty()) return false;
  S prior = logical_;
  if (prior.empty() && !base(db_,prior)) return false;
  auto header = parse(prior);
  if (!cJSON_Compare(prev.get(), header.get(), true)) return false;
  cJSON_SetNumberValue(cJSON_GetObjectItem(prev.get(),"sequence"),seq->valueint);
  if (!cJSON_Compare(prev.get(), next.get(), true)) return false;
  if (logical_.empty() && !exec(db_,
      "CREATE TEMP TABLE IF NOT EXISTS drafts(id TEXT PRIMARY KEY,seq INTEGER,"
      "goal TEXT,state TEXT,payload TEXT);"
      "CREATE TEMP VIEW IF NOT EXISTS current_episodes AS "
      "SELECT id,seq,goal,state,payload FROM drafts UNION ALL "
      "SELECT id,seq,goal,state,payload FROM episodes WHERE id NOT IN(SELECT id FROM drafts);"))
    return false;
  {
    Stmt count(db_,"SELECT count(*),coalesce(sum(length(CAST(payload AS BLOB))),0) FROM drafts WHERE id<>?",{id});
    if (count.step()!=SQLITE_ROW || sqlite3_column_int(count.p,0)>=Op::DraftLimit ||
        sqlite3_column_int(count.p,1)+q.rows.front().size()>Op::DraftKiB*1024) return false;
  }
  if (!change(db_,"INSERT OR REPLACE INTO drafts VALUES(?,?,?,?,?)",
              {id,std::to_string(seq->valueint),text(record.get(),"goal"),
               text(record.get(),"status"),q.rows.front()})) return false;
  logical_=q.base;
  return true;
}
bool SqlMemory::drain() {
  failure_ = DrainFailure::None;
  if (logical_.empty()) return true;
  Op next(Op::Apply);
  next.rows.push_back(scalar(db_,"SELECT payload FROM drafts ORDER BY seq LIMIT 1"));
  next.previous=next.base=logical_;
  failure_ = DrainFailure::Rejected;
  if (next.rows.front().empty() || !write(next, &failure_)) return false;
  failure_ = DrainFailure::None;
  return true;
}

bool SqlMemory::write(const Op &q, DrainFailure *failure) {
  auto root = parse(q.base);
  auto seq = field(root.get(), "sequence");
  S prior;
  if (!cJSON_IsNumber(seq) || !base(db_, prior) || !header_ok(q.base))
    return false;
  auto before = parse(pending() ? logical_ : prior), expected = parse(q.previous);
  if (!expected || !cJSON_Compare(before.get(), expected.get(), true))
    return false;
  Transaction tx(db_, failure);
  if (!tx.active)
    return false;
  if (pending()) {
    if (q.clear == "all" || cJSON_IsFalse(field(root.get(),"memory_auto"))) {
      if (!exec(db_,"DELETE FROM drafts")) return false;
    } else if (!q.clear.empty() &&
               !change(db_, "DELETE FROM drafts WHERE lower(goal)=?1 OR lower(json_extract(payload,'$.title'))=?1",
                       {q.clear.substr(6)})) return false;
    for (auto &id : q.erase)
      if (!change(db_,"DELETE FROM drafts WHERE id=?",{id})) return false;
    for (auto &row : q.rows) {
      auto r=parse(row);
      // An explicit pin must include the draft it refers to.
      if (text(r.get(),"type")=="experience") {
        Stmt draft(db_,"SELECT payload FROM drafts WHERE id=?",{text(r.get(),"key")});
        auto rc=draft.step();
        if (rc!=SQLITE_DONE && (rc!=SQLITE_ROW || !put(db_,draft.col(),seq->valueint,true) ||
            !change(db_,"DELETE FROM drafts WHERE id=?",{text(r.get(),"key")}))) return false;
      }
      if (!change(db_,"DELETE FROM drafts WHERE id=?",{text(r.get(),"id")})) return false;
    }
  }
  if (q.clear == "all") {
    if (!exec(db_, "DELETE FROM episode_photos;DELETE FROM episodes;DELETE FROM memories;DELETE FROM "
                   "record_tags;DELETE FROM topics;"))
      return false;
  } else if (!q.clear.empty()) {
    if (q.clear.rfind("match/", 0) != 0 || q.clear.size() <= 6)
      return false;
    auto goal = q.clear.substr(6);
    if (!change(db_,
                "DELETE FROM memories WHERE kind='experience' AND "
                "json_extract(payload,'$.key') IN "
                "(SELECT id FROM episodes WHERE lower(goal)=?1 OR "
                "lower(json_extract(payload,'$.title'))=?1)",
                {goal}) ||
        !change(db_,
                "DELETE FROM episodes WHERE lower(goal)=?1 OR "
                "lower(json_extract(payload,'$.title'))=?1",
                {goal}) ||
        !exec(db_,
              "DELETE FROM episode_photos WHERE episode_id NOT IN (SELECT id FROM episodes);"
              "DELETE FROM topics WHERE id NOT IN (SELECT id FROM episodes);"
              "DELETE FROM record_tags WHERE id NOT IN (SELECT id FROM "
              "episodes UNION ALL SELECT id FROM memories);"))
      return false;
  }
  for (auto &id : q.erase)
    if (!remove_record(db_, id))
      return false;
  for (auto &row : q.rows) {
    auto r = parse(row);
    if (text(r.get(), "source") == "automatic" &&
        cJSON_IsNumber(field(r.get(), "revision")) &&
        field(r.get(), "revision")->valueint == 1) {
      const auto bytes = used(db_);
      if (bytes < 0 || bytes >= Op::Budget * 9 / 10) {
        if (failure && bytes >= 0) *failure = DrainFailure::Full;
        return false;
      }
    }
    // Imported single-photo episodes can be detached, never rebound to a
    // different SD file. Modern snapshots use episode_photos instead.
    if (field(r.get(), "photo_uid") &&
        field(r.get(), "revision") &&
        field(r.get(), "revision")->valueint > 1) {
      Stmt old(db_, "SELECT payload FROM episodes WHERE id=?",
               {text(r.get(), "id")});
      if (old.step() != SQLITE_ROW)
        return false;
      auto prior = parse(old.col());
      auto file = field(r.get(), "file_id");
      auto original = field(prior.get(), "file_id");
      if (text(prior.get(), "photo_uid") != text(r.get(), "photo_uid") ||
          (file && (!original || original->valueint != file->valueint ||
                    text(prior.get(), "file_seal") != text(r.get(), "file_seal"))) ||
          !field(prior.get(), "revision") ||
          field(prior.get(), "revision")->valueint !=
              field(r.get(), "revision")->valueint - 1)
        return false;
    }
    if (!put(db_, row, seq->valueint, true))
      return false;
  }
  int remaining = pending() ? number(db_,"SELECT count(*) FROM drafts") : 0;
  if (remaining < 0 || !set_base(db_,q.base,prior) ||
      ((!q.rows.empty() || !q.erase.empty() || !q.clear.empty()) && !clean_tags(db_)) ||
      !tx.commit()) return false;
  logical_ = remaining ? q.base : S{};
  return true;
}

// Rebuild on demand, never retain truncated text (that could lose a hit).
// Large households fall back to the SQL ranker with identical semantics.
bool SqlMemory::candidates(Op &q) {
  constexpr size_t budget=256*1024;
  // A linked activity has no photo fields in its persistent JSON. Only
  // SQLite can select its photographs and their actual capture dates.
  if (overflow_ || pending() || q.term.empty() ||
      (!q.key.empty() && (q.key!="photos" || !read_only_v3_))) return false;
  if (!indexed_) {
    auto decline=[&] { release_index(); overflow_=true; return false; };
    const int count=number(db_,"SELECT count(*) FROM episodes");
    if (count<0 || size_t(count)>budget/sizeof(SearchText)) return decline();
    index_.reserve(count);
    size_t used=index_.capacity()*sizeof(SearchText);
    Stmt all(db_,"SELECT payload FROM episodes ORDER BY seq DESC");
    int rc;
    while ((rc=all.step())==SQLITE_ROW) {
      SearchText entry;
      if (!search_text(all.col(),entry)) return decline();
      used+=entry.title.capacity()+entry.goal.capacity()+entry.keywords.capacity()+
            entry.haystack.capacity()+32;
      if (used>budget) return decline();
      index_.push_back(std::move(entry));
    }
    if (rc!=SQLITE_DONE) return decline();
    indexed_=true;
  }
  std::vector<std::pair<int,int>> scores;
  for (auto &e:index_) {
    if ((q.unfinished && e.completed) || (q.offer && !e.unfinished) ||
        (q.key=="photos"&&!e.photo) ||
        (q.day && (e.stamp<q.day || e.stamp>=q.day+86400))) continue;
    scores.emplace_back(search_score(e,q.term),e.sequence);
  }
  std::sort(scores.rbegin(),scores.rend());
  Stmt match(db_,"SELECT payload FROM episodes WHERE seq=?");
  for (size_t i=std::max(0,q.offset);i<scores.size() &&
       int(q.rows.size())<std::clamp(q.limit,1,64);++i) {
    if (!match.p || sqlite3_reset(match.p)!=SQLITE_OK ||
        sqlite3_bind_int(match.p,1,scores[i].second)!=SQLITE_OK || match.step()!=SQLITE_ROW) {
      q.rows.clear();
      q.scores.clear();
      release_index();
      return false;
    }
    q.rows.push_back(match.col());
    q.scores.push_back(scores[i].first);
  }
  return true;
}

bool SqlMemory::read(Op &q) {
  q.rows.clear();
  q.scores.clear();
  if (q.mode==Op::Episodes && candidates(q)) return true;
  auto order = " ORDER BY seq DESC LIMIT " +
               std::to_string(std::clamp(q.limit, 1, 64)) + " OFFSET " +
               std::to_string(std::max(q.offset, 0));
  const S table = pending() ? "current_episodes" : "episodes";
  switch (q.mode) {
  case Op::Entry: {
    if (q.key.empty())
      return true;
    Stmt s(db_, S(R"SQL(SELECT payload FROM memories WHERE id=?1 OR
      (kind='experience' AND json_extract(payload,'$.key')=?1)
      UNION ALL SELECT payload FROM )SQL") + table + R"SQL( WHERE id=?1 OR id IN
        (SELECT json_extract(payload,'$.key') FROM memories WHERE kind='experience' AND id=?1))SQL",
           {q.key});
    return read_rows(s, q);
  }
  case Op::Duplicate: {
    auto a = parse(q.base);
    Stmt s(db_, R"SQL(SELECT payload FROM memories WHERE kind=?
      AND lower(json_extract(payload,'$.value'))=?
      AND json_extract(payload,'$.key')=? AND json_extract(payload,'$.subject')=? LIMIT 1)SQL",
           {q.type.empty() ? "fact" : q.type, q.term, text(a.get(), "key"),
            text(a.get(), "subject")});
    return read_rows(s, q);
  }
  case Op::Facts:
  case Op::Search:
  case Op::Identity:
  case Op::Named: {
    auto mode = std::to_string(q.mode);
    S score = q.mode == Op::Facts ? "1" : "pikoo_rank(payload,?1," + mode + ")";
    S filter = " FROM memories WHERE (?2='' OR kind=?2) AND " + score + ">0";
    if (q.mode == Op::Search || q.mode == Op::Facts) {
      Stmt total(db_, "SELECT count(*)" + filter, {q.term, q.type});
      if (total.step() != SQLITE_ROW)
        return false;
      q.total = sqlite3_column_int(total.p, 0);
    }
    if (q.mode == Op::Search)
      order.replace(10, 0, score + " DESC,");
    Stmt s(db_, "SELECT payload" + filter + order, {q.term, q.type});
    return read_rows(s, q);
  }
  case Op::Episodes: {
    const bool include_links = q.key=="photos" && !read_only_v3_;
    S sql = "SELECT payload FROM " + table;
    S photo_time="json_extract(payload,'$.captured_at')";
    if (include_links) {
      // Filter before MAX: photos of one activity can span several days.
      sql += " LEFT JOIN (SELECT episode_id,max(captured_at) AS linked_at FROM episode_photos";
      if (q.day) sql += " WHERE captured_at BETWEEN " + std::to_string(q.day) +
                        " AND " + std::to_string(q.day+86399);
      sql += " GROUP BY episode_id) AS attached ON attached.episode_id="+table+".id";
      photo_time="coalesce(linked_at,"+photo_time+")";
      order.replace(10,0,photo_time+" DESC,");
    }
    sql += " WHERE 1";
    if (q.unfinished)
      sql += " AND state!='completed'";
    if (q.offer)
      sql += " AND state='unfinished'";
    if (q.day)
      sql += " AND coalesce("+photo_time+",json_extract(payload,'$.updated_at')) BETWEEN " +
             std::to_string(q.day) + " AND " + std::to_string(q.day + 86399);
    S key = q.key;
    if (key == "photos") {
      key.clear();
      sql += include_links
          ? " AND (linked_at IS NOT NULL OR json_extract(payload,'$.photo_uid') IS NOT NULL) AND ?1=''"
          : " AND json_extract(payload,'$.photo_uid') IS NOT NULL AND ?1=''";
    } else if (key.rfind("seal:", 0) == 0) {
      key.erase(0, 5);
      sql += " AND json_extract(payload,'$.file_seal')=?1";
    } else if (key.rfind("title:", 0) == 0) {
      key.erase(0, 6);
      sql += " AND json_extract(payload,'$.title')=?1";
    } else if (key.rfind("goal:", 0) == 0) {
      key.erase(0, 5);
      sql += " AND lower(goal)=?1";
    } else if (key.rfind("named:", 0) == 0) {
      key.erase(0, 6);
      sql += " AND (lower(json_extract(payload,'$.title'))=?1 OR EXISTS(SELECT "
             "1 FROM json_each(payload,'$.characters') WHERE lower(value)=?1 "
             "OR lower(value)||'子'=?1))";
    } else
      sql += " AND (?1='' OR id=?1)";
    if (!q.term.empty()) {
      order.replace(10, 0,
                    "pikoo_rank(payload,?2," + std::to_string(Op::Episodes) +
                        ") DESC,");
      Stmt s(db_, sql + order, {key, q.term});
      return read_rows(s, q);
    }
    Stmt s(db_, sql + order, {key});
    return read_rows(s, q);
  }
  default:
    return false;
  }
}

bool SqlMemory::maintain() {
  int size = used(db_);
  if (size < 0)
    return false;
  if (size < Op::Budget * 8 / 10)
    return true;
  Transaction tx(db_);
  if (!tx.active)
    return false;
  // Never touch pinned, open or ambiguous episodes. Keep recent conclusions.
  auto cutoff = std::time(nullptr) - 30 * 86400;
  S candidates = " FROM episodes e WHERE state='completed' AND NOT EXISTS "
                 "(SELECT 1 FROM memories WHERE kind='experience' AND "
                 "json_extract(payload,'$.key')=e.id) "
                 "AND ((json_extract(payload,'$.progress')='' AND "
                 "json_extract(payload,'$.summary')='') OR "
                 "(json_extract(payload,'$.updated_at') "
                 "BETWEEN 1700000000 AND " +
                 std::to_string(cutoff) + "))";
  if (!exec(db_,
            ("UPDATE episodes SET payload=json_set(payload,'$.description',"
             "substr(json_extract(payload,'$.description'),1,96)) WHERE id IN "
             "(SELECT id" +
             candidates +
             " AND length(json_extract(payload,'$.description'))>96 ORDER BY "
             "seq LIMIT 8)")
                .c_str()))
    return false;
  candidates += " AND json_extract(payload,'$.photo_uid') IS NULL";
  if (size < Op::Budget * 9 / 10) {
    if (!exec(db_, ("UPDATE episodes SET "
                    "payload=json_set(payload,'$.summary',substr(json_extract("
                    "payload,'$.summary'),1,64)) "
                    "WHERE id IN (SELECT id" +
                    candidates +
                    " AND length(json_extract(payload,'$.summary'))>64 ORDER "
                    "BY seq LIMIT 8)")
                       .c_str()))
      return false;
  } else {
    Op cold(Op::Compact);
    Stmt ids(db_,
             "SELECT id" + candidates +
                 " ORDER BY ((json_extract(payload,'$.progress')='' AND "
                 "json_extract(payload,'$.summary')='')) DESC,seq LIMIT 12");
    if (!read_rows(ids, cold))
      return false;
    for (auto &id : cold.rows)
      if (!remove_record(db_, id))
        return false;
    if (!clean_tags(db_))
      return false;
  }
  return tx.commit();
}

bool SqlMemory::run(Op &q) {
  if (!db_)
    return false;
  if (read_only_v3_ && (q.mode==Op::Apply || q.mode==Op::Compact || q.mode==Op::Restore ||
                        q.mode==Op::LinkPhoto || q.mode==Op::UnlinkPhoto)) return false;
  if (q.mode==Op::Restore || q.mode==Op::Drain || q.mode==Op::Compact ||
      (q.mode==Op::Apply && (!q.rows.empty() || !q.erase.empty() || !q.clear.empty())))
    release_index();
  switch (q.mode) {
  case Op::Base:
    if (pending()) { q.base=logical_; return true; }
    return base(db_, q.base, read_only_v3_);
  case Op::LinkPhoto:
  case Op::UnlinkPhoto:
    return !pending() && photo_operation(db_,q);
  case Op::PhotoOf:
  case Op::PhotosOf:
    return read_only_v3_ || photo_operation(db_,q);
  case Op::Drain:
    return drain();
  case Op::Apply:
    return q.staged ? stage(q) : write(q);
  case Op::Compact:
    return !pending() && maintain();
  case Op::Restore:
    return !pending() && load_backup(q.base, false);
  case Op::Export:
    q.base.clear();
    return !pending() && validate_snapshot(db_, &q.base,read_only_v3_);
  case Op::QuickCheck:
  case Op::Statistics:
  case Op::Check: {
    q.bytes = used(db_);
    q.facts = number(db_, "SELECT count(*) FROM memories");
    q.episodes = number(db_, "SELECT count(*) FROM episodes");
    q.photo_links = read_only_v3_ ? 0 : number(db_,"SELECT count(*) FROM episode_photos");
    q.schema = schema_version();
    if (q.bytes < 0 || q.facts < 0 || q.episodes < 0 || q.photo_links<0)
      return false;
    if (q.mode == Op::Statistics)
      return true;
    if (q.mode == Op::Check) return validate_snapshot(db_, nullptr,read_only_v3_);
    S header;
    return scalar(db_, "PRAGMA quick_check") == "ok" && base(db_, header,read_only_v3_) &&
           header_ok(header);
  }
  default:
    return read(q);
  }
}
} // namespace pikoo
