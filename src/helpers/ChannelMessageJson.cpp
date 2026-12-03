#include "ChannelMessageJson.h"
#include "UTF8Helpers.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void copyUtf8(char* dest, size_t dest_size, const char* src) {
  if (src == nullptr) src = "";
  size_t n = strlen(src);
  if (n >= dest_size) {
    n = mesh::validUtf8PrefixLength(src, dest_size - 1);   // don't split a multi-byte character
  }
  memcpy(dest, src, n);
  dest[n] = 0;
}

void ChannelMessageRecord::set(const ChannelMessageInfo& msg) {
  channel_idx = msg.channel_idx;
  timestamp = msg.timestamp;
  snr_x4 = msg.snr_x4;
  rssi = msg.rssi;
  path_len = msg.path_len;
  copyUtf8(node_name, sizeof(node_name), msg.node_name);
  copyUtf8(channel_name, sizeof(channel_name), msg.channel_name);
  copyUtf8(text, sizeof(text), msg.text);
}

namespace {

// Appends to a fixed buffer; once anything doesn't fit, all later writes are ignored.
struct JsonWriter {
  char* buf;
  size_t size;
  size_t len;
  bool overflow;

  JsonWriter(char* b, size_t s) : buf(b), size(s), len(0), overflow(s == 0) {
    if (s) b[0] = 0;
  }

  void raw(const char* s, size_t n) {
    if (overflow) return;
    if (len + n >= size) { overflow = true; return; }
    memcpy(&buf[len], s, n);
    len += n;
    buf[len] = 0;
  }
  void raw(const char* s) { raw(s, strlen(s)); }

  void fmt(const char* f, ...) {
    if (overflow) return;
    va_list args;
    va_start(args, f);
    int n = vsnprintf(&buf[len], size - len, f, args);
    va_end(args);
    if (n < 0 || len + (size_t)n >= size) { overflow = true; return; }
    len += n;
  }

  // writes a quoted JSON string from the first n bytes of s
  void str(const char* s, size_t n) {
    raw("\"", 1);
    for (size_t i = 0; i < n && !overflow; i++) {
      unsigned char c = (unsigned char)s[i];
      switch (c) {
        case '"':  raw("\\\"", 2); break;
        case '\\': raw("\\\\", 2); break;
        case '\n': raw("\\n", 2); break;
        case '\r': raw("\\r", 2); break;
        case '\t': raw("\\t", 2); break;
        default:
          if (c < 0x20) {
            fmt("\\u%04x", c);
          } else {
            raw((const char*)&s[i], 1);   // UTF-8 bytes pass through unchanged
          }
      }
    }
    raw("\"", 1);
  }
  void str(const char* s) { str(s, strlen(s)); }
};

}  // namespace

size_t buildChannelMessageJson(char* buf, size_t buf_size, const ChannelMessageRecord& msg) {
  const char* text = msg.text;
  const char* sep = strstr(text, ": ");
  size_t sender_len = sep ? (size_t)(sep - text) : 0;
  const char* body = sep ? sep + 2 : text;

  JsonWriter w(buf, buf_size);
  w.raw("{\"node\":");
  w.str(msg.node_name);
  w.fmt(",\"channel_idx\":%u,\"channel\":", (unsigned)msg.channel_idx);
  w.str(msg.channel_name);
  w.raw(",\"sender\":");
  w.str(text, sender_len);
  w.raw(",\"text\":");
  w.str(body);
  w.raw(",\"raw\":");
  w.str(text);

  // snr is a multiple of 0.25, so it prints exactly without floating point
  int snr = msg.snr_x4;
  unsigned snr_abs = (unsigned)(snr < 0 ? -snr : snr);
  w.fmt(",\"ts\":%lu,\"snr\":%s%u.%02u,\"rssi\":%d,\"path_len\":",
        (unsigned long)msg.timestamp, snr < 0 ? "-" : "", snr_abs / 4, (snr_abs % 4) * 25, (int)msg.rssi);
  if (msg.path_len == CHANNEL_MSG_PATH_LEN_DIRECT) {
    w.raw("null");
  } else {
    w.fmt("%u", (unsigned)msg.path_len);
  }
  w.raw("}");

  if (w.overflow) {
    if (buf_size) buf[0] = 0;
    return 0;
  }
  return w.len;
}
