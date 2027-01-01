#include "Layout.h"

namespace layout {
namespace {

const std::string kNoHead = "、。，．・」』）！？ー…〜ぁぃぅぇぉっゃゅょァィゥェォッャュョ々";
const std::string kNoTail = "「『（";

bool in(const std::string& set, const std::string& c) { return set.find(c) != std::string::npos; }

std::vector<std::string> split(const std::string& s) {
  std::vector<std::string> out;
  for (size_t i = 0; i < s.size();) {
    const size_t n = charBytes(s, i);
    out.push_back(s.substr(i, n));
    i += n;
  }
  return out;
}

int unit(const std::string& c) { return c.size() == 1 ? 1 : 2; }

}  // namespace

size_t charBytes(const std::string& s, size_t i) {
  const unsigned char c = s[i];
  const size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
  return n < s.size() - i ? n : s.size() - i;
}

int width(const std::string& s) {
  int w = 0;
  for (const auto& c : split(s)) w += unit(c);
  return w;
}

int length(const std::string& s) { return (int)split(s).size(); }

std::string head(const std::string& s, int n) {
  size_t i = 0;
  while (n-- > 0 && i < s.size()) i += charBytes(s, i);
  return s.substr(0, i);
}

std::vector<std::string> wrap(const std::string& s, int columns) {
  const auto chars = split(s);
  std::vector<std::string> lines;
  size_t from = 0;
  while (from < chars.size()) {
    size_t to = from;
    for (int w = 0; to < chars.size() && w + unit(chars[to]) <= columns * 2; ++to) w += unit(chars[to]);
    if (to == from) ++to;  // 1文字も入らない幅でも、必ず進む
    if (to < chars.size()) {
      size_t cut = to;
      while (cut > from + 1 && (in(kNoHead, chars[cut]) || in(kNoTail, chars[cut - 1]))) --cut;
      if (cut > from + 1) to = cut;  // 禁止の字ばかりが続くときは、そのまま切る
    }
    std::string line;
    for (; from < to; ++from) line += chars[from];
    lines.push_back(line);
  }
  return lines;
}

}  // namespace layout
