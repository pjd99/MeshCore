#include "ChannelMask.h"

#include <stdio.h>
#include <string.h>

static bool isSpace(char c) { return c == ' ' || c == '\t'; }

bool parseChannelMask(const char* text, uint8_t num_channels, uint64_t& mask) {
  if (text == NULL || num_channels == 0 || num_channels > 64) return false;
  while (isSpace(*text)) text++;

  if (strcmp(text, "all") == 0) {
    mask = num_channels == 64 ? ~0ULL : ((1ULL << num_channels) - 1);
    return true;
  }
  if (strcmp(text, "none") == 0) {
    mask = 0;
    return true;
  }

  uint64_t result = 0;
  const char* p = text;
  for (;;) {
    while (isSpace(*p)) p++;
    if (*p < '0' || *p > '9') return false;   // empty item, or not a number
    unsigned idx = 0;
    while (*p >= '0' && *p <= '9') {
      idx = idx * 10 + (*p++ - '0');
      if (idx >= num_channels) return false;
    }
    result |= 1ULL << idx;
    while (isSpace(*p)) p++;
    if (*p == 0) break;
    if (*p++ != ',') return false;
  }
  mask = result;
  return true;
}

bool formatChannelMask(uint64_t mask, char* buf, size_t buf_size) {
  if (buf_size == 0) return false;
  if (mask == 0) {
    int n = snprintf(buf, buf_size, "none");
    return n >= 0 && (size_t)n < buf_size;
  }
  size_t len = 0;
  buf[0] = 0;
  for (unsigned i = 0; i < 64; i++) {
    if (!((mask >> i) & 1)) continue;
    int n = snprintf(&buf[len], buf_size - len, len ? ",%u" : "%u", i);
    if (n < 0 || len + (size_t)n >= buf_size) {
      buf[len] = 0;   // drop the partial item
      return false;
    }
    len += n;
  }
  return true;
}
