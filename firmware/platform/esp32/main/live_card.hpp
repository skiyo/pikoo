// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace pikoo::live_media {
// A USB-only blind check. The answer is chosen locally and never appears
// in the prompt, metadata, device log or a persisted conversation.
struct TestCard {
  unsigned width = 0, index = 0;
  unsigned height() const { return width*3/4; }
  bool valid() const { return (width==224 || width==320) && index<12; }
  bool draw(uint8_t *dst, size_t capacity) const {
    if (!valid() || !dst || capacity<size_t(width)*height()*2) return false;
    constexpr uint16_t colors[]={0xf800,0x001f,0x07e0,0xffe0};
    const int radius=int(height())/3;
    for (int y=0;y<int(height());++y) {
      const int dy=y-int(height())/2;
      for (int x=0;x<int(width);++x) {
        const int dx=x-int(width)/2;
        const int ax=dx<0 ? -dx : dx;
        const bool inside=index%3==0 ? dx*dx+dy*dy<=radius*radius :
                          index%3==1 ? ax<=radius && dy>=-radius && dy<=radius :
                          dy>=-radius && dy<=radius && 2*ax<=dy+radius;
        const auto pixel=inside ? colors[index/3] : 0xffff;
        *dst++=uint8_t(pixel>>8);
        *dst++=uint8_t(pixel);
      }
    }
    return true;
  }
  static void lower(std::string &s) {
    for (auto &c:s) if (c>='A' && c<='Z') c=char(c+('a'-'A'));
  }
  bool matches(std::string s) const {
    if (!valid() || s.empty() || s.size()>512) return false;
    lower(s);
    for (auto deny:{"unknown","unavailable","not ","can't","cannot","no ","无法","没有","不是","不确定"})
      if (s.find(deny)!=s.npos) return false;
    auto word=[&](const char *name) {
      const auto letter=[](char c){return c>='a' && c<='z';};
      auto n=std::char_traits<char>::length(name);
      for (auto p=s.find(name);p!=s.npos;p=s.find(name,p+1))
        if ((!p || !letter(s[p-1])) && (p+n==s.size() || !letter(s[p+n]))) return true;
      return false;
    };
    const char *colors[]={"red","blue","green","yellow"};
    const char *cn[]={"红","蓝","绿","黄"};
    for (unsigned i=0;i<4;++i)
      if ((word(colors[i]) || s.find(cn[i])!=s.npos) != (i==index/3)) return false;
    const bool shapes[]={word("circle") || word("round") || s.find("圆")!=s.npos,
                         word("square") || s.find("方形")!=s.npos || s.find("方块")!=s.npos,
                         word("triangle") || s.find("三角")!=s.npos};
    for (unsigned i=0;i<3;++i) if (shapes[i]!=(i==index%3)) return false;
    return true;
  }
};
} // namespace pikoo::live_media
