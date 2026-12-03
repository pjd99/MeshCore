#pragma once

#include <helpers/wifi/WifiConfig.h>

#ifdef WITH_HTTP_CHANNEL_FORWARD

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <helpers/ChannelMessageJson.h>
#include <helpers/ChannelMessageSink.h>

/*
 * Build flags:
 *   WITH_HTTP_CHANNEL_FORWARD   enables this module (and WiFi station mode, see WifiConfig.h)
 *   HTTP_FORWARD_URL            default URL, e.g. '"http://192.168.1.10:8080/meshcore"' (https:// also
 *                               works). While the URL is empty, nothing is forwarded.
 *   HTTP_FORWARD_AUTH           optional value for the Authorization header, e.g. '"Bearer abc123"'
 *   HTTP_FORWARD_CHANNEL_MASK   default bitmask of channel indexes to forward (bit 0 = channel 0). Default
 *                               is channel 0 only, so private channels don't leave the mesh unless chosen.
 * The URL, auth and channel mask can be changed at runtime with setUrl() / setAuth() / setChannelMask().
 *   HTTP_FORWARD_TIMEOUT_MS     connect/response timeout for one POST
 *   HTTP_FORWARD_MAX_RETRIES    extra attempts for a POST that failed on network/5xx/429
 *   HTTP_FORWARD_QUEUE_SIZE     messages held while WiFi is down or a POST is in progress
 *   HTTP_FORWARD_DEBUG_LOGGING  serial debug output
 */
#ifndef HTTP_FORWARD_URL
  #define HTTP_FORWARD_URL ""   // forwarder stays off; set it via build flag or MC_HTTP_FORWARD_URL
#endif
#ifndef HTTP_FORWARD_AUTH
  #define HTTP_FORWARD_AUTH ""
#endif
#ifndef HTTP_FORWARD_CHANNEL_MASK
  #define HTTP_FORWARD_CHANNEL_MASK 0x1ULL
#endif
#ifndef HTTP_FORWARD_TIMEOUT_MS
  #define HTTP_FORWARD_TIMEOUT_MS 5000
#endif
#ifndef HTTP_FORWARD_MAX_RETRIES
  #define HTTP_FORWARD_MAX_RETRIES 2
#endif
#ifndef HTTP_FORWARD_QUEUE_SIZE
  #define HTTP_FORWARD_QUEUE_SIZE 8
#endif
#ifndef HTTP_FORWARD_TASK_STACK
  #define HTTP_FORWARD_TASK_STACK 10240   // enough for a TLS handshake
#endif

#define HTTP_FORWARD_URL_MAX 128   // including the terminator; matches NodePrefs::http_url
#define HTTP_FORWARD_AUTH_MAX 128  // including the terminator; matches NodePrefs::http_auth
static_assert(sizeof(HTTP_FORWARD_URL) <= HTTP_FORWARD_URL_MAX, "HTTP_FORWARD_URL is too long");
static_assert(sizeof(HTTP_FORWARD_AUTH) <= HTTP_FORWARD_AUTH_MAX, "HTTP_FORWARD_AUTH is too long");

/**
 * Forwards received group channel messages to an HTTP API as JSON POSTs.
 *
 * enqueue() is called from the mesh loop. It only copies the message into a FreeRTOS queue
 * and never blocks. A background task does the network work, so a slow or unreachable server
 * can't stall LoRa reception. While WiFi is down, messages wait in the queue. When the queue
 * is full, new messages are dropped (and counted).
 */
class HttpChannelForwarder : public ChannelMessageSink {
public:
  HttpChannelForwarder();

  // Starts the worker task (call once WiFi is started). Returns false if allocation fails.
  bool begin();
  bool isRunning() const { return _queue != NULL; }

  // NULL or "" selects the HTTP_FORWARD_URL build default. Takes effect from the next POST.
  // Returns false (and changes nothing) if the URL is too long.
  bool setUrl(const char* url);
  void getUrl(char* dest, size_t dest_size);
  bool hasUrl() const { return _has_url; }
  static const char* defaultUrl() { return HTTP_FORWARD_URL; }

  // Authorization header value, eg. "Bearer abc123". NULL selects the HTTP_FORWARD_AUTH build
  // default; "" sends no header. Takes effect from the next POST. Returns false if too long.
  bool setAuth(const char* auth);
  size_t getAuthLength();   // the value itself is never handed back out

  void setChannelMask(uint64_t mask) { _channel_mask = mask; }
  uint64_t getChannelMask() const { return _channel_mask; }
  static uint64_t defaultChannelMask() { return HTTP_FORWARD_CHANNEL_MASK; }
  bool isChannelEnabled(uint8_t channel_idx) const {
    return channel_idx < 64 && ((_channel_mask >> channel_idx) & 1);
  }

  // Non-blocking. Returns false if not running, there's no URL, the channel isn't enabled,
  // or the queue is full.
  bool enqueue(const ChannelMessageInfo& msg);

  // ChannelMessageSink
  void onChannelMessage(const ChannelMessageInfo& msg) override { enqueue(msg); }

  uint32_t getNumSent() const { return _n_sent; }
  uint32_t getNumFailed() const { return _n_failed; }      // gave up after retries
  uint32_t getNumDropped() const { return _n_dropped; }    // queue was full
  uint32_t getNumQueued() const { return _queue ? uxQueueMessagesWaiting(_queue) : 0; }

private:
  QueueHandle_t _queue;
  TaskHandle_t _task;
  uint64_t _channel_mask;                       // only used from the mesh loop
  volatile uint32_t _n_sent, _n_failed, _n_dropped;

  // written from the mesh loop (CLI), read by the worker task: guarded by _url_lock
  portMUX_TYPE _url_lock;
  char _url[HTTP_FORWARD_URL_MAX];
  char _auth[HTTP_FORWARD_AUTH_MAX];
  volatile bool _has_url;

  ChannelMessageRecord _send_rec;               // only used by the worker task
  char _json[CHANNEL_MSG_JSON_BUF_SIZE];        // only used by the worker task

  static void taskEntry(void* arg);
  void taskLoop();
  int post(const char* body, size_t len);
};

#endif
