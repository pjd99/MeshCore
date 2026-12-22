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

  // writes a quoted standard base64 (with '=' padding) string of the first n bytes of s;
  // base64 needs no JSON escaping
  void base64(const char* s, size_t n) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const unsigned char* p = (const unsigned char*)s;
    raw("\"", 1);
    for (size_t i = 0; i < n && !overflow; i += 3) {
      uint32_t v = (uint32_t)p[i] << 16;
      if (i + 1 < n) v |= (uint32_t)p[i + 1] << 8;
      if (i + 2 < n) v |= p[i + 2];
      char out[4] = { tbl[(v >> 18) & 63], tbl[(v >> 12) & 63],
                      i + 1 < n ? tbl[(v >> 6) & 63] : '=', i + 2 < n ? tbl[v & 63] : '=' };
      raw(out, 4);
    }
    raw("\"", 1);
  }
  void base64(const char* s) { base64(s, strlen(s)); }
};

static int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Decodes exactly 16 hex digits (either case) into 8 bytes. Returns false for anything else.
static bool decodeHex8(const char* s, size_t n, char out[8]) {
  if (n != 16) return false;
  for (int i = 0; i < 8; i++) {
    int hi = hexValue(s[2 * i]), lo = hexValue(s[2 * i + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = (char)((hi << 4) | lo);
  }
  return true;
}

static bool isJsonSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// If body is a JSON object containing "fCnt": <non-negative integer>, returns that value, else 0.
// A light scan, not a full parser: values over 2^32-1 are treated as missing.
static uint32_t findFCnt(const char* body) {
  while (isJsonSpace(*body)) body++;
  if (*body != '{') return 0;
  for (const char* p = strstr(body, "\"fCnt\""); p; p = strstr(p + 1, "\"fCnt\"")) {
    const char* q = p + 6;
    while (isJsonSpace(*q)) q++;
    if (*q != ':') continue;   // eg. "fCnt" used as a value, not a key
    q++;
    while (isJsonSpace(*q)) q++;
    if (*q < '0' || *q > '9') return 0;
    uint64_t v = 0;
    while (*q >= '0' && *q <= '9') {
      v = v * 10 + (uint64_t)(*q++ - '0');
      if (v > 0xFFFFFFFFULL) return 0;
    }
    if (*q == '.' || *q == 'e' || *q == 'E') return 0;   // not an integer
    return (uint32_t)v;
  }
  return 0;
}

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

  // LoRaWAN-style uplink fields
  w.raw(",\"devEUI\":");
  char dev_eui[8];   // the sender's name as 16 hex digits, eg. "b6b0b43843ea2925" -> "trC0OEPqKSU="
  if (decodeHex8(text, sender_len, dev_eui)) {
    w.base64(dev_eui, sizeof(dev_eui));
  } else {
    w.raw("\"\"", 2);   // sender isn't 16 hex digits
  }
  w.raw(",\"rxInfo\":[{\"gatewayID\":");
  w.base64(msg.node_name);
  w.fmt("}],\"fCnt\":%lu,\"fPort\":5,\"objectJSON\":", (unsigned long)findFCnt(body));
  w.str(body);   // same as "text"; a JSON message stays a string, so it is escaped
  w.raw("}");

  if (w.overflow) {
    if (buf_size) buf[0] = 0;
    return 0;
  }
  return w.len;
}
