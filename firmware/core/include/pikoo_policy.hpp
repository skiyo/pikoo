// Copyright 2026 Pikoo contributors. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pikoo_agent.hpp"
#include <algorithm>
#include <ctime>
#include <initializer_list>
#include <string_view>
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
  // Deliberately small grammar for irreversible bulk actions. An
  // affirmative phrase alone never grants an execution ticket.
  std::string clear_target(bool confirmation) const {
    std::string phrase = user;
    for (auto mark : {"。", "，", ",", ".", "!", "！"})
      for (auto i = phrase.find(mark); i != phrase.npos; i = phrase.find(mark))
        phrase.erase(i, std::string(mark).size());
    for (auto prefix : {"pikoo ", "pikoo", "请", "please "})
      if (!phrase.rfind(prefix, 0)) phrase.erase(0, std::string(prefix).size());
    if (confirmation) {
      bool found = false;
      for (auto prefix : {"我确认", "确认", "i confirm ", "confirm "}) {
        if (phrase.rfind(prefix, 0)) continue;
        phrase.erase(0, std::string(prefix).size());
        found = true;
        break;
      }
      if (!found) return {};
    }
    if (phrase == "清空记忆" || phrase == "清空所有记忆" ||
        phrase == "clear all memories" || phrase == "clear memory")
      return "memory";
    // A literal title or goal. No inferred categories or model-supplied
    // selectors can authorize a group operation.
    if (!negative()) {
      for (auto pattern :
           {std::pair<const char *, const char *>{"清空所有", "记忆"},
            {"把所有", "记忆清空"},
            {"清空", "记忆"},
            {"clear all ", " memories"}}) {
        std::string start = pattern.first, end = pattern.second;
        if (phrase.rfind(start, 0) ||
            phrase.size() <= start.size() + end.size() ||
            phrase.compare(phrase.size() - end.size(), end.size(), end))
          continue;
        auto name = phrase.substr(start.size(),
                                  phrase.size() - start.size() - end.size());
        if (name.size() >= 2 && name.size() <= 96 &&
            name.find_first_of("/\\*?%_") == name.npos)
          return "match/" + name;
      }
    }
    if (phrase == "清空购物清单" || phrase == "clear my shopping list" ||
        phrase == "clear the shopping list") return "shopping";
    if (phrase == "清空待办" || phrase == "清空待办清单" ||
        phrase == "clear my todo list" || phrase == "clear the todo list") return "todo";
    return {};
  }
  bool negative() const {
    return user.empty() ||
           has({"不", "别", "勿", "禁止", "没确认", "没让", "没有说", "没有让",
                "并非", "先等等", "要是", "假设", "如果", "假如", "比如", "举例",
                "能否", "为什么", "有没有", "说过", "刚才说", "说的是", "说打开",
                "说待机", "说清空", "他说", "她说", "这么说", "照着念", "念一遍",
                "怎么", "取消", "什么意思", "翻译", "书上写", "网页上", "你能看到",
                "你看得到", "已经打开", "打开了吗", "是否打开", "开着吗", "关着吗",
                "如何", "“", "”", "「", "『", "‘", "《", "\"",
                "not ", "no ", "no, ", "don t ", "do n’t ", "instead of ", "n’t ",
                "n't ", "dont ", "don't", "don’t", "cancel ", "pretend ",
                "hypothetically", "if i ", "if we ", "do i ", "did i ", "would it ",
                "did you ", "why ", "whether ", "can you see", "already open",
                "is the camera", "is my camera", "is it on", "is it off", "what does",
                "what happens", "read aloud", "without ", "do not", "never ", "if you",
                "what if", "suppose ", "said ", "quote", "translate", "example",
                "how do", "how to", "means "});
  }
  // Only a leading imperative grants save permission. Negation inside
  // its object ("remember I don't eat nuts") belongs to the fact.
  std::string save_text() const {
    if (has({"如果","举例","比如","别记","不要记","不许记","先别","算了","取消",
             "不，","不,","假设","翻译","他说","她说","记住了吗","记住了",
             "“","”","「","」","\"","quote ","if i ","cancel","never mind",
             "don't remember","do not remember","password","密码","密钥","token=", "api key", "api_key", "secret key", "bearer ", "sk-", "验证码", "口令",
             "购物清单","待办清单","shopping list","todo list"})) return {};
    std::string s=user;
    for (std::string p: {"pikoo，","pikoo, ","pikoo ","请","麻烦你","帮我","please ","could you "})
      if (!s.rfind(p,0)) s.erase(0,p.size());
    for (std::string p: {"记住","记一下","记下来","记到","记下","保存",
                         "remember that ","remember ","save ","memorize "}) {
      if (s.rfind(p,0)) continue;
      s.erase(0,p.size());
      for (std::string end: {"。",".","！","!","好吗？","好吗?","好吗","好不好"})
        if (s.size()>=end.size() && s.compare(s.size()-end.size(),end.size(),end)==0)
          s.resize(s.size()-end.size());
      if (s.find('?')!=s.npos || s.find("？")!=s.npos || s.find("吗")!=s.npos ||
          s.find("什么")!=s.npos || s.find("了没")!=s.npos) return {};
      return s;
    }
    return {};
  }
  bool denied_read() const {
    return has({"别查","不要查","别说","不要说","不要读","别读","别记","不要记","如果","举例","假设",
                "翻译","“","”","「","」","\"","do not","don't","translate ","quote ","if i ",
                "not remember","不要列出","别列出"});
  }
  bool list_memory() const {
    if (denied_read()) return false;
    return has({"所有记忆","全部记忆","列出记忆","有哪些记忆","记住了什么",
                "都记住","列出我的偏好","list my preferences","list memories",
                "list my memories","all memories","what do you remember about me"}) &&
           !has({"清空","忘","删","clear ","delete ","forget "});
  }
  bool memory_read() const {
    if (denied_read()) return false;
    return list_memory() || has({"你记得","还记得","我的名字","我叫什么","我叫啥","喜欢什么","我的口味","我不吃什么",
          "我的偏好","我的记忆","我们家","家里有谁","记住了哪些","家庭成员",
          "do you remember","my name","my favorite","my favourite","my family",
          "what does","what do i like","my preferences","查找记忆","查询记忆",
          "search memories","更正","改成","改为","更新","忘掉","忘记","删掉",
          "删除","update ","forget ","correct ","delete "});
  }
  // Decide whether a finished written deliverable was explicitly requested.
  // Its subject and eventual destination are irrelevant to this permission.
  bool wants_document() const {
    if (negative() || denied_read() || !save_text().empty() ||
        has({"写了", "写过",   "谁写",   "写的",     "写什么",   "写作业",
             "写字", "看看",   "我正在", "读一下",   "读一遍",   "阅读",
             "朗读", "记住",   "记忆",   "待办",     "购物清单", "写入",
             "写到", "有什么", "什么是", "哪个",     "哪些",     "有谁",
             "吗",   "?",      "？",     "清空",     "删除",     "聊天",
             "密码", "密钥",   "验证码", "对话原文", "转写"}) ||
        has({"what is ", "what are ", "which ", "who ", "what did", "did we",
             "have we", "we wrote", "off the record", "read back", "remember ",
             "memories", "shopping list", "todo list", "password", "api key",
             "transcript", "chat history"}))
      return false;
    std::string_view request = user;
    for (auto prefix :
         {"pikoo，", "pikoo, ", "pikoo ", "请", "麻烦你", "帮我", "给我",
          "我们一起", "一起", "please ", "could you ", "can you "})
      if (!request.rfind(prefix, 0))
        request.remove_prefix(std::string_view(prefix).size());
    for (auto verb :
         {"写", "创作", "起草", "撰写", "拟一份", "制定", "整理成", "整理一份",
          "编写", "编一首", "write ", "compose ", "draft "})
      if (!request.rfind(verb, 0) &&
          request.size() > std::string_view(verb).size())
        return true;
    // A compound request can contain an explicit written output after
    // the initial instruction. Do not treat discussion as an order.
    if (!request.rfind("调研", 0) || !request.rfind("研究", 0) ||
        !request.rfind("research ", 0))
      return has(
          {"写份", "写一", "写成", "整理成", "出一份", "write a ", "draft a "});
    bool creation = false;
    for (auto verb : {"整理", "制作", "做一份", "做个", "做份", "生成",
                      "create ", "prepare ", "make ", "produce "})
      if (!request.rfind(verb, 0))
        creation = true;
    if (!creation)
      return false;
    return has({"写份",     "写一",     "写成",     "整理成",
                "文档",     "笔记",     "报告",     "方案",
                "故事",     "计划",     "学习资料", "今天学到的",
                "markdown", "document", "write a ", "notes",
                "report",   "plan",     "story",    "study guide"});
  }
  bool task_context() const {
    // Data isolation only. Asking for work never grants household access.
    return wants_document() ||
           has({"帮我写",  "写一",      "写份",     "讲个",      "讲一",
                "制作",    "调研",      "整理一",   "进度",      "接着",
                "继续",    "上次的",    "给我编",   "创作",      "写个",
                "做个",    "写篇",      "一起做",   "故事",      "游戏",
                "story",   "stories",   "game",     "tell me a", "write ",
                "create ", "generate ", "continue "});
  }
  bool weather() const {
    if (denied_read() || has({"我叫","名字","故事","记住","story","name is","remember ",
                              "写首", "写一首", "写个", "编个", "write ", "poem",
                              "别用默认", "不要用默认", "不用默认"})) return false;
    if (has({"天气", "晴天", "下雨", "有雨", "降雨", "雨天", "降水", "下雪", "气温", "多少度",
             "穿什么", "出门", "预报", "适合出去", "适合放风筝", "能出去放风筝",
             "weather", "temperature", "forecast", "snow", "wear outside"})) return true;
    // "train" and "brain" must not opt a turn into private weather defaults.
    for (auto i = user.find("rain"); i != user.npos; i = user.find("rain", i+4))
      if (!i || user[i-1] < 'a' || user[i-1] > 'z') return true;
    return false;
  }
  bool personal() const {
    return weather() || has({"喜欢", "偏好", "记得", "记忆", "我叫", "我的",
                             "我们家", "favorite", "favourite", "remember",
                             "my ", "i like", "prefer"});
  }
  // Bind the values to entire argument slots, never to arbitrary substrings.
  // A separate search clause may follow a list command in the same turn.
  bool list_change(const cJSON *args, bool shopping) const {
    using V = std::string_view;
    V phrase(user);
    auto trim = [](V value) {
      while (!value.empty() && value.front() == ' ')
        value.remove_prefix(1);
      while (!value.empty() && value.back() == ' ')
        value.remove_suffix(1);
      return value;
    };
    auto take = [&](V part, bool end = false) {
      if (part.size() > phrase.size() ||
          phrase.substr(end ? phrase.size() - part.size() : 0, part.size()) !=
              part)
        return false;
      if (end)
        phrase.remove_suffix(part.size());
      else
        phrase.remove_prefix(part.size());
      phrase = trim(phrase);
      return true;
    };
    phrase = trim(phrase);
    for (V prefix : {"pikoo，", "pikoo, ", "pikoo ", "请", "麻烦你", "帮我",
                     "please ", "could you "})
      take(prefix);
    for (V marker : {"，然后搜索", ", then search ", " and then search "})
      phrase = phrase.substr(0, phrase.find(marker));
    for (V mark : {"。", "！", "!", "."})
      take(mark, true);
    auto op = text(args, "operation");
    auto entry = text(args, "entry"), next = text(args, "replacement");
    auto normalize = [](std::string &value) {
      for (auto &ch : value)
        if (ch >= 'A' && ch <= 'Z')
          ch += 32;
    };
    normalize(entry);
    normalize(next);
    if (entry.empty() || (op == "replace" && next.empty()))
      return false;
    auto replace_pair = [&](V sep) {
      const auto at = phrase.find(sep);
      return at != V::npos && phrase.find(sep, at + sep.size()) == V::npos &&
             trim(phrase.substr(0, at)) == entry &&
             trim(phrase.substr(at + sep.size())) == next;
    };
    if (has({"shopping", "todo", "to-do", "to do list"})) {
      if (shopping ? !take("shopping list", true)
                   : !(take("todo list", true) || take("to-do list", true) ||
                       take("to do list", true)))
        return false;
      if (!take(" my", true))
        take(" the", true);
      if (op == "replace") {
        if (!take(" on", true) && !take(" in", true))
          return false;
        return (take("replace ") && replace_pair(" with ")) ||
               (take("change ") && replace_pair(" to "));
      }
      if (op == "add")
        return (take(" to", true) || take(" on", true)) &&
               (take("add ") || take("put ") || take("append ")) &&
               phrase == entry;
      return op == "remove" && take(" from", true) &&
             (take("remove ") || take("delete ")) && phrase == entry;
    }
    take("把");
    if (!take("在"))
      take("从");
    take("我的");
    V list = shopping ? "购物清单" : "待办清单";
    if (op == "add" &&
        (take(list, true) || (!shopping && take("待办", true)))) {
      for (V verb : {"加到", "加入", "添加到", "放进", "记到", "列入"})
        if (take(verb, true))
          return phrase == entry;
      return false;
    }
    bool leading_delete =
        op == "remove" && (take("删除") || take("移除") || take("去掉") ||
                           take("删掉") || take("划掉"));
    if (!take(list) && (shopping || !take("待办")))
      return false;
    take("里");
    take("的");
    if (op == "add")
      return (take("加上") || take("加入") || take("添加") || take("放进") ||
              take("列入") || take("加")) &&
             phrase == entry;
    if (op == "remove") {
      if (leading_delete)
        return phrase == entry;
      for (V verb : {"删除", "移除", "去掉", "删掉", "划掉"})
        if (take(verb) || take(verb, true))
          return phrase == entry;
    }
    return op == "replace" && (replace_pair("改为") || replace_pair("改成") ||
                               replace_pair("换成") || replace_pair("替换为") ||
                               replace_pair("替换成"));
  }
  bool eligible(const std::string &n, const cJSON *args = nullptr) const {
    auto a = text(args, "action");
    if (n == "device_status" || n == "device_capabilities" ||
        n == "body_get_state" ||
        n == "clock_now")
      return true;
    // A stored sentence can describe an action. It grants no permission
    // to carry out the action or expose unrelated records.
    if (n == "memory_save") return !save_text().empty();
    if (!save_text().empty()) return false;
    if (n == "memory_list")
      return list_memory() && !task_context();
    if (n == "memory_search")
      return memory_read() && !task_context();
    if (n == "weather_forecast")
      return weather();
    if (n == "web_search" || n == "read_webpage")
      return !weather();
    // These tools combine reads and writes. Offer their schema for a
    // read question, then authorize the actual operation independently.
    if (n == "family_list" && (!args || text(args, "operation") == "list")) {
      bool shop=has({"购物","shopping"}), todo=has({"待办","todo","to-do","to do list"});
      if (!args) return shop || todo || has({"清单","list"});
      auto group=text(args,"group");
      return !denied_read() && (group.empty() ? shop || todo :
                               group=="shopping" ? shop : group=="todo" && todo);
    }
    if (n == "camera_control" &&
        (a == "status" || (!args && has({"相机", "摄像", "镜头", "camera", "viewfinder"}))))
      return true;
    if (n == "body_perform" && (user == "别说了" || user == "不用了"))
      return !args || a == (user == "别说了" ? "stop_speaking" : "sleep");
    if (negative()) return false;
    if (has({"是什么状态", "什么情况", "了吗", "有没有", "知道吗", "你知道", "告诉我",
             "里面有什么", "清单里有什么", "清单有什么", "清单有哪些", "清单里有哪些",
             "我想知道", "是啥意思", "能看到吗", "可以看到吗", "what's in my", "what is in my",
             "怎么回事", "目前", "现在是", "还在", "what is the", "is it ", "is my ",
             "did we ", "what are", "tell me ", "explain ", "can i ", "am i "}))
      return false;
    const bool household = n == "family_list" || n.rfind("memory_", 0) == 0;
    if (household && has({"有什么", "有哪些", "看看", "查一下", "查询", "多少",
                          "能不能", "是否", "吗", "么", "？", "?", "what ", "what's",
                          "show ", "tell me", "read ", "which ", "how many", "can i "}))
      return false;
    if (n == "memory_clear" ||
        (n == "family_list" && text(args, "operation") == "clear"))
      return clear_target(true) == (n == "memory_clear" ? "memory" : text(args, "group")) &&
             !clear_target(true).empty();
    const bool shopping = has({"购物", "shopping"});
    const bool todo = has({"待办", "todo", "to-do", "to do list"});
    if (n == "family_list") {
      if (!args) return false;
      if (shopping == todo || text(args, "group") != (shopping ? "shopping" : "todo"))
        return false;
      if (has({"清空", "全部", "所有", "clear ", " all ", "、", "或者", " or ",
               "还是", "先别", "改成了", "删掉了", "删除了", "加入了"}))
        return false;
      return list_change(args, shopping);
    }
    if (household && (shopping || todo || has({"清单", "list ", "清空", "clear ", "全部删除", "delete all"})))
      return false;
    if (n == "memory_update")
      return has({"记忆", "记录", "偏好", "信息", "名字", "memory", "record", "preference",
                  "profile", "my name"}) &&
             has({"改一下", "更新", "更正", "改为", "改成", "纠正", "update",
                  "correct", "change my", "replace"});
    if (n == "memory_forget")
      return has({"记忆", "记录", "偏好", "memory", "preference", "record"}) &&
             has({"忘掉", "忘记", "删除", "删掉", "forget ", "delete ", "remove "});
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
      return a == "open"  ? (open || capture)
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
