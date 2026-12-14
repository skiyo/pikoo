// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_policy.hpp"
namespace pikoo {
// Only the removable-media writer needs a destination. No file kind is
// assigned to a conversation, task or memory.
enum class FileKind { None, Photo, Story, Note, Report, Plan };
struct WorkProduct {
  FileKind kind = FileKind::None;
  std::string title, body;
  static constexpr size_t Limit = 8192;
};
inline FileKind requested_product(const TurnPolicy &t) {
  if (t.negative() || t.denied_read() || !t.save_text().empty() ||
      t.has({"写了",     "写过",       "谁写",           "写的",     "说过",
             "看看",     "以前",       "我正在",         "能写吗",   "what did",
             "did we",   "have we",    "we wrote",       "别存",     "别保存",
             "不要保存", "不要记录",   "别记录",         "不保存",   "不存",
             "不要存",   "不用保存",   "别记",           "不要记",   "怎么写",
             "如何写",   "写过",       "读一下",         "读一遍",   "怎么做",
             "how to",   "don't save", "off the record", "read back"}))
    return FileKind::None;
  if (!t.has({"写", "创作", "整理", "制作", "做一份", "做个", "制定", "拟一份",
              "生成", "编一份", "做份", "write ", "create ", "draft ",
              "prepare ", "make ", "produce "}))
    return FileKind::None;
  if (t.has({"笔记", "学习资料", "notes", "study guide"}))
    return FileKind::Note;
  if (t.has({"报告", "调研结果", "report"}))
    return FileKind::Report;
  if (t.has({"计划", "方案", "日程表", "plan", "schedule"}))
    return FileKind::Plan;
  if (t.has({"故事", "童话", "小说", "story", "tale"}))
    return FileKind::Story;
  return FileKind::None;
}
} // namespace pikoo
