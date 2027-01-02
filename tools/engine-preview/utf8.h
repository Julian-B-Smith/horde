#pragma once
// Text a page can be sent. WebKit drops a whole script that isn't valid UTF-8, without an error, so one byte of a damaged
// file would cost the page every list and reply in that frame.
#include <string>
#include <string_view>

namespace preview {

// The length of the character at `at`, 0 where it isn't one: cut short, overlong, a surrogate, past U+10FFFF.
inline std::size_t utf8_length(std::string_view s, std::size_t at) {
  const auto byte = [&](std::size_t i) { return i < s.size() ? static_cast<unsigned char>(s[i]) : 0u; };
  const unsigned c = byte(at), d = byte(at + 1);
  if (c < 0x80) return 1;
  const std::size_t n = c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
  for (std::size_t i = 1; i < n; ++i) if ((byte(at + i) & 0xC0) != 0x80) return 0;
  if ((c == 0xE0 && d < 0xA0) || (c == 0xED && d > 0x9F) || (c == 0xF0 && d < 0x90) || (c == 0xF4 && d > 0x8F)) return 0;
  return n;
}
inline bool valid_utf8(std::string_view s) {
  for (std::size_t i = 0, n; i < s.size(); i += n)
    if (!(n = utf8_length(s, i))) return false;
  return true;
}
inline std::string clean_utf8(std::string_view s) {   // each byte that is no character becomes U+FFFD
  std::string out;
  for (std::size_t i = 0; i < s.size();) {
    const std::size_t n = utf8_length(s, i);
    if (n) out.append(s.substr(i, n)), i += n;
    else out += "\xEF\xBF\xBD", ++i;
  }
  return out;
}

}  // namespace preview
