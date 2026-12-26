// SPDX-License-Identifier: Apache-2.0
// Included by pikoo_store.cpp. No dependency on FK or trigger build options.
// Episodes own their links. Signed originals on the card have a separate life.
constexpr char photo_schema[] = R"SQL(
CREATE TABLE episode_photos(
  photo_uid TEXT PRIMARY KEY,
  episode_id TEXT NOT NULL,
  file_id INTEGER NOT NULL CHECK(file_id BETWEEN 1 AND 99999999),
  file_seal TEXT NOT NULL UNIQUE,
  captured_at INTEGER NOT NULL CHECK(captured_at=0 OR captured_at BETWEEN 1700000000 AND 4102444800)
) WITHOUT ROWID;
CREATE INDEX photos_by_episode ON episode_photos(episode_id,captured_at);
PRAGMA user_version=4;
)SQL";

bool valid_link(const EpisodePhoto &p) {
  const auto &id=p.episode_id;
  constexpr auto hex="0123456789abcdef";
  return id.size()>=4 && id.size()<=13 && id.rfind("ep_",0)==0 && id[3]!='0' &&
         id.find_first_not_of("0123456789",3)==S::npos &&
         p.photo_uid.size()==32 && p.photo_uid.find_first_not_of(hex)==S::npos &&
         p.file_seal.size()==64 && p.file_seal.find_first_not_of(hex)==S::npos &&
         p.file_id && p.file_id<=99999999 &&
         (!p.captured_at || (p.captured_at>=1700000000 && p.captured_at<=4102444800LL));
}
S link_row(const EpisodePhoto &p) {
  // All strings are from strict ASCII alphabets, validated before use.
  if (!valid_link(p)) return {};
  return R"({"photo_uid":")"+p.photo_uid+R"(","episode_id":")"+p.episode_id+
         R"(","file_id":)"+std::to_string(p.file_id)+R"(,"file_seal":")"+p.file_seal+
         R"(","captured_at":)"+std::to_string(p.captured_at)+"}";
}
bool link_data(const S &row, EpisodePhoto &p) {
  auto r=parse(row);
  const auto *stamp=field(r.get(),"captured_at"), *file=field(r.get(),"file_id");
  if (!cJSON_IsNumber(stamp) || !(stamp->valuedouble>=0 && stamp->valuedouble<=4102444800.) ||
      !cJSON_IsNumber(file) || file->valueint<1) return false;
  p={text(r.get(),"photo_uid"),text(r.get(),"episode_id"),text(r.get(),"file_seal"),
     unsigned(file->valueint),static_cast<long long>(stamp->valuedouble)};
  // The native backup has a canonical, closed format. Do not import a
  // truncated, duplicate-field, fractional or augmented relationship.
  return !row.empty() && link_row(p)==row;
}
EpisodePhoto link_at(Stmt &s) {
  return {s.col(0),s.col(1),s.col(3),unsigned(sqlite3_column_int(s.p,2)),
          sqlite3_column_int64(s.p,4)};
}
bool insert_link(sqlite3 *db,const EpisodePhoto &p) {
  return valid_link(p) && change(db,"INSERT INTO episode_photos VALUES(?,?,?,?,?)",
      {p.photo_uid,p.episode_id,std::to_string(p.file_id),p.file_seal,std::to_string(p.captured_at)});
}
bool check_links(sqlite3 *db, S *out, size_t &bytes) {
  if (number(db, R"SQL(SELECT count(*) FROM (
    SELECT p.photo_uid FROM episode_photos p LEFT JOIN episodes e ON e.id=p.episode_id
      WHERE e.id IS NULL OR json_extract(e.payload,'$.photo_uid') IS NOT NULL
      OR typeof(p.file_id)!='integer' OR typeof(p.captured_at)!='integer'
      OR typeof(p.photo_uid)!='text' OR typeof(p.episode_id)!='text' OR typeof(p.file_seal)!='text'
      OR EXISTS(SELECT 1 FROM episodes a WHERE json_extract(a.payload,'$.photo_uid')=p.photo_uid)
      OR EXISTS(SELECT 1 FROM episodes a WHERE json_extract(a.payload,'$.file_seal')=p.file_seal)
    UNION ALL SELECT file_seal FROM episode_photos GROUP BY file_seal HAVING count(*)>1
    UNION ALL SELECT photo_uid FROM episode_photos GROUP BY photo_uid HAVING count(*)>1
  ))SQL")!=0) return false;
  Stmt rows(db,"SELECT photo_uid,episode_id,file_id,file_seal,captured_at FROM episode_photos ORDER BY photo_uid");
  int rc;
  while ((rc=rows.step())==SQLITE_ROW) {
    auto row=link_row(link_at(rows));
    if (row.empty() || (bytes+=row.size()+1)>Op::TransferLimit) return false;
    if (out) *out+=row+"\n";
  }
  return rc==SQLITE_DONE;
}
bool photo_operation(sqlite3 *db,Op &q) {
  auto &p=q.photo;
  if (q.mode==Op::PhotosOf) {
    if (q.key.empty() || q.offset<0 || q.limit<=0 || q.limit>32) return false;
    q.links.clear();
    Stmt items(db,"SELECT photo_uid,episode_id,file_id,file_seal,captured_at FROM episode_photos "
                  "WHERE episode_id=? ORDER BY captured_at DESC,photo_uid LIMIT ? OFFSET ?",
               {q.key,std::to_string(q.limit),std::to_string(q.offset)});
    int rc;
    while ((rc=items.step())==SQLITE_ROW) {
      auto item=link_at(items);
      if (!valid_link(item)) return false;
      q.links.push_back(std::move(item));
    }
    return rc==SQLITE_DONE;
  }
  if (q.mode==Op::PhotoOf) {
    q.rows.clear();
    Stmt row(db,"SELECT p.photo_uid,p.episode_id,p.file_id,p.file_seal,p.captured_at,e.payload "
                "FROM episode_photos p JOIN episodes e ON e.id=p.episode_id "
                "WHERE p.file_seal=? AND p.file_id=?", {p.file_seal,std::to_string(p.file_id)});
    int rc=row.step();
    if (rc==SQLITE_DONE) return true;
    if (rc!=SQLITE_ROW) return false;
    auto item=link_at(row);
    if (!valid_link(item)) return false;
    p=std::move(item);
    q.rows.push_back(row.col(5));
    return row.step()==SQLITE_DONE;
  }
  if (!valid_link(p) || !q.revision) return false;
  Transaction tx(db);
  if (!tx.active) return false;
  {
    Stmt parent(db,"SELECT payload FROM episodes WHERE id=?", {p.episode_id});
    if (parent.step()!=SQLITE_ROW) return false;
    auto e=parse(parent.col());
    auto rev=field(e.get(),"revision");
    if (text(e.get(),"id")!=p.episode_id || field(e.get(),"photo_uid") ||
        !cJSON_IsNumber(rev) || rev->valuedouble<q.revision) return false;
  }
  if (q.mode==Op::UnlinkPhoto) {
    return change(db,"DELETE FROM episode_photos WHERE photo_uid=? AND episode_id=? AND file_id=? AND file_seal=?",
        {p.photo_uid,p.episode_id,std::to_string(p.file_id),p.file_seal}) &&
        sqlite3_changes(db)==1 && tx.commit();
  }
  // A repeated acknowledgement is safe only if every field agrees.
  {
    Stmt existing(db,"SELECT photo_uid,episode_id,file_id,file_seal,captured_at FROM episode_photos "
                     "WHERE photo_uid=? OR file_seal=?", {p.photo_uid,p.file_seal});
    int rc=existing.step();
    if (rc==SQLITE_ROW) {
      if (link_row(link_at(existing))!=link_row(p) || existing.step()!=SQLITE_DONE) return false;
      return tx.commit();
    }
    if (rc!=SQLITE_DONE) return false;
  }
  Stmt old(db,"SELECT 1 FROM episodes WHERE json_extract(payload,'$.photo_uid')=? "
              "OR json_extract(payload,'$.file_seal')=? LIMIT 1",{p.photo_uid,p.file_seal});
  if (old.step()!=SQLITE_DONE) return false;
  const auto size=used(db);
  return size>=0 && size<Op::Budget*9/10 && insert_link(db,p) && tx.commit();
}
