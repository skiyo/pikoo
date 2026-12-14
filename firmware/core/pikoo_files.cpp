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
unsigned parse_id(const char *name) {
  if (strlen(name) != 12 || strcmp(name + 8, ".SIG") ||
      strspn(name, "0123456789") != 8)
    return 0;
  return unsigned(strtoul(name, nullptr, 10));
}
bool text_ok(const S &s) {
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
S FileService::sign(const S &input) {
  unsigned char mac[32];
  auto bytes = reinterpret_cast<const unsigned char *>(input.data());
#ifdef ESP_PLATFORM
  if (mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key_.data(),
                      key_.size(), bytes, input.size(), mac))
    return {};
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
bool FileService::begin() {
  if (!present_() ||
      std::all_of(key_.begin(), key_.end(), [](auto c) { return !c; }) ||
      !directory(root_))
    return fail("unavailable");
  for (auto folder : dirs)
    if (!present_() || !directory(root_ + "/" + folder))
      return fail("read_only");
  DIR *dir = opendir((root_ + "/META").c_str());
  if (!dir)
    return fail("index");
  next_ = 1;
  size_t scanned = 0;
  while (auto entry = readdir(dir)) {
    if (++scanned > 65536 || (scanned % 64 == 0 && !present_())) {
      closedir(dir);
      return fail("index");
    }
    next_ = std::max(next_, parse_id(entry->d_name) + 1);
  }
  closedir(dir);
  error_ = "ok";
  return present_();
}
bool FileService::get(const S &path, size_t maximum, S &out) {
  if (!present_())
    return false;
  struct stat st{};
  if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
      size_t(st.st_size) > maximum)
    return false;
  FILE *f = fopen(path.c_str(), "rb");
  if (!f)
    return false;
  S bytes(size_t(st.st_size), '\0');
  bool ok = fread(bytes.data(), 1, bytes.size(), f) == bytes.size() &&
            fgetc(f) == EOF && !ferror(f);
  if (fclose(f) != 0 || !ok || !present_())
    return false;
  out.swap(bytes);
  return true;
}
bool FileService::write(const S &path, const S &bytes) {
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
  S check;
  return get(temp, bytes.size(), check) && check == bytes && vacant(path) &&
         present_() && rename(temp.c_str(), path.c_str()) == 0 && present_();
}
bool FileService::save(FileEntry &e, const S &body) {
  if (!valid(e.kind) || !text_ok(e.title) || e.title.size() > 96 ||
      e.title.find_first_of("\r\n") != S::npos)
    return fail("invalid");
  S bytes;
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
    bytes = "# " + e.title + "\n\n" + body;
  }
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
  e.created = std::time(nullptr);
  if (e.created < 1700000000)
    e.created = 0;
  auto hash = sign(bytes);
  if (hash.empty())
    return fail("signature");
  auto meta = "P1 " + std::to_string(e.id) + " " + std::to_string(int(e.kind)) +
              " " + std::to_string(e.width) + " " + std::to_string(e.height) +
              " " + std::to_string(e.created) + " " + hash + " " + e.title;
  e.seal = sign(meta);
  if (e.seal.empty() || !write(root_ + file(e.id, e.kind), bytes) ||
      !write(root_ + file(e.id, FileKind::None), e.seal + "\n" + meta))
    return fail("write_failed");
  error_ = "ok";
  return true;
}
bool FileService::load(unsigned id, FileEntry &e, S &hash) {
  S data;
  if (!id || id > 99999999 ||
      !get(root_ + file(id, FileKind::None), 512, data) || data.size() < 135 ||
      data[64] != '\n')
    return false;
  auto meta = data.substr(65);
  if (!same(data.substr(0, 64), sign(meta)))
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
  if (unlink((root_ + file(entry.id, entry.kind)).c_str()) || !present_() ||
      unlink((root_ + file(entry.id, FileKind::None)).c_str()))
    return fail("delete_failed");
  return true;
}
bool FileService::list(bool photos, unsigned offset,
                       std::vector<FileEntry> &out, unsigned &count,
                       FileKind category) {
  out.clear();
  count = 0;
  if (!present_() || offset > 99999999)
    return false;
  DIR *dir = opendir((root_ + "/META").c_str());
  if (!dir)
    return fail("index");
  // Hold only numeric IDs during a directory walk. FatFS has a bounded
  // descriptor pool, so close the directory before opening any sidecars.
  std::vector<unsigned> ids;
  size_t scanned = 0;
  while (auto entry = readdir(dir)) {
    if (++scanned > 65536 || (scanned % 64 == 0 && !present_())) {
      closedir(dir);
      return fail("index");
    }
    auto id = parse_id(entry->d_name);
    if (id)
      ids.push_back(id);
    if (ids.size() > 32768) {
      closedir(dir);
      return fail("index_full");
    }
  }
  closedir(dir);
  std::sort(ids.begin(), ids.end(), std::greater<unsigned>());
  for (auto id : ids) {
    S hash;
    FileEntry e;
    if (!present_())
      return fail("removed");
    if (!load(id, e, hash) || (e.kind == FileKind::Photo) != photos ||
        (category != FileKind::None && e.kind != category))
      continue;
    if (count++ >= offset && out.size() < 5)
      out.push_back(std::move(e));
  }
  error_ = "ok";
  return present_();
}
} // namespace pikoo
