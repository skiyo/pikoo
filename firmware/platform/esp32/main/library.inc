// SPDX-License-Identifier: Apache-2.0
// Library state belongs to the session. Renderer and touch worker exchange
// only immutable page snapshots and revision-bound gestures.
#if PIKOO_LIBRARY
struct ShelfPage {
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
  Picture,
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
#endif
  shelf_shown = 0;
  shelf_at = 0;
  shelf_event = 0;
  shelf_revision = shelf.revision;
  shelf_open = page != Page::Closed;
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
  return revision && revision == shelf_shown && revision == shelf_revision &&
         time && now() >= time + 600 && !keys_block_send && display_enabled &&
         display_ready && module_seen && board::lcd147::screen_visible() &&
         board::lcd147::transfer_healthy();
}
void shelf_post(uint32_t revision, char key) {
  if (!library_gate(revision))
    return;
  uint64_t none = 0;
  shelf_event.compare_exchange_strong(none,
                                      (uint64_t(revision) << 8) | uint8_t(key));
}
void shelf_touch(int angle, board::lcd147::Point point) {
  auto page = shelf_copy();
  auto panel = board::lcd147::panel(angle);
  if (point.x >= 0 && point.x < panel.width && point.y >= panel.height - 46 &&
      point.y < panel.height && !page.buttons.empty())
    shelf_post(
        page.revision,
        page.buttons[size_t(point.x) * page.buttons.size() / panel.width]);
}
void home() {
  library.body.clear();
  library.pages.clear();
  library.selected = {};
  library.card = current_card();
  if (!sd_enabled)
    show_page(Page::Notice, "请通过 USB 启用 SD 插件", "x");
  else if (!files_allowed)
    show_page(Page::Consent,
              "SD 卡文件可由持卡人读取。\n保存照片及创作成品？\n短按 K3 同意，点 "
              "× 返回",
              "x");
  else if (!library.card)
    show_page(Page::Notice, "请检查 SD 卡并重新挂载", "x");
  else
    show_page(Page::Home, "本机文件\n\n  相册       我的作品\n长按 K2 退出",
              "awx");
}
void request_item(MediaJob::Kind kind) {
  MediaJob job(kind);
  job.generation = library.card;
  job.offset = library.index;
  job.category = library.category;
  job.file = library.selected;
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
void library_result(MediaJob &job) {
  if (library.page != Page::Loading || library.serial != job.token ||
      library.card != job.generation)
    return;
  if (!job.ok) {
    show_page(Page::Notice, "文件不可用或校验失败", "x");
    return;
  }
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
    show_page(Page::Picture, "", "dx", job.image);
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
  if (shelf_exit.exchange(false) && shelf_open) {
    const bool reading = reader_pending();
    close_library();
    if (reading) round_standby();
    return;
  }
  if (shelf_request.exchange(false) && !shelf_open && !local_wake_test() &&
#if PIKOO_HAS_CAMERA
      photo_flow.stage() == PhotoStage::Idle &&
#endif
      round_policy.phase() == RoundPhase::Standby && !active &&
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
  if (at > library.until || !display_ready || !display_enabled ||
      !touch_ready || !module_seen || local_wake_test() ||
      (library.card && library.card != current_card()) ||
      (!reader_pending() &&
       (active || round_policy.phase() != RoundPhase::Standby))) {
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
  if (!c)
    return;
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
                "删除当前文件？记忆保留\n短按 K3 确认\n" + library.selected.title,
                "x");
    else if (c == 'r' && library.page == Page::Text)
      show_page(Page::Confirm,
                "仅将本篇发送给语音服务\n短按 K3 确认朗读\n" +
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
    if (job.kind == MediaJob::Work) {
      backend.work_saved(job.token, job.ok);
    } else if (job.kind == MediaJob::Usb) {
      if (!muted || awake)
        continue;
      auto result = pikoo::object();
      cJSON_AddBoolToObject(result.get(), "ok", job.ok);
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
#if PIKOO_HAS_CAMERA
    } else if (job.kind == MediaJob::Photo) {
      if (saving_photo == job.token)
        saving_photo = 0;
      if (job.ok)
        saved_photo = job.token;
      auto shot = photo_snapshot();
      if (shot.stage == PhotoStage::Review && shot.photo == job.token)
        publish_photo(shot.image, job.ok ? "SAVED" : "NOT SAVED");
#endif
#if PIKOO_LIBRARY
    } else
      library_result(job);
#else
    }
#endif
  }
}
#endif
