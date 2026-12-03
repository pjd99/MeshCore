#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <string>

// compile NodePrefs as for a build with HTTP channel forwarding
#define WITH_HTTP_CHANNEL_FORWARD
#include "../../examples/companion_radio/NodePrefs.h"

// CommonRadioPrefs.cpp needs the hardware target.h; these tests don't use the radio key/value
// access, so stub it out (this also gives CommonRadioPrefs its vtable)
bool CommonRadioPrefs::getByKey(const char*, char*, size_t) { return false; }
bool CommonRadioPrefs::setByKey(const char*, const char*) { return false; }

class ReplayStream : public Stream {
  std::string _text;
  size_t _pos = 0;

public:
  explicit ReplayStream(const std::string& text) : _text(text) { }

  int available() override { return (int)(_text.size() - _pos); }
  int read() override { return _pos < _text.size() ? (uint8_t)_text[_pos++] : -1; }
  int peek() override { return _pos < _text.size() ? (uint8_t)_text[_pos] : -1; }
};

class CaptureStream : public Stream {
  std::string _text;

  size_t emit(long long value) {
    char text[24];
    int length = snprintf(text, sizeof(text), "%lld", value);
    return write(reinterpret_cast<const uint8_t*>(text), length);
  }

public:
  size_t write(uint8_t value) override {
    _text.push_back(static_cast<char>(value));
    return 1;
  }
  size_t write(const uint8_t* buffer, size_t size) override {
    _text.append(reinterpret_cast<const char*>(buffer), size);
    return size;
  }

  size_t print(unsigned char value, int = DEC) override { return emit(value); }
  size_t print(int value, int = DEC) override { return emit(value); }
  size_t print(unsigned int value, int = DEC) override { return emit(value); }
  size_t print(long value, int = DEC) override { return emit(value); }
  size_t print(unsigned long value, int = DEC) override { return emit(value); }
  size_t print(long long value, int = DEC) override { return emit(value); }
  size_t print(unsigned long long value, int = DEC) override { return emit(value); }

  const std::string& text() const { return _text; }
};

static std::string save(NodePrefs& prefs) {
  CaptureStream out;
  EXPECT_TRUE(prefs.saveSerial(out));
  return out.text();
}

TEST(CompanionHttpPrefs, DefaultsMeanUseBuildFlags) {
  NodePrefs prefs;
  EXPECT_EQ(prefs.http_url[0], 0);
  EXPECT_EQ(prefs.http_channels_set, 0);
  EXPECT_EQ(prefs.getHttpChannels(), 0u);
}

TEST(CompanionHttpPrefs, ChannelMaskBytesRoundTrip) {
  NodePrefs prefs;
  uint64_t mask = (1ULL << 0) | (1ULL << 9) | (1ULL << 39) | (1ULL << 63);
  prefs.setHttpChannels(mask);
  EXPECT_EQ(prefs.http_channels_set, 1);
  EXPECT_EQ(prefs.getHttpChannels(), mask);
  EXPECT_EQ(prefs.http_channels[0], 0x01);   // little-endian
  EXPECT_EQ(prefs.http_channels[7], 0x80);
}

TEST(CompanionHttpPrefs, SaveLoadRoundTrip) {
  // URL containing characters that are special to the prefs file format
  const char* url = "https://example.com:8443/api/v1/msg?key=a,b}c{d\"e\\f&x=:/";
  NodePrefs saved;
  strcpy(saved.http_url, url);
  saved.setHttpChannels((1ULL << 0) | (1ULL << 3) | (1ULL << 39));
  std::string text = save(saved);

  NodePrefs loaded;
  ReplayStream in(text);
  ASSERT_TRUE(loaded.loadSerial(in)) << text;
  EXPECT_STREQ(loaded.http_url, url);
  EXPECT_EQ(loaded.http_channels_set, 1);
  EXPECT_EQ(loaded.getHttpChannels(), saved.getHttpChannels());
}

TEST(CompanionHttpPrefs, LongestUrlRoundTrips) {
  NodePrefs saved;
  std::string url = "http://" + std::string(sizeof(saved.http_url) - 1 - 7, 'a');
  strcpy(saved.http_url, url.c_str());
  std::string text = save(saved);

  NodePrefs loaded;
  ReplayStream in(text);
  ASSERT_TRUE(loaded.loadSerial(in));
  EXPECT_EQ(std::string(loaded.http_url), url);
}

TEST(CompanionHttpPrefs, EmptyMaskStaysSetAfterReload) {
  // "none" is a real choice, distinct from "use the build default"
  NodePrefs saved;
  saved.setHttpChannels(0);
  std::string text = save(saved);

  NodePrefs loaded;
  ReplayStream in(text);
  ASSERT_TRUE(loaded.loadSerial(in));
  EXPECT_EQ(loaded.http_channels_set, 1);
  EXPECT_EQ(loaded.getHttpChannels(), 0u);
}

TEST(CompanionHttpPrefs, AuthRoundTrip) {
  const char* auth = "Bearer eyJhbGciOi.J9-_~+/= \"q\" \\x, {k:v}";
  NodePrefs saved;
  strcpy(saved.http_auth, auth);
  saved.http_auth_set = 1;
  std::string text = save(saved);

  NodePrefs loaded;
  ReplayStream in(text);
  ASSERT_TRUE(loaded.loadSerial(in)) << text;
  EXPECT_STREQ(loaded.http_auth, auth);
  EXPECT_EQ(loaded.http_auth_set, 1);
}

TEST(CompanionHttpPrefs, AuthNoneStaysSetAfterReload) {
  // "none" (send no header) is distinct from "use the build default"
  NodePrefs saved;
  saved.http_auth[0] = 0;
  saved.http_auth_set = 1;
  std::string text = save(saved);

  NodePrefs loaded;
  ReplayStream in(text);
  ASSERT_TRUE(loaded.loadSerial(in));
  EXPECT_EQ(loaded.http_auth[0], 0);
  EXPECT_EQ(loaded.http_auth_set, 1);
}

TEST(CompanionHttpPrefs, OldPrefsWithoutHttpSectionLoad) {
  NodePrefs loaded;
  ReplayStream in("{name:\"Node1\",wifi:{ssid:\"net\",pwd:\"pw\",enabled:1}}");
  ASSERT_TRUE(loaded.loadSerial(in));
  EXPECT_STREQ(loaded.node_name, "Node1");
  EXPECT_EQ(loaded.http_url[0], 0);
  EXPECT_EQ(loaded.http_channels_set, 0);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
