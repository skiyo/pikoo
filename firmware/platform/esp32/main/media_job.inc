// SPDX-License-Identifier: Apache-2.0
// Shared with the deterministic album fixture.
struct MediaJob {
  enum Kind { Work, Album, Works, Open, Delete, Read, Usb
#if PIKOO_MOMENTS
    , Photo
#endif
  } kind;
#if PIKOO_MOMENTS
  pikoo::camera::Snapshot capture;
  uint32_t write_ms = 0;
  const char *failure = "card";
#endif
  explicit MediaJob(Kind k) : kind(k) {}
  enum Maintenance { None, Inspect, Finish } maintenance = None;
  unsigned temporary = 0, without_signature = 0;
  uint64_t token = 0;
  unsigned generation = 0, offset = 0, count = 0;
  pikoo::FileEntry file;
  pikoo::FileKind category = pikoo::FileKind::None;
  std::string content;
  std::vector<pikoo::FileEntry> entries;
  bool ok = false, photos = false;
#if PIKOO_HAS_CAMERA
  std::shared_ptr<const pikoo::camera::Image> image;
  std::array<std::shared_ptr<const pikoo::camera::Image>, 4> tiles{};
  uint8_t stars = 0;
  char removal = 0;
  std::string episode;
  unsigned revision = 0;
#endif
};
