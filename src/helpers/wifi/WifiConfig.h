#pragma once

// WiFi station (STA) mode is needed by any feature that uses the network, not only the
// TCP companion interface. Features that need WiFi should be added to this list, and
// code that manages the WiFi connection itself should check WIFI_STA_ENABLED.
//   ENABLE_WIFI_INTERFACE      - companion protocol served over TCP (SerialWifiInterface)
//   WITH_HTTP_CHANNEL_FORWARD  - group channel messages POSTed to an HTTP API
#if defined(ENABLE_WIFI_INTERFACE) || defined(WITH_HTTP_CHANNEL_FORWARD)
  #define WIFI_STA_ENABLED 1
#endif

#if WIFI_DEBUG_LOGGING && ARDUINO
  #include <Arduino.h>
  #define WIFI_DEBUG_PRINT(F, ...) Serial.printf("WiFi: " F, ##__VA_ARGS__)
  #define WIFI_DEBUG_PRINTLN(F, ...) Serial.printf("WiFi: " F "\n", ##__VA_ARGS__)
#else
  #define WIFI_DEBUG_PRINT(...) {}
  #define WIFI_DEBUG_PRINTLN(...) {}
#endif
