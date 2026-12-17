// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_product.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

namespace pikoo {
// On-card folders only. Numeric values are persisted in signed metadata.
enum class FileKind { None, Photo, Story, Note, Report, Plan, Document };
struct FileEntry {
  unsigned id = 0;
  FileKind kind = FileKind::None;
  unsigned width = 0, height = 0;
  std::string title, seal;
  long long created = 0;
};
class FileService {
public:
  using Key = std::array<unsigned char, 32>;
  using Present = std::function<bool()>;
  FileService(std::string root, const Key &key, Present current);
  ~FileService();
  static FileKind folder(const std::string &request);
  bool begin();
  bool save(FileEntry &entry, std::string_view bytes);
  bool read(const FileEntry &entry, std::string &data);
  bool erase(const FileEntry &entry);
  bool list(bool photos, unsigned offset, std::vector<FileEntry> &out,
            unsigned &count, FileKind category = FileKind::None);
  const char *error() const { return error_; }

private:
  bool fail(const char *message) {
    error_ = message;
    return false;
  }
  bool load(unsigned id, FileEntry &entry, std::string &hash, bool removed=false);
  struct Node { unsigned id; FileKind kind; };
  std::vector<Node> index_;
  bool indexed_ = false;
  bool rebuild();
  bool recover(unsigned id);
  bool get(const std::string &path, size_t maximum, std::string &out);
  bool write(const std::string &path, std::string_view bytes);
  std::string sign(std::string_view message);
  std::string root_;
  Key key_;
  Present present_;
  unsigned next_ = 1;
  const char *error_ = "unavailable";
};
} // namespace pikoo
