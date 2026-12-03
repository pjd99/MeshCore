#pragma once

#include <stdint.h>

// A received group channel message. Pointers are only valid during the onChannelMessage() call.
struct ChannelMessageInfo {
  const char* node_name;     // this node's name
  const char* channel_name;
  const char* text;          // "sender: message", as received
  uint32_t timestamp;        // sender's timestamp (epoch secs)
  int16_t  rssi;             // dBm
  int8_t   snr_x4;           // SNR * 4
  uint8_t  channel_idx;
  uint8_t  path_len;         // hop count, or 0xFF if not flood routed
};

// Something that consumes received channel messages, eg. forwarding them off the mesh.
// onChannelMessage() is called from the mesh loop, so implementations must not block.
class ChannelMessageSink {
public:
  virtual void onChannelMessage(const ChannelMessageInfo& msg) = 0;
  virtual ~ChannelMessageSink() { }
};
