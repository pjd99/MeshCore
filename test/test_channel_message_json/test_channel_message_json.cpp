#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <helpers/ChannelMessageJson.h>

static ChannelMessageInfo info(const char* text, uint8_t path_len = 2, int8_t snr_x4 = 29) {
  ChannelMessageInfo m;
  m.node_name = "Node1";
  m.channel_name = "Public";
  m.text = text;
  m.timestamp = 1733000000;
  m.rssi = -92;
  m.snr_x4 = snr_x4;
  m.channel_idx = 0;
  m.path_len = path_len;
  return m;
}

static ChannelMessageRecord rec(const ChannelMessageInfo& m) {
  ChannelMessageRecord r;
  r.set(m);
  return r;
}

static ChannelMessageRecord rec(const char* text, uint8_t path_len = 2, int8_t snr_x4 = 29) {
  return rec(info(text, path_len, snr_x4));
}

static std::string build(const ChannelMessageRecord& r) {
  char buf[CHANNEL_MSG_JSON_BUF_SIZE];
  size_t len = buildChannelMessageJson(buf, sizeof(buf), r);
  EXPECT_EQ(len, strlen(buf));
  return std::string(buf, len);
}

TEST(ChannelMessageJson, BuildsAllFields) {
  EXPECT_EQ(build(rec("Alice: hello there")),
            "{\"node\":\"Node1\",\"channel_idx\":0,\"channel\":\"Public\",\"sender\":\"Alice\","
            "\"text\":\"hello there\",\"raw\":\"Alice: hello there\",\"ts\":1733000000,"
            "\"snr\":7.25,\"rssi\":-92,\"path_len\":2}");
}

TEST(ChannelMessageJson, NoSenderSeparator) {
  std::string j = build(rec("no separator here"));
  EXPECT_NE(j.find("\"sender\":\"\",\"text\":\"no separator here\""), std::string::npos);
}

TEST(ChannelMessageJson, SplitsOnFirstSeparatorOnly) {
  std::string j = build(rec("Bob: time: 10:30"));
  EXPECT_NE(j.find("\"sender\":\"Bob\",\"text\":\"time: 10:30\""), std::string::npos);
}

TEST(ChannelMessageJson, DirectPathIsNull) {
  std::string j = build(rec("A: x", CHANNEL_MSG_PATH_LEN_DIRECT));
  EXPECT_NE(j.find("\"path_len\":null}"), std::string::npos);
}

TEST(ChannelMessageJson, NegativeAndFractionalSnr) {
  EXPECT_NE(build(rec("A: x", 0, -30)).find("\"snr\":-7.50,"), std::string::npos);
  EXPECT_NE(build(rec("A: x", 0, -1)).find("\"snr\":-0.25,"), std::string::npos);
  EXPECT_NE(build(rec("A: x", 0, 0)).find("\"snr\":0.00,"), std::string::npos);
}

TEST(ChannelMessageJson, EscapesSpecialCharacters) {
  std::string j = build(rec("Eve: say \"hi\" \\ new\nline\ttab\x01"));
  EXPECT_NE(j.find("\"text\":\"say \\\"hi\\\" \\\\ new\\nline\\ttab\\u0001\""), std::string::npos);
}

TEST(ChannelMessageJson, EscapesNodeAndChannelNames) {
  ChannelMessageInfo m = info("A: x");
  m.node_name = "N\"1";
  m.channel_name = "#\"q\"";
  m.channel_idx = 3;
  std::string j = build(rec(m));
  EXPECT_NE(j.find("\"node\":\"N\\\"1\",\"channel_idx\":3,\"channel\":\"#\\\"q\\\"\""), std::string::npos);
}

TEST(ChannelMessageJson, NullStringsBecomeEmpty) {
  ChannelMessageInfo m = info(nullptr);
  m.node_name = nullptr;
  m.channel_name = nullptr;
  std::string j = build(rec(m));
  EXPECT_NE(j.find("\"node\":\"\",\"channel_idx\":0,\"channel\":\"\",\"sender\":\"\",\"text\":\"\""),
            std::string::npos);
}

TEST(ChannelMessageJson, PassesUtf8Through) {
  std::string j = build(rec("Zoë: 🔋 low"));
  EXPECT_NE(j.find("\"sender\":\"Zoë\",\"text\":\"🔋 low\""), std::string::npos);
}

TEST(ChannelMessageJson, TruncatesLongTextOnUtf8Boundary) {
  // 191 ASCII bytes followed by a 4-byte emoji: the emoji doesn't fit in 192 bytes, so it's dropped whole
  std::string text(CHANNEL_MSG_JSON_MAX_TEXT - 1, 'a');
  text += "🔋";
  ChannelMessageRecord r = rec(text.c_str());
  EXPECT_EQ(strlen(r.text), (size_t)CHANNEL_MSG_JSON_MAX_TEXT - 1);
}

TEST(ChannelMessageJson, TruncatesLongNames) {
  ChannelMessageInfo m = info("A: x");
  m.node_name = "0123456789012345678901234567890123456789";
  m.channel_name = m.node_name;
  ChannelMessageRecord r = rec(m);
  EXPECT_EQ(strlen(r.node_name), sizeof(r.node_name) - 1);
  EXPECT_EQ(strlen(r.channel_name), sizeof(r.channel_name) - 1);
}

TEST(ChannelMessageJson, WorstCaseFitsBuffer) {
  std::string text(CHANNEL_MSG_JSON_MAX_TEXT, '\x01');   // every byte escapes to \u0001
  std::string name(31, '\x01');
  ChannelMessageInfo m = info(text.c_str(), 254, -128);
  m.node_name = name.c_str();
  m.channel_name = name.c_str();
  m.channel_idx = 255;
  m.timestamp = 0xFFFFFFFF;
  m.rssi = -32768;
  ChannelMessageRecord r = rec(m);
  char buf[CHANNEL_MSG_JSON_BUF_SIZE];
  EXPECT_GT(buildChannelMessageJson(buf, sizeof(buf), r), 0u);
}

TEST(ChannelMessageJson, ReturnsZeroWhenBufferTooSmall) {
  char buf[40];
  EXPECT_EQ(buildChannelMessageJson(buf, sizeof(buf), rec("Alice: hello")), 0u);
  EXPECT_EQ(buf[0], 0);
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
