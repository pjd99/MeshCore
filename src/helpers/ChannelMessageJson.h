#pragma once

#include <stddef.h>
#include <stdint.h>
#include "ChannelMessageSink.h"

// Plain C++ (no Arduino dependencies) so it can be unit tested on the host.

#ifndef CHANNEL_MSG_JSON_MAX_TEXT
  #define CHANNEL_MSG_JSON_MAX_TEXT 192   // >= max group text payload (MAX_PACKET_PAYLOAD)
#endif

#define CHANNEL_MSG_PATH_LEN_DIRECT 0xFF  // packet was not flood routed

// A self-contained copy of a ChannelMessageInfo, eg. for holding in a queue.
struct ChannelMessageRecord {
  uint32_t timestamp;          // sender's timestamp (epoch secs)
  int16_t  rssi;               // dBm, of the received packet
  int8_t   snr_x4;             // SNR * 4, as stored in mesh::Packet
  uint8_t  channel_idx;
  uint8_t  path_len;           // hop count, or CHANNEL_MSG_PATH_LEN_DIRECT
  char     node_name[32];
  char     channel_name[32];
  char     text[CHANNEL_MSG_JSON_MAX_TEXT + 1];   // "sender: message", as received

  // Copies msg in. Strings are truncated on a UTF-8 boundary if too long.
  void set(const ChannelMessageInfo& msg);
};

// Worst case output: every text byte escaped as \u00XX (6x), plus channel/node names and fields,
// plus the base64 channel and node names (44 chars each) and the uplink fields. The text appears
// three times: "text", "raw" and "objectJSON".
#define CHANNEL_MSG_JSON_BUF_SIZE (6 * (CHANNEL_MSG_JSON_MAX_TEXT * 3 + 32 + 32) + 256 + 192)

/**
 * Builds the JSON body POSTed for a channel message:
 *   {"node":"MyNode","channel_idx":0,"channel":"Public","sender":"Alice","text":"hi",
 *    "raw":"Alice: hi","ts":1733000000,"snr":7.25,"rssi":-92,"path_len":2,
 *    "devEUI":"","rxInfo":[{"gatewayID":"TXlOb2Rl"}],"fCnt":0,"fPort":5,"objectJSON":"hi"}
 * "sender" is the part of the text before the first ": " (empty if there is none), and
 * "path_len" is null when the message was not flood routed.
 * "devEUI" is the sender's name read as 16 hex digits (8 bytes) and base64 encoded, eg.
 * "b6b0b43843ea2925" -> "trC0OEPqKSU=", or "" if the sender isn't 16 hex digits.
 * "gatewayID" is the node name, base64 encoded. "fCnt" is
 * taken from the message text when that is a JSON object with an integer "fCnt", else 0.
 * "objectJSON" repeats "text" (the message without the sender), as an escaped string.
 * Returns the JSON length (excluding the terminator), or 0 if buf is too small.
 */
size_t buildChannelMessageJson(char* buf, size_t buf_size, const ChannelMessageRecord& msg);
