// SPDX-License-Identifier: Apache-2.0
// Library state belongs to the session. Renderer and touch worker exchange
// only immutable page snapshots and revision-bound gestures.
#if PIKOO_LIBRARY
using ShelfScreen = board::lcd147::Screen;
struct ShelfPage {
  ShelfScreen screen = ShelfScreen::Library;
  board::lcd147::Overlay ui;
#if PIKOO_HAS_CAMERA
  std::array<std::shared_ptr<const pikoo::camera::Image>, 4> tiles{};
#endif
  uint32_t revision = 0;
  std::string text, buttons;
#if PIKOO_HAS_CAMERA
  std::shared_ptr<const pikoo::camera::Image> image;
#endif
};
std::mutex shelf_lock;
ShelfPage shelf;
std::atomic<uint32_t> shelf_revision{0}, shelf_shown{0};
std::atomic<uint64_t> shelf_at{0}, shelf_event{0};

enum class Page {
  Closed,
  Consent,
  Home,
  Category,
  Loading,
  Index,
  Text,
  Grid,
  Picture,
  Choice,
  Verify,
  Remove,
  Confirm,
  Reading,
  Notice
};
struct Library {
  Page page = Page::Closed;
  uint32_t serial = 0, card = 0;
  unsigned index = 0, total = 0;
  bool photos = false;
#if PIKOO_HAS_CAMERA
  std::array<std::shared_ptr<const pikoo::camera::Image>, 4> tiles{};
  std::shared_ptr<const pikoo::camera::Image> full;
  std::vector<pikoo::FileEntry> entries;
  pikoo::Episode selected_memory;
  uint64_t policy = 0;
  unsigned slot = 0;
  int adjacent = -1;
  char deletion = 0;
  uint8_t stars = 0;
#endif
  pikoo::FileKind category = pikoo::FileKind::None;
  pikoo::FileEntry selected;
  std::string body;
  std::vector<size_t> pages;
  size_t page_number = 0, spoken = 0;
  uint64_t until = 0;
} library;
ShelfPage shelf_copy() {
  std::lock_guard<std::mutex> lock(shelf_lock);
  return shelf;
}
void show_page(Page page, const std::string &s, const char *buttons
#if PIKOO_HAS_CAMERA
               ,
               std::shared_ptr<const pikoo::camera::Image> image = {}
#endif
) {
  library.page = page;
  library.until = now() + (page == Page::Reading ? 90000 : 60000);
  std::lock_guard<std::mutex> lock(shelf_lock);
  shelf.revision = ++library.serial;
  shelf.text = s;
  shelf.buttons = buttons;
#if PIKOO_HAS_CAMERA
  shelf.image = std::move(image);
  shelf.screen = ShelfScreen::Library;
  shelf.ui = {};
  shelf.tiles = {};
  if (page == Page::Grid) {
    shelf.screen = ShelfScreen::Grid;
    shelf.tiles = library.tiles;
    shelf.ui.stars = library.stars;
    for (int i = 0; i < 4; i++)
      if (shelf.tiles[i])
        shelf.ui.tiles |= 1 << i;
  }
  if (page == Page::Picture || page == Page::Choice || page == Page::Verify) {
    shelf.screen = page == Page::Picture  ? ShelfScreen::Picture
                   : page == Page::Choice ? ShelfScreen::Delete
                                          : ShelfScreen::Confirm;
    shelf.ui.target = library.deletion;
    if (!library.selected_memory.id.empty())
      shelf.ui.remembered = board::lcd147::Mark::Good;
  }
#endif
  shelf_shown = 0;
  shelf_at = 0;
  shelf_event = 0;
  shelf_revision = shelf.revision;
  album_open = page != Page::Closed && page != Page::Reading && library.photos;
  shelf_open = page != Page::Closed;
  page_changed();
}
void close_library() {
  if (!shelf_open)
    return;
  auto serial = library.serial;
  library = Library{};
  library.serial = serial;
  show_page(Page::Closed, "", "");
  quiet_until = now() + 500;
  sync_capture();
}
void shelf_rendered(uint32_t revision, bool visible) {
  if (revision != shelf_revision)
    return;
  if (!visible) {
    shelf_shown = 0;
    shelf_at = 0;
  } else if (shelf_shown != revision) {
    shelf_at = now();
    shelf_shown = revision;
  }
}
bool library_gate(uint32_t revision) {
  auto time = shelf_at.load();
  return fully_lit(now()) && revision && revision == shelf_shown &&
         revision == shelf_revision && time && now() >= time + 600 &&
         !keys_block_send && display_enabled && display_ready && module_seen &&
         board::lcd147::screen_visible() && board::lcd147::transfer_healthy();
}
void shelf_post(uint32_t revision, char key) {
  if (!library_gate(revision))
    return;
  uint64_t none = 0;
  shelf_event.compare_exchange_strong(none,
                                      (uint64_t(revision) << 8) | uint8_t(key));
  signal_session();
}
void request_item(MediaJob::Kind kind);
void home() {
  library.index = 0;
  library.category = pikoo::FileKind::None;
#if PIKOO_HAS_CAMERA
  library.photos = true;
  library.adjacent = -1;
  library.deletion = 0;
  library.selected_memory = {};
  library.full.reset();
  library.tiles = {};
#endif
  library.body.clear();
  library.pages.clear();
  library.selected = {};
  library.card = current_card();
  if (!sd_enabled)
    show_page(Page::Notice, "请通过 USB 启用 SD 插件", "x");
  else if (!files_allowed)
    show_page(Page::Consent,
              "SD 卡文件可由持卡人读取。\n允许保存手拍照片和作品？\n短按 "
              "K1 同意，点 "
              "× 返回",
              "x");
  else if (!library.card)
    show_page(Page::Notice, "请检查 SD 卡并重新挂载", "x");
  else
#if PIKOO_HAS_CAMERA
    request_item(MediaJob::Album);
#else
    show_page(Page::Home, "本机文件\n\n  相册       我的作品\n短按 K3 退出",
              "awx");
#endif
}
void request_item(MediaJob::Kind kind) {
#if PIKOO_HAS_CAMERA
  if (kind == MediaJob::Album || kind == MediaJob::Open)
    library.full.reset();
  if (kind == MediaJob::Album)
    library.tiles = {};
#endif
  MediaJob job(kind);
  job.generation = library.card;
  job.offset = library.index;
  job.category = library.category;
  job.file = library.selected;
#if PIKOO_HAS_CAMERA
  if (kind == MediaJob::Delete && library.photos) {
    job.removal = library.deletion;
    job.episode = library.selected_memory.id;
    job.revision = library.selected_memory.revision;
  }
#endif
  show_page(Page::Loading, "正在核对文件…", "x");
  job.token = library.serial;
  if (!queue_file(std::move(job)))
    show_page(Page::Notice, "SD 卡暂不可用", "x");
}
void display_text() {
  auto a = library.pages[library.page_number],
       b = library.pages[library.page_number + 1];
  show_page(Page::Text, library.body.substr(a, b - a), "<rd>x");
}
void paginate() {
  // Conservative line widths remain valid in both panel rotations.
  library.pages = {0};
  library.page_number = 0;
  const auto &v = library.body;
  int cols = 0, lines = 0;
  for (size_t i = 0; i < v.size();) {
    size_t start = i;
    auto ch = uint8_t(v[i++]);
    while (i < v.size() && (uint8_t(v[i]) & 192) == 128)
      ++i;
    int w = ch < 128 ? 1 : 2;
    if (ch == '\n') {
      cols = 0;
      ++lines;
    } else {
      if (cols + w > 18) {
        cols = 0;
        ++lines;
      }
      cols += w;
    }
    if (lines >= 5) {
      library.pages.push_back(ch == '\n' ? i : start);
      lines = 0;
    }
  }
  if (library.pages.back() != v.size())
    library.pages.push_back(v.size());
  display_text();
}
bool reader_pending() { return library.page == Page::Reading; }
bool read_chunk() {
  if (!reader_pending() || muted || stop_request || voice_exit ||
      local_wake_test() || !library.card || library.card != current_card() ||
      library.spoken >= library.body.size())
    return false;
  size_t pos = library.spoken, end = std::min(pos + 384, library.body.size());
  while (end < library.body.size() && (uint8_t(library.body[end]) & 192) == 128)
    --end;
  if (end <= pos || !agent.read_page(library.body.substr(pos, end - pos)))
    return false;
  library.spoken = end;
  narration = Narration::Reading;
  session.state = State::Speaking;
  local_audio_at = 0;
  narration_at = now();
  library.until = narration_at + 60000;
  return true;
}
bool start_reader() {
  if (!reader_pending())
    return false;
  round_policy.reading();
  if (!read_chunk())
    net_down = true;
  return true;
}
#if PIKOO_HAS_CAMERA
void open_slot(unsigned slot) {
  if (slot >= library.entries.size() || !library.tiles[slot])
    return;
  library.slot = slot;
  library.selected = library.entries[slot];
  request_item(MediaJob::Open);
}
// Session-only. The SD worker verified the file before returning its pixels.
void picture_page() {
  library.selected_memory = {};
  library.policy = family.photo_policy();
  auto file = library.selected;
  auto e = std::make_shared<pikoo::Episode>();
  if (family.asynchronous()) show_page(Page::Loading, "", "x");
  family.submit([file,e](auto &v) {
    *e = v.photo(file.seal,file.id);
    return std::string{};
  }, [e](auto &err) {
    // A memory fault cannot hide a verified original.
    if (err.empty()) library.selected_memory = std::move(*e);
    else library.selected_memory = {};
    library.policy = family.photo_policy();
    show_page(Page::Picture, "", "m d", library.full);
  },false,[serial=library.serial,card=library.card,file]{
    return library.serial==serial && library.card==card && current_card()==card &&
           library.selected.seal==file.seal && library.selected.id==file.id;
  });
}
// Match the exact record shown for confirmation, including its revision.
// An exit can dismiss the UI while a committed file still needs unlinking.
void erase_report(const pikoo::FileEntry &file, char action,
                  const std::string &id, unsigned revision, bool file_ok,
                  bool visible) {
  const bool remove_file = action != 'f';
  const bool forget = action != 'd';
  if (visible && family.asynchronous()) show_page(Page::Loading,"","x");
  auto detached=std::make_shared<bool>(false);
  family.submit([file,id,revision,forget,file_ok,detached](auto &v){
    auto remembered=v.photo(file.seal,file.id);
    bool ok=remembered.id==id && (id.empty() || remembered.revision==revision);
    // A link may commit between showing a page and receiving the SD
    // result. Removing the exact original can only detach that one link.
    if (!remembered.id.empty() && remembered.photo_uid.empty() &&
        (file_ok || (forget && ok))) {
      ok=v.unlink_photo(remembered.id,remembered.revision,file.seal,file.id);
      *detached=ok;
    } else if (ok && !id.empty() && (forget || file_ok)) {
      if (forget) ok=v.erase_episode(id,revision);
      else {
        remembered.file_id=0;
        remembered.file_seal.clear();
        ok=v.put_episode(remembered);
      }
    } else if (forget) ok=false;
    return ok ? std::string{} : std::string("not_deleted");
  }, [visible,remove_file,file_ok,forget,detached,serial=library.serial](auto &err){
  if (!visible || serial!=library.serial) return;
  bool memory_ok=err.empty();
  library.full.reset();
  library.tiles = {};
  std::string message =
      remove_file ? (file_ok ? "原图已删除" : "原图删除失败") : "原图保留";
  message += !memory_ok ? "\n记忆操作失败"
             : *detached ? "\n关联已解除，经历保留"
             : forget   ? "\n记忆已删除"
                        : "\n记忆保留";
  show_page(Page::Notice, message, "m");
  library.deletion = 0;
  });
}
#endif
void library_result(MediaJob &job) {
  const bool visible = library.page == Page::Loading &&
                       library.serial == job.token &&
                       library.card == job.generation;
#if PIKOO_HAS_CAMERA
  if (job.kind == MediaJob::Delete && job.removal) {
#if PIKOO_MOMENTS
    if (job.ok) photo_links.cancel(job.file.seal);
#endif
    erase_report(job.file, job.removal, job.episode, job.revision, job.ok,
                 visible);
    return;
  }
#endif
  if (!visible)
    return;
  if (!job.ok) {
    show_page(Page::Notice, "文件不可用或校验失败", "x");
    return;
  }
#if PIKOO_HAS_CAMERA
  if (job.kind == MediaJob::Album) {
    library.total = job.count;
    library.entries = std::move(job.entries);
    library.tiles = std::move(job.tiles);
    library.stars = job.stars;
    auto slot = library.adjacent;
    library.adjacent = -1;
    if (slot >= 0 && size_t(slot) < library.entries.size() &&
        library.tiles[slot])
      open_slot(slot);
    else {
      std::string keys = "xw<>";
      if (!library.index)
        keys[2] = ' ';
      if (library.index + 4 >= library.total)
        keys[3] = ' ';
      show_page(Page::Grid, "", keys.c_str());
    }
    return;
  }
#endif
  if (job.kind == MediaJob::Album || job.kind == MediaJob::Works) {
    if (job.entries.empty()) {
      show_page(Page::Notice, "还没有文件", "x");
      return;
    }
    library.total = job.count;
    library.selected = job.entries.front();
    auto &e = library.selected;
    const char *category[] = {"",     "照片", "故事", "笔记",
                              "报告", "计划", "作品"};
    auto label = std::string(category[unsigned(e.kind)]) + "  " +
                 std::to_string(library.index + 1) + "/" +
                 std::to_string(library.total);
    if (e.created) {
      time_t value = e.created;
      struct tm tm{};
      int offset = 0;
      if (pikoo::timezone_minutes(agent_config.timezone, offset)) {
        value += offset * 60;
        gmtime_r(&value, &tm);
        char date[20];
        strftime(date, sizeof date, "%Y-%m-%d", &tm);
        label += "\n" + std::string(date);
      }
    }
    show_page(Page::Index, label + "\n" + e.title, "<y>x");
    return;
  }
  if (job.kind == MediaJob::Delete) {
    show_page(Page::Notice, "文件已删除，记忆保留", "x");
    return;
  }
  if (job.kind == MediaJob::Read) {
    if (!module_seen || !display_enabled || !display_ready ||
        !board::lcd147::screen_visible() ||
        !board::lcd147::transfer_healthy()) {
      close_library();
      return;
    }
    if (muted || stop_request || voice_exit || local_wake_test() ||
        !audio_ready || !audio_enabled || !agent_ready || !wifi_enabled ||
        !board::module_ack() || job.content != library.body ||
        library.selected.kind == pikoo::FileKind::Photo ||
        job.file.seal != library.selected.seal) {
      show_page(Page::Notice, "未朗读，请检查语音设置", "x");
      return;
    }
    library.spoken = 0;
    show_page(Page::Reading, "正在朗读\n长按 K1 或点 × 停止", "x");
    round_connect(RoundPrompt::None, now(),
                  {Source::Reading, stream_epoch, now()});
    return;
  }
#if PIKOO_HAS_CAMERA
  if (job.image) {
    library.full = std::move(job.image);
    picture_page();
    return;
  }
#endif
  if (job.content.empty()) {
    show_page(Page::Notice, "没有正文", "x");
    return;
  }
  library.body = std::move(job.content);
  paginate();
}
void library_tick(uint64_t at) {
  if (shelf_stop.exchange(false) && reader_pending() && !shelf_exit) {
    round_standby(true);
    library.body.clear();
    library.pages.clear();
    request_item(MediaJob::Works);
    return;
  }
  if (shelf_exit.exchange(false) && shelf_open) {
    const bool reading = reader_pending();
    close_library();
    if (reading) round_standby();
    return;
  }
  if (shelf_request.exchange(false) && !shelf_open && !local_wake_test() &&
      round_policy.phase() == RoundPhase::Standby && !voice_exit && !stop_request &&
#if PIKOO_HAS_CAMERA
      !camera_active &&
#endif
      module_seen && display_enabled && touch_ready) {
    screen_sleep = false;
    check_media();
    home();
    sync_capture();
  }
  if (!shelf_open)
    return;
  if (library.page == Page::Notice && !library.card && current_card()) home();
  auto event = shelf_event.exchange(0);
  char c = char(event & 255);
  if (!library_gate(uint32_t(event >> 8)))
    c = 0;
  const bool expired = !reader_pending() && at >= library.until;
  if (expired || !display_ready ||
      !display_enabled || !touch_ready || !module_seen || local_wake_test() ||
      (library.card && library.card != current_card())) {
    bool reading = reader_pending();
    close_library();
    if (reading)
      round_standby();
    return;
  }
  if (reader_pending()) {
    if (muted || c == 'x' || net_down ||
        round_policy.phase() == RoundPhase::Offline ||
        round_policy.phase() == RoundPhase::Standby) {
      close_library();
      round_standby();
    } else if (narration == Narration::Reading && narration_drained(at) &&
               !read_chunk()) {
      close_library();
      round_standby();
    }
    return;
  }
#if PIKOO_HAS_CAMERA
  if (library.page == Page::Picture || library.page == Page::Choice ||
      library.page == Page::Verify) {
    // Never consume a press on a page whose storage receipt has changed.
    if (library.policy != family.photo_policy()) {
      library.deletion = 0;
      picture_page();
      return;
    }
  }
#endif
  if (!c)
    return;
  library.until = at + 60000;
#if PIKOO_HAS_CAMERA
  if (library.photos) {
    if (c == 'm') {
      if (library.page == Page::Picture)
        request_item(MediaJob::Album);
      else
        home();
      return;
    }
    if (library.page == Page::Grid) {
      if (c == 'x') {
        close_library();
      } else if (c >= '1' && c <= '4')
        open_slot(c - '1');
      else if ((c == '<' && library.index >= 4) ||
               (c == '>' && library.index + 4 < library.total)) {
        library.index = c == '<' ? library.index - 4 : library.index + 4;
        request_item(MediaJob::Album);
      } else if (c == 'w') {
        library.tiles = {};
        library.photos = false;
        library.index = 0;
        if (round_policy.phase() != RoundPhase::Standby)
          round_standby(true);
        show_page(Page::Category,
                  "1 全部     2 故事\n3 笔记     4 报告\n5 计划", "12345x");
      }
      return;
    }
    if (library.page == Page::Picture) {
      if (c == 'd') {
        library.deletion = 0;
        show_page(Page::Choice, "",
                  library.selected_memory.id.empty() ? "d  x" :
                  library.selected_memory.photo_uid.empty() ? "df x" : "dfzx",
                  library.full);
      } else if (c == '<' || c == '>') {
        int next = int(library.index + library.slot) + (c == '>' ? 1 : -1);
        if (next < 0 || unsigned(next) >= library.total)
          return;
        if (unsigned(next / 4) == library.index / 4)
          open_slot(next % 4);
        else {
          library.adjacent = next % 4;
          library.index = (next / 4) * 4;
          request_item(MediaJob::Album);
        }
      }
      return;
    }
    if (library.page == Page::Choice || library.page == Page::Verify) {
      if (c == 'x')
        picture_page();
      else if (library.page == Page::Choice &&
               (c == 'd' || (c == 'f' && !library.selected_memory.id.empty()) ||
                (c == 'z' && !library.selected_memory.photo_uid.empty()))) {
        library.deletion = c;
        show_page(Page::Verify, "", "x", library.full);
      } else if (library.page == Page::Verify && c == 'k' &&
                 board::module_ack() && library.deletion) {
        if (library.deletion == 'f')
          erase_report(library.selected, 'f', library.selected_memory.id,
                       library.selected_memory.revision, false, true);
        else
          request_item(MediaJob::Delete);
      }
      return;
    }
    if (library.page == Page::Loading && library.deletion)
      return;
  }
#endif
  if (c == 'x') {
    if (library.page == Page::Home || library.page == Page::Consent ||
        library.page == Page::Notice || library.page == Page::Loading)
      close_library();
    else
      home();
    return;
  }
  if (c == 'k' && board::module_ack()) {
    if (library.page == Page::Consent) {
      set_file_consent(true);
      show_page(Page::Notice, "已选择启用，请检查 SD 状态", "x");
    } else if (library.page == Page::Remove)
      request_item(MediaJob::Delete);
    else if (library.page == Page::Confirm)
      request_item(MediaJob::Read);
    return;
  }
  if (library.page == Page::Home && (c == 'a' || c == 'w')) {
    library.photos = c == 'a';
    library.index = 0;
    library.category = pikoo::FileKind::None;
    if (library.photos)
      request_item(MediaJob::Album);
    else
      show_page(Page::Category, "1 全部     2 故事\n3 笔记     4 报告\n5 计划",
                "12345x");
  } else if (library.page == Page::Category && c >= '1' && c <= '5') {
    library.category =
        c == '1' ? pikoo::FileKind::None
                 : pikoo::FileKind(int(pikoo::FileKind::Story) + c - '2');
    request_item(MediaJob::Works);
  } else if (library.page == Page::Index) {
    if (c == 'y')
      request_item(MediaJob::Open);
    else if (c == '<' || c == '>') {
      if (c == '<' && library.index)
        --library.index;
      if (c == '>' && library.index + 1 < library.total)
        ++library.index;
      request_item(library.photos ? MediaJob::Album : MediaJob::Works);
    }
  } else if (library.page == Page::Picture || library.page == Page::Text) {
    if (c == 'd')
      show_page(Page::Remove,
                "删除当前文件？记忆保留\n短按 K1 确认\n" + library.selected.title,
                "x");
    else if (c == 'r' && library.page == Page::Text)
      show_page(Page::Confirm,
                "仅将本篇发送给语音服务\n短按 K1 确认朗读\n" +
                    library.selected.title,
                "x");
    else if (library.page == Page::Text) {
      if (c == '<' && library.page_number)
        --library.page_number;
      if (c == '>' && library.page_number + 2 < library.pages.size())
        ++library.page_number;
      display_text();
    }
  }
}
#endif
#if PIKOO_HAS_SD
void media_tick() {
  if (!media_pending)
    return;
  std::deque<MediaJob> results;
  {
    std::lock_guard<std::mutex> lock(media_lock);
    media_pending = false;
    results.swap(media_results);
  }
  for (auto &job : results) {
    if (job.generation != current_card())
      job.ok = false;
#if PIKOO_MOMENTS
    if (job.kind == MediaJob::Photo) {
      if (!job.token || job.token != job.capture.serial ||
          !snapshots.complete(job.capture.serial)) continue;
      const auto at = now();
      snapshot_stats.latency = uint32_t(at - job.capture.down);
      snapshot_stats.write_ms = job.write_ms;
      job.ok = job.ok && files_allowed;
      if (job.ok) ++snapshot_stats.saved;
      else ++snapshot_stats.failed;
      using board::lcd147::Mark;
      snapshot_stats.show(job.capture.lens, job.ok ? Mark::Good : Mark::Failed, at,
                          job.ok ? "none" : !strcmp(job.failure,"commit_unknown") ?
                          job.failure : job.generation != current_card() ? "card" : job.failure,
                          job.capture.serial, true);
      history.note(at, job.ok ? "snapshot_saved" : "snapshot_failed", job.capture.serial);
      if (job.ok && job.capture.target) {
        auto &target=*job.capture.target;
        // The signed sidecar covers the file number, time and JPEG digest.
        // Derive a stable opaque local handle. Always match the full seal.
        pikoo::EpisodePhoto link{job.file.seal.substr(0,32), target.id, job.file.seal,
                                 job.file.id, job.capture.captured};
        if (!family_ready || !photo_links.enqueue({std::move(link),target,
                                                 job.generation,job.capture.serial})) {
          ++snapshot_stats.unlinked;
          history.note(at,"link_skipped",job.capture.serial);
        }
        snapshot_stats.waiting = photo_links.count();
      }
      signal_display();
#if PIKOO_LIBRARY
      if (job.ok && library.card == job.generation && library.page == Page::Grid)
        request_item(MediaJob::Album);
#endif
      continue;
    }
#endif
    if (job.kind == MediaJob::Work) {
      backend.work_saved(job.token, job.ok);
    } else if (job.kind == MediaJob::Usb) {
      if (!muted || awake)
        continue;
      auto result = pikoo::object();
      cJSON_AddBoolToObject(result.get(), "ok", job.ok);
      if (job.maintenance == MediaJob::Inspect && job.ok) {
        cJSON_AddNumberToObject(result.get(), "temporary", job.temporary);
        cJSON_AddNumberToObject(result.get(), "without_signature", job.without_signature);
      }
      cJSON_AddNumberToObject(result.get(), "total", job.count);
      auto a = cJSON_AddArrayToObject(result.get(), "items");
      if (job.ok)
        for (auto &e : job.entries) {
          auto item = cJSON_CreateObject();
          cJSON_AddStringToObject(item, "title", e.title.c_str());
          cJSON_AddNumberToObject(item, "id", e.id);
          cJSON_AddNumberToObject(item, "kind", int(e.kind));
          cJSON_AddNumberToObject(item, "created", e.created);
          cJSON_AddItemToArray(a, item);
        }
      printf("PIKOO_FILES %s\n", pikoo::json(result.get()).c_str());
#if PIKOO_LIBRARY
    } else
      library_result(job);
#else
    }
#endif
  }
}
#endif
