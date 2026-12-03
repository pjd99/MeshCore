#include "HttpChannelForwarder.h"

#ifdef WITH_HTTP_CHANNEL_FORWARD

#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

#if HTTP_FORWARD_DEBUG_LOGGING
  #define HTTP_FWD_DEBUG_PRINTLN(F, ...) Serial.printf("HTTP fwd: " F "\n", ##__VA_ARGS__)
#else
  #define HTTP_FWD_DEBUG_PRINTLN(...) {}
#endif

#define WIFI_WAIT_POLL_MS   1000
#define RETRY_BASE_DELAY_MS 1000

HttpChannelForwarder::HttpChannelForwarder()
    : _queue(NULL), _task(NULL), _channel_mask(HTTP_FORWARD_CHANNEL_MASK),
      _n_sent(0), _n_failed(0), _n_dropped(0), _has_url(false) {
  portMUX_INITIALIZE(&_url_lock);
  setUrl(NULL);
  setAuth(NULL);
}

bool HttpChannelForwarder::setAuth(const char* auth) {
  if (auth == NULL) auth = HTTP_FORWARD_AUTH;
  size_t len = strlen(auth);
  if (len >= sizeof(_auth)) return false;

  portENTER_CRITICAL(&_url_lock);
  memcpy(_auth, auth, len + 1);
  portEXIT_CRITICAL(&_url_lock);
  return true;
}

size_t HttpChannelForwarder::getAuthLength() {
  portENTER_CRITICAL(&_url_lock);
  size_t len = strlen(_auth);
  portEXIT_CRITICAL(&_url_lock);
  return len;
}

bool HttpChannelForwarder::setUrl(const char* url) {
  if (url == NULL || url[0] == 0) url = HTTP_FORWARD_URL;
  size_t len = strlen(url);
  if (len >= sizeof(_url)) return false;

  portENTER_CRITICAL(&_url_lock);
  memcpy(_url, url, len + 1);
  _has_url = len > 0;
  portEXIT_CRITICAL(&_url_lock);
  return true;
}

void HttpChannelForwarder::getUrl(char* dest, size_t dest_size) {
  if (dest_size == 0) return;
  portENTER_CRITICAL(&_url_lock);
  strncpy(dest, _url, dest_size - 1);
  portEXIT_CRITICAL(&_url_lock);
  dest[dest_size - 1] = 0;
}

bool HttpChannelForwarder::begin() {
  if (_queue) return true;   // already started

  _queue = xQueueCreate(HTTP_FORWARD_QUEUE_SIZE, sizeof(ChannelMessageRecord));
  if (_queue == NULL) {
    HTTP_FWD_DEBUG_PRINTLN("queue alloc failed");
    return false;
  }

  // Run network work on the core the Arduino loop isn't using, where there is one.
#if portNUM_PROCESSORS > 1
  const BaseType_t core = (ARDUINO_RUNNING_CORE == 0) ? 1 : 0;
#else
  const BaseType_t core = tskNO_AFFINITY;
#endif
  if (xTaskCreatePinnedToCore(taskEntry, "http_fwd", HTTP_FORWARD_TASK_STACK, this, 1, &_task, core) != pdPASS) {
    HTTP_FWD_DEBUG_PRINTLN("task create failed");
    vQueueDelete(_queue);
    _queue = NULL;
    return false;
  }
  HTTP_FWD_DEBUG_PRINTLN("started, url=%s, channel mask=0x%llx", _url, (unsigned long long)_channel_mask);
  return true;
}

bool HttpChannelForwarder::enqueue(const ChannelMessageInfo& msg) {
  if (_queue == NULL || !_has_url || !isChannelEnabled(msg.channel_idx)) return false;

  ChannelMessageRecord rec;   // ~270 bytes on the caller's stack, copied into the queue
  rec.set(msg);
  if (xQueueSend(_queue, &rec, 0) != pdTRUE) {   // 0 = never wait
    _n_dropped++;
    HTTP_FWD_DEBUG_PRINTLN("queue full, dropped message (%u dropped so far)", (unsigned)_n_dropped);
    return false;
  }
  return true;
}

void HttpChannelForwarder::taskEntry(void* arg) {
  static_cast<HttpChannelForwarder*>(arg)->taskLoop();
}

void HttpChannelForwarder::taskLoop() {
  for (;;) {
    if (xQueueReceive(_queue, &_send_rec, portMAX_DELAY) != pdTRUE) continue;

    size_t len = buildChannelMessageJson(_json, sizeof(_json), _send_rec);
    if (len == 0) {   // can't happen with the sizes in ChannelMessageJson.h, but don't send junk
      _n_failed++;
      continue;
    }

    for (int attempt = 0; ; attempt++) {
      // hold the message until WiFi is up; the queue absorbs new arrivals meanwhile
      while (WiFi.status() != WL_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(WIFI_WAIT_POLL_MS));
      }

      int code = post(_json, len);
      if (code >= 200 && code < 300) {
        _n_sent++;
        HTTP_FWD_DEBUG_PRINTLN("sent ch %u (HTTP %d)", (unsigned)_send_rec.channel_idx, code);
        break;
      }

      // retry network errors (code < 0), server errors and rate limiting; other 4xx won't improve
      bool retryable = code < 0 || code >= 500 || code == 429;
      if (!retryable || attempt >= HTTP_FORWARD_MAX_RETRIES) {
        _n_failed++;
        HTTP_FWD_DEBUG_PRINTLN("giving up on ch %u message (HTTP %d)", (unsigned)_send_rec.channel_idx, code);
        break;
      }
      uint32_t backoff = RETRY_BASE_DELAY_MS << attempt;   // 1s, 2s, 4s...
      HTTP_FWD_DEBUG_PRINTLN("POST failed (%d), retrying in %lu ms", code, (unsigned long)backoff);
      vTaskDelay(pdMS_TO_TICKS(backoff));
    }
  }
}

int HttpChannelForwarder::post(const char* body, size_t len) {
  // copy, as the CLI may change them meanwhile
  char url[HTTP_FORWARD_URL_MAX];
  char auth[HTTP_FORWARD_AUTH_MAX];
  portENTER_CRITICAL(&_url_lock);
  memcpy(url, _url, sizeof(url));
  memcpy(auth, _auth, sizeof(auth));
  portEXIT_CRITICAL(&_url_lock);

  if (url[0] == 0) return 0;        // URL removed since queueing: not retryable, message is dropped
  bool https = strncmp(url, "https://", 8) == 0;

  // clients are created per request so a failed connection never leaves stale state behind
  WiFiClient plain;
  WiFiClientSecure secure;
  if (https) {
    secure.setInsecure();   // TODO: support a CA certificate build flag
  }

  HTTPClient http;
  if (!http.begin(https ? (WiFiClient&)secure : plain, url)) {
    return HTTPC_ERROR_CONNECTION_REFUSED;
  }
  http.setConnectTimeout(HTTP_FORWARD_TIMEOUT_MS);
  http.setTimeout(HTTP_FORWARD_TIMEOUT_MS);
  http.setReuse(false);
  http.addHeader("Content-Type", "application/json");
  if (auth[0]) {
    http.addHeader("Authorization", auth);
  }

  int code = http.POST((uint8_t*)body, len);
  http.end();
  return code;
}

#endif
