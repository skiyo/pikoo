// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_agent.hpp"
#include <algorithm>
#include <ctime>
#include <initializer_list>
namespace pikoo {
inline bool timezone_minutes(const std::string &z, int &minutes) {
  if (z == "Asia/Shanghai" || z == "UTC") {
    minutes = z == "UTC" ? 0 : 480;
    return true;
  }
  if (z.size() != 9 || z.compare(0, 3, "UTC") || (z[3] != '-' && z[3] != '+') ||
      z[6] != ':' || z.find_first_not_of("0123456789", 4) != 6 ||
      z.find_first_not_of("0123456789", 7) != z.npos)
    return false;
  int m = atoi(z.c_str() + 7), h = atoi(z.c_str() + 4);
  if (m >= 60 || h * 60 + m > 840)
    return false;
  minutes = (z[3] == '-' ? -1 : 1) * (h * 60 + m);
  return true;
}
inline std::string clock_local(const std::string &zone, time_t epoch,
                               int days = 0) {
  int minutes = 0;
  if (epoch < 1700000000 || !timezone_minutes(zone, minutes) || days < 0 ||
      days > 14)
    return {};
  epoch += minutes * 60 + days * 86400;
  std::tm local{};
  char stamp[48] = {};
  if (!gmtime_r(&epoch, &local) ||
      !strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S %A", &local))
    return {};
  return stamp;
}
// This filter never triggers a command. The model selects a tool and the
// session task checks its authority against only the latest user utterance.
struct TurnPolicy {
  std::string user;
  explicit TurnPolicy(std::string s) : user(std::move(s)) {
    for (auto &c : user)
      if (c >= 'A' && c <= 'Z')
        c += 32;
  }
  bool has(std::initializer_list<const char *> terms) const {
    for (auto s : terms)
      if (user.find(s) != user.npos)
        return true;
    return false;
  }
  bool negative() const {
    return user.empty() ||
           has({"你能看到",     "你看得到",    "已经打开",     "打开了吗",
                "是否打开",     "开着吗",      "关着吗",       "如何",
                "怎么打开",     "怎么关闭",    "会不会拍",     "别调",
                "不许",         "不允许",      "不用开",       "不是让",
                "别记",         "请勿",        "说过",         "书上写",
                "网页上",       "can you see", "already open", "is the camera",
                "is my camera", "is it on",    "is it off",    "what does",
                "what happens", "read aloud",  "not now",      "without "}) ||
           has({"别给",     "别拍",   "别开",    "别关",      "别把",
                "不要",     "不用拍", "不想",    "不准",      "禁止",
                "不能",     "没有让", "如果",    "假如",      "比如",
                "举例",     "念一遍", "这么说",  "他说",      "她说",
                "什么意思", "怎么说", "翻译",    "“",         "「",
                "‘",        "《",     "\"",      "don't",     "don’t",
                "do not",   "never ", "not to ", "if you",    "what if",
                "suppose ", "said ",  "quote",   "translate", "example",
                "how do",   "how to", "means "});
  }
  bool weather() const {
    return has({"天气", "晴天", "雨", "降水", "下雪", "气温", "多少度",
                "穿什么", "出门", "预报", "适合出去", "weather", "rain",
                "temperature", "forecast", "snow", "wear outside"});
  }
  bool personal() const {
    return weather() || has({"喜欢", "偏好", "记得", "记忆", "我叫", "我的",
                             "我们家", "favorite", "favourite", "remember",
                             "my ", "i like", "prefer"});
  }
  bool eligible(const std::string &n, const cJSON *args = nullptr) const {
    auto a = text(args, "action");
    if (n == "device_status" || n == "device_capabilities" ||
        n == "body_get_state" || n == "memory_search" || n == "memory_list" ||
        n == "clock_now")
      return true;
    if (n == "weather_forecast")
      return weather();
    if (n == "web_search" || n == "read_webpage")
      return !weather();
    if (n == "family_list" && text(args, "operation") == "list")
      return true;
    if (n == "camera_control" && a == "status")
      return true;
    if (negative())
      return false;
    if (n == "memory_clear" ||
        (n == "family_list" && text(args, "operation") == "clear"))
      return has({"确认", "confirm"}) &&
             has({"清空", "全部删除", "clear", "delete all"}) &&
             (n == "memory_clear" ? has({"记忆", "memory", "memories"})
                                  : has({"清单", "待办", "list", "todo"}));
    if (n == "memory_update")
      return has({"改一下", "更新", "更正", "改为", "改成", "纠正", "update",
                  "correct", "change my", "replace"});
    if (n == "memory_save")
      return has({"记住", "记一下", "记下来", "记到", "记下", "保存",
                  "remember that", "remember my", "remember this", "save ",
                  "remember i ", "remember me", "memorize"}) &&
             !has({"你记住了", "记住了吗", "do you remember",
                   "did you remember", "can you recall"});
    if (n == "memory_forget")
      return has(
          {"忘掉", "忘记", "删除", "删掉", "forget", "delete", "remove"});
    if (n == "family_list")
      return has({"清单", "购物", "待办", "todo", "to-do", "shopping", "list"});
    if (n == "camera_control") {
      bool capture =
          has({"拍照", "拍一", "拍下", "拍张", "照一张", "帮我看", "看看这",
               "读一下这", "读这", "识别这", "take a photo", "take a picture",
               "take one", "snap a", "capture", "look at this", "read this",
               "what is this", "what's this"});
      bool lens = has(
          {"相机", "摄像", "镜头", "取景", "camera", "viewfinder", "preview"});
      bool open = lens && has({"打开", "开启", "启动", "开一下", "open",
                               "enable", "turn on", "start"});
      bool close = lens && has({"关闭", "关掉", "关上", "停止", "收起", "close",
                                "turn off", "disable", "stop"});
      if (!args)
        return capture || lens;
      return a == "capture" ? capture
             : a == "open"  ? (open || capture)
                            : a == "close" && close;
    }
    if (n == "display_power" || n == "body_set_display") {
      bool screen = has({"屏幕", "屏", "背光", "显示", "眼睛", "screen",
                         "display", "backlight", "eyes"});
      if (n == "body_set_display")
        return has({"亮度", "亮一点", "暗一点", "亮点", "暗点", "brightness",
                    "brighter", "dimmer", "dim the"}) &&
               !has({"灯环", "灯光", "ring light"});
      bool on = has({"开屏", "亮屏", "打开", "点亮", "开启", "turn on", "wake",
                     "switch on", "screen on"});
      bool off = has({"关屏", "熄屏", "息屏", "关掉", "关闭", "熄灭",
                      "turn off", "switch off", "screen off"});
      return screen && (!args       ? (on || off)
                        : a == "on" ? on
                                    : a == "off" && off);
    }
    if (n == "body_set_audio")
      return has({"声音", "音量", "大声", "小声", "响点", "轻点", "volume",
                  "louder", "quieter", "softer", "turn it down",
                  "turn it up"}) &&
             !has({"多少", "多大", "how loud", "what is", "what's"});
    if (n == "rgb_control")
      return has({"灯环", "灯光", "待机灯", "关灯", "开灯", "ring light", "led",
                  "idle light"});
    if (n == "body_perform") {
      bool sleep = has({"待机", "休息", "再见", "不用了", "晚安", "睡觉",
                        "standby", "go to sleep", "goodbye", "bye bye",
                        "good night", "take a rest"});
      bool mute = has({"麦克风", "关麦", "静音", "microphone", "mute mic"});
      bool stop = has({"停一下", "别说了", "停下", "安静", "打断", "停止说",
                       "stop speaking", "stop talking", "quiet", "pause"});
      bool eyes = has({"眼", "笑", "表情", "看左", "看右", "向左", "向右",
                       "blink", "wink", "look left", "look right",
                       "look forward", "smile", "expression"});
      if (!args)
        return sleep || mute || stop || eyes;
      if (a == "mute_microphone")
        return mute && has({"关", "静音", "mute", "turn off", "disable"}) &&
               !has({"unmute"});
      return a == "sleep" ? sleep : a == "stop_speaking" ? stop : eyes;
    }
    // A new actuator needs an explicit rule before the model can call it.
    return false;
  }
};
} // namespace pikoo
