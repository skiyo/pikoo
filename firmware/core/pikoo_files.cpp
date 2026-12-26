// SPDX-License-Identifier: Apache-2.0
#include "pikoo_files.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef ESP_PLATFORM
#include "mbedtls/md.h"
#include "mbedtls/platform_util.h"
#else
#include <openssl/hmac.h>
#endif

namespace pikoo {
namespace {
using S = std::string;
const char *dirs[] = {"META",    "PHOTOS", "STORIES", "NOTES",
                      "REPORTS", "PLANS",  "WORKS"};
constexpr size_t max_photo = 256 * 1024;
bool valid(FileKind k) {
  return k >= FileKind::Photo && k <= FileKind::Document;
}
S file(unsigned n, FileKind k) {
  char name[36];
  snprintf(name, sizeof name, "/%s/%08u.%s", dirs[unsigned(k)], n,
           k == FileKind::None    ? "SIG"
           : k == FileKind::Photo ? "JPG"
                                  : "MD");
  return name;
}
S tombstone(unsigned id) {
  auto name=file(id,FileKind::None);
  return name.substr(0,name.size()-3)+"DEL";
}
bool vacant(const S &path) {
  struct stat st{};
  return stat(path.c_str(), &st) != 0 && errno == ENOENT;
}
bool directory(const S &name) {
  if (mkdir(name.c_str(), 0700) == 0)
    return true;
  struct stat st{};
  return errno == EEXIST && !stat(name.c_str(), &st) && S_ISDIR(st.st_mode);
}
unsigned parse_id(const char *name, const char *suffix=".SIG") {
  if (strlen(name) != 8 + strlen(suffix) || strcmp(name + 8, suffix) ||
      strspn(name, "0123456789") != 8)
    return 0;
  return unsigned(strtoul(name, nullptr, 10));
}
bool text_ok(std::string_view s) {
  if (s.empty())
    return false;
  size_t i = 0;
  while (i < s.size()) {
    auto c = uint8_t(s[i++]);
    if (c < 128) {
      if (c < 32 && c != 10 && c != 13 && c != 9)
        return false;
      continue;
    }
    if (c < 194 || c > 244)
      return false;
    int extra = c < 224 ? 1 : c < 240 ? 2 : 3;
    if (i + extra > s.size())
      return false;
    auto lead = uint8_t(s[i]);
    if ((c == 224 && lead < 160) || (c == 237 && lead >= 160) ||
        (c == 240 && lead < 144) || (c == 244 && lead >= 144))
      return false;
    while (extra--)
      if ((s[i++] & 192) != 128)
        return false;
  }
  return true;
}
bool same(const S &a, const S &b) {
  if (a.size() != 64 || b.size() != 64)
    return false;
  unsigned diff = 0;
  for (size_t i = 0; i < 64; i++)
    diff |= a[i] ^ b[i];
  return !diff;
}
} // namespace
// This is called only after final content is validated. Keep the request
// out of the SD queue, metadata and file. Folder choice grants no permissions.
FileKind FileService::folder(const S &request) {
  auto names = [&](std::initializer_list<const char *> terms) {
    for (auto term : terms)
      if (request.find(term) != S::npos)
        return true;
    return false;
  };
  if (names({"笔记", "学习资料", "notes", "study guide"}))
    return FileKind::Note;
  if (names({"报告", "调研结果", "report"}))
    return FileKind::Report;
  if (names({"计划", "方案", "日程表", "plan", "schedule"}))
    return FileKind::Plan;
  if (names({"故事", "童话", "小说", "story", "tale"}))
    return FileKind::Story;
  return FileKind::Document;
}
FileService::FileService(S root, const Key &key, Present current)
    : root_(std::move(root)), key_(key), present_(std::move(current)) {}
FileService::~FileService() {
#ifdef ESP_PLATFORM
  mbedtls_platform_zeroize(key_.data(), key_.size());
#else
  OPENSSL_cleanse(key_.data(), key_.size());
#endif
}
S FileService::sign(std::string_view input) {
  unsigned char mac[32];
  auto bytes = reinterpret_cast<const unsigned char *>(input.data());
#ifdef ESP_PLATFORM
  mbedtls_md_context_t context;
  mbedtls_md_init(&context);
  bool ok = !mbedtls_md_setup(&context,mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),1) &&
            !mbedtls_md_hmac_starts(&context,key_.data(),key_.size());
  for (size_t pos=0;ok && pos<input.size();pos+=4096)
    ok = !mbedtls_md_hmac_update(&context,bytes+pos,std::min<size_t>(4096,input.size()-pos));
  ok = ok && !mbedtls_md_hmac_finish(&context,mac);
  mbedtls_md_free(&context);
  if (!ok) return {};
#else
  unsigned n = 0;
  if (!HMAC(EVP_sha256(), key_.data(), key_.size(), bytes, input.size(), mac,
            &n) ||
      n != 32)
    return {};
#endif
  char result[65];
  for (int i = 0; i < 32; ++i)
    snprintf(result + i * 2, 3, "%02x", mac[i]);
  return result;
}
namespace {
// On FatFS and POSIX, a null entry is only EOF if errno stayed clear.
// Never publish a partial walk. Keep the open descriptor count bounded.
template<class Visit>
const char *walk(const S &path, const FileService::Present &present,
                 Visit visit, unsigned &count) {
  DIR *dir = opendir(path.c_str());
  if (!dir) return "index_io";
  const char *failure = nullptr;
  count = 0;
  for (;;) {
    errno = 0;
    auto entry = readdir(dir);
    if (!entry) {
      if (errno) failure = "index_io";
      break;
    }
    if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
    ++count; // even an over-budget directory remains readable in bounded windows
    if (!(count % 64) && !present()) { failure = "removed"; break; }
    if (!visit(entry->d_name)) { failure = "index_io"; break; }
  }
  if (closedir(dir) && !failure) failure = "index_io";
  return present() ? failure : "removed";
}
} // namespace
bool FileService::begin() {
  indexed_ = false;
  std::vector<Node>().swap(index_);
  std::vector<unsigned> removed;
  if (!present_() ||
      std::all_of(key_.begin(), key_.end(), [](auto c) { return !c; }) ||
      !directory(root_))
    return fail("unavailable");
  for (auto folder : dirs)
    if (!present_() || !directory(root_ + "/" + folder))
      return fail("read_only");
  next_ = 1;
  auto error = walk(root_ + "/META", present_, [&](const char *name) {
    auto tomb = parse_id(name, ".DEL");
    if (tomb && removed.size() < MaxNames) removed.push_back(tomb);
    next_ = std::max(next_, std::max({tomb, parse_id(name), parse_id(name, ".SIG.TMP")}) + 1);
    return true;
  }, names_);
  if (error) return fail(error);
  for (auto id : removed) if (!recover(id)) return fail("removed");
  error_ = "ok";
  return present_();
}
bool FileService::get(const S &path, size_t maximum, S &out) {
  io_failure_ = true;
  if (!present_()) return false;
  struct stat st{};
  if (stat(path.c_str(), &st) != 0) return false;
  if (!S_ISREG(st.st_mode) || st.st_size <= 0 || size_t(st.st_size) > maximum) {
    io_failure_ = false; // malformed, as distinct from temporarily unreadable
    return false;
  }
  FILE *f = fopen(path.c_str(), "rb");
  if (!f)
    return false;
  S bytes(size_t(st.st_size), '\0');
  bool ok = fread(bytes.data(), 1, bytes.size(), f) == bytes.size() &&
            fgetc(f) == EOF && !ferror(f);
  if (fclose(f) != 0 || !ok || !present_())
    return false;
  io_failure_ = false;
  out.swap(bytes);
  return true;
}
bool FileService::stage(const S &path, std::string_view bytes) {
  const auto temp = path + ".TMP";
  if (!present_() || !vacant(path))
    return false;
  int fd = ::open(temp.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
  if (fd < 0)
    return false;
  size_t pos = 0;
  while (pos < bytes.size() && present_()) {
    auto n = ::write(fd, bytes.data() + pos,
                     std::min<size_t>(4096, bytes.size() - pos));
    if (n <= 0)
      break;
    pos += size_t(n);
  }
  bool ok = pos == bytes.size() && fsync(fd) == 0;
  if (close(fd) || !ok || !present_())
    return false;
  FILE *input=fopen(temp.c_str(),"rb");
  if (!input) return false;
  S check(std::min<size_t>(bytes.size(),4096),'\0');
  for (pos=0;ok && pos<bytes.size();pos+=check.size()) {
    const auto n=std::min(check.size(),bytes.size()-pos);
    ok=present_() && fread(check.data(),1,n,input)==n &&
       !memcmp(bytes.data()+pos,check.data(),n);
  }
  ok=ok && fgetc(input)==EOF && !ferror(input);
  return !fclose(input) && ok && present_() && vacant(path);
}
bool FileService::save(FileEntry &e, std::string_view body) {
  if (!valid(e.kind) || !text_ok(e.title) || e.title.size() > 96 ||
      e.title.find_first_of("\r\n") != S::npos)
    return fail("invalid");
  S document;
  std::string_view bytes;
  if (e.kind == FileKind::Photo) {
    if (body.size() < 4 || body.size() > max_photo ||
        body.compare(0, 2, "\xff\xd8") ||
        body.compare(body.size() - 2, 2, "\xff\xd9") || !e.width || !e.height ||
        e.width > 1024 || e.height > 768)
      return fail("invalid_photo");
    bytes = body;
  } else {
    if (body.size() > WorkProduct::Limit || !text_ok(body))
      return fail("invalid_work");
    document = "# " + e.title + "\n\n";
    document.append(body.data(),body.size());
    bytes = document;
  }
  if (names_ >= MaxNames) return fail("index_full");
  unsigned attempts = 0;
  for (;;) {
    if (!present_() || next_ > 99999999 || ++attempts > 64)
      return fail("id_unavailable");
    e.id = next_++;
    auto path = root_ + file(e.id, e.kind),
         sig = root_ + file(e.id, FileKind::None);
    if (vacant(path) && vacant(sig) && vacant(path + ".TMP") &&
        vacant(sig + ".TMP"))
      break;
  }
  if (e.kind != FileKind::Photo || !e.created) e.created = std::time(nullptr);
  if (e.created < 1700000000)
    e.created = 0;
  auto hash = sign(bytes);
  if (hash.empty())
    return fail("signature");
  auto meta = "P1 " + std::to_string(e.id) + " " + std::to_string(int(e.kind)) +
              " " + std::to_string(e.width) + " " + std::to_string(e.height) +
              " " + std::to_string(e.created) + " " + hash + " " + e.title;
  e.seal = sign(meta);
  const auto path = root_ + file(e.id, e.kind);
  const auto sig = root_ + file(e.id, FileKind::None);
  if (e.seal.empty()) return fail("signature");
  if (!stage(sig, e.seal + "\n" + meta)) {
    if (present_() && !vacant(sig + ".TMP")) ++names_;
    return fail("write_failed");
  }
  ++names_;
  // Publish the signed sidecar first. Only the last rename makes an
  // original visible. A power cut leaves .TMP bytes, never a new bare JPG.
  if (!stage(path, bytes) || !present_() || !vacant(sig) ||
      rename((sig + ".TMP").c_str(), sig.c_str()) || !present_() ||
      !vacant(path) || rename((path + ".TMP").c_str(), path.c_str()))
    return fail("write_failed");
  if (!present_()) {
    indexed_ = false;
    return fail("commit_unknown");
  }
  if (indexed_) index_.insert(index_.begin(), {e.id,e.kind});
  error_ = "ok";
  return true;
}
bool FileService::load(unsigned id, FileEntry &e, S &hash, bool removed, bool staged) {
  S data;
  if (!id || id > 99999999 ||
      !get(root_ + (removed ? tombstone(id) : file(id, FileKind::None)) +
           (staged ? ".TMP" : ""), 512, data) || data.size() < 135 ||
      data[64] != '\n')
    return false;
  auto meta = data.substr(65);
  auto seal = sign(meta);
  if (seal.empty()) { io_failure_ = true; return false; }
  if (!same(data.substr(0, 64), seal))
    return false;
  unsigned kind = 0;
  int off = 0;
  if (sscanf(meta.c_str(), "P1 %u %u %u %u %lld %n", &e.id, &kind, &e.width,
             &e.height, &e.created, &off) != 5 ||
      id != e.id || !valid(FileKind(kind)) || off <= 0 ||
      size_t(off) + 65 >= meta.size())
    return false;
  e.kind = FileKind(kind);
  e.seal = data.substr(0, 64);
  e.title = meta.substr(off + 65);
  hash = meta.substr(off, 64);
  return true;
}
bool FileService::read(const FileEntry &entry, S &data) {
  S hash, bytes;
  FileEntry e;
  data.clear();
  if (!load(entry.id, e, hash) || e.kind != entry.kind ||
      !same(entry.seal, e.seal) ||
      !get(root_ + file(e.id, e.kind),
           e.kind == FileKind::Photo ? max_photo : WorkProduct::Limit + 100,
           bytes) ||
      !same(hash, sign(bytes)))
    return fail("verification_failed");
  data.swap(bytes);
  error_ = "ok";
  return true;
}
bool FileService::erase(const FileEntry &entry) {
  S data;
  if (!read(entry, data) || !present_())
    return false;
  const auto mark=root_+tombstone(entry.id);
  const auto path=root_+file(entry.id,entry.kind);
  const auto sig=root_+file(entry.id,FileKind::None);
  // Commit the namespace change first. An interruption can hide a valid
  // file, never expose a signed listing whose payload has been removed.
  if (!vacant(mark) || !present_() || rename(sig.c_str(),mark.c_str()))
    return fail("delete_failed");
  index_.erase(std::remove_if(index_.begin(),index_.end(),
               [&](auto &item){return item.id==entry.id;}),index_.end());
  if (!present_() || unlink(path.c_str()) || !present_() ||
      unlink(mark.c_str()) || !present_()) return fail("delete_failed");
  if (names_) --names_;
  return true;
}
bool FileService::recover(unsigned id) {
  // Untrusted files cannot authorize deletion. Restore a signed sidecar
  // only if the exact payload is still there. Absence completes deletion.
  FileEntry e;
  S hash,body;
  if (!load(id,e,hash,true)) return present_();
  const auto mark=root_+tombstone(id);
  const auto path=root_+file(id,e.kind);
  const auto sig=root_+file(id,FileKind::None);
  if (!present_()) return false;
  if (vacant(path)) {
    if (present_() && !unlink(mark.c_str()) && names_) --names_;
  } else if (vacant(sig) && get(path,max_photo,body) && same(hash,sign(body)) &&
             present_()) {
    rename(mark.c_str(),sig.c_str());
  }
  return present_();
}
bool FileService::inspect(unsigned &unfinished, unsigned &unsigned_files) {
  unfinished = unsigned_files = 0;
  for (unsigned kind = 0; kind < sizeof(dirs)/sizeof(*dirs); ++kind) {
    unsigned count;
    auto error = walk(root_ + "/" + dirs[kind], present_, [&](const char *name) {
      S filename(name);
      if (filename.size() > 4 && filename.compare(filename.size()-4,4,".TMP")==0) {
        ++unfinished;
      } else if (kind) {
        unsigned id = parse_id(name, kind == 1 ? ".JPG" : ".MD");
        if (id) {
          struct stat st{};
          if (stat((root_ + file(id,FileKind::None)).c_str(), &st)) {
            if (errno != ENOENT) return false;
            ++unsigned_files;
          }
        }
      }
      return true;
    }, count);
    if (error) return fail(error);
  }
  error_ = "ok";
  return true;
}

bool FileService::finish(unsigned id) {
  if (!id || id > 99999999 || !present_()) return fail("invalid");
  auto sig = root_ + file(id, FileKind::None);
  bool staged = vacant(sig);
  S hash, bytes;
  FileEntry e;
  if (!vacant(root_ + tombstone(id)) || !load(id,e,hash,false,staged))
    return fail("verification_failed");
  const auto path = root_ + file(id,e.kind);
  if (!vacant(path) || !get(path + ".TMP", max_photo, bytes) ||
      !same(hash, sign(bytes))) return fail("verification_failed");
  if (staged && (!present_() || !vacant(sig) ||
                 rename((sig + ".TMP").c_str(),sig.c_str())))
    return fail("write_failed");
  if (!present_() || !vacant(path) ||
      rename((path + ".TMP").c_str(),path.c_str())) return fail("write_failed");
  indexed_ = false;
  if (!present_()) return fail("commit_unknown");
  error_ = "ok";
  return true;
}

bool FileService::rebuild(unsigned &before) {
  // No second full-sized ID array. Sort in place and compact verified
  // entries into the front only after closing the directory.
  indexed_ = false;
  index_.clear();
  unsigned scanned;
  const bool first = before == 0;
  bool more = false;
  auto newest = [](Node a, Node b) { return a.id > b.id; };
  auto error = walk(root_ + "/META", present_, [&](const char *name) {
    const unsigned id = parse_id(name);
    if (!id || (before && id >= before)) return true;
    if (index_.size() < MaxNames) index_.push_back({id,FileKind::None});
    else {
      if (!more) std::make_heap(index_.begin(),index_.end(),newest);
      more = true;
      if (id > index_.front().id) {
        std::pop_heap(index_.begin(),index_.end(),newest);
        index_.back() = {id,FileKind::None};
        std::push_heap(index_.begin(),index_.end(),newest);
      }
    }
    return true;
  }, scanned);
  if (error) return fail(error);
  std::sort(index_.begin(),index_.end(),newest);
  before = more ? index_.back().id : 0;
  size_t valid_count = 0;
  for (auto node : index_) {
    S hash;
    FileEntry e;
    if (!present_()) return fail("removed");
    if (!load(node.id,e,hash)) {
      if (io_failure_) return fail("index_io");
      continue;
    }
    struct stat st{};
    if (stat((root_ + file(node.id,e.kind)).c_str(),&st)) {
      if (errno != ENOENT) return fail("index_io");
      continue; // signed sidecar only, no completed payload
    }
    if (!S_ISREG(st.st_mode) || st.st_size<=0) continue;
    index_[valid_count++] = {node.id,e.kind};
  }
  if (!present_()) return fail("removed");
  index_.resize(valid_count);
  names_ = scanned;
  indexed_ = first && !more;
  return true;
}
bool FileService::list(bool photos,unsigned offset,std::vector<FileEntry> &out,
                       unsigned &count,FileKind category) {
  out.clear();
  count=0;
  if (!present_() || offset>99999999) return fail("removed");
  unsigned before = 0;
  do {
    if (!indexed_ && !rebuild(before)) {
      out.clear();
      count = 0;
      return false;
    }
    for (const auto &node:index_) {
      if ((node.kind==FileKind::Photo)!=photos ||
          (category!=FileKind::None && category!=node.kind)) continue;
      if (count++<offset || out.size()>=5) continue;
      S hash;
      FileEntry e;
      if (!load(node.id,e,hash) || node.kind!=e.kind ||
          vacant(root_+file(node.id,node.kind))) {
        indexed_=false;
        out.clear();
        return fail("stale_index");
      }
      out.push_back(std::move(e));
    }
  } while (before);
  error_="ok";
  return present_();
}
} // namespace pikoo
