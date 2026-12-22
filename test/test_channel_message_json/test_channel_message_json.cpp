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
            "\"snr\":7.25,\"rssi\":-92,\"path_len\":2,"
            "\"devEUI\":\"\",\"rxInfo\":[{\"gatewayID\":\"Tm9kZTE=\"}],\"fCnt\":0,\"fPort\":5,"
            "\"objectJSON\":\"hello there\"}");
}

TEST(ChannelMessageJson, ObjectJsonIsEscapedText) {
  std::string j = build(rec("Sensor: {\"depth\":164,\"battery\":4.14}"));
  EXPECT_NE(j.find(",\"objectJSON\":\"{\\\"depth\\\":164,\\\"battery\\\":4.14}\"}"), std::string::npos) << j;
}

static std::string field(const std::string& j, const char* key) {
  size_t p = j.find(std::string("\"") + key + "\":");
  if (p == std::string::npos) return "(missing)";
  p += strlen(key) + 3;
  size_t e = j.find_first_of(",}]", p);
  return j.substr(p, e - p);
}

TEST(ChannelMessageJson, Base64PaddingForAllLengths) {
  ChannelMessageInfo m = info("A: x");
  m.node_name = "ab";  EXPECT_EQ(field(build(rec(m)), "gatewayID"), "\"YWI=\"");
  m.node_name = "abc"; EXPECT_EQ(field(build(rec(m)), "gatewayID"), "\"YWJj\"");
  m.node_name = "a";   EXPECT_EQ(field(build(rec(m)), "gatewayID"), "\"YQ==\"");
  m.node_name = "";    EXPECT_EQ(field(build(rec(m)), "gatewayID"), "\"\"");
  m.node_name = "\xC3\xA9\xFF?>";   // UTF-8 and bytes that give '+' and '/'
  EXPECT_EQ(field(build(rec(m)), "gatewayID"), "\"w6n/Pz4=\"");
}

TEST(ChannelMessageJson, DevEuiFromHexSender) {
  EXPECT_EQ(field(build(rec("b6b0b43843ea2925: {\"depth\":164}")), "devEUI"), "\"trC0OEPqKSU=\"");
  EXPECT_EQ(field(build(rec("B6B0B43843EA2925: x")), "devEUI"), "\"trC0OEPqKSU=\"");    // upper case
  EXPECT_EQ(field(build(rec("0000000000000000: x")), "devEUI"), "\"AAAAAAAAAAA=\"");
  EXPECT_EQ(field(build(rec("b6b0b43843ea2925: t: 1")), "devEUI"), "\"trC0OEPqKSU=\"");  // first ": "
}

TEST(ChannelMessageJson, DevEuiEmptyWhenSenderNotHex8) {
  EXPECT_EQ(field(build(rec("Alice: hi")), "devEUI"), "\"\"");
  EXPECT_EQ(field(build(rec("no sender")), "devEUI"), "\"\"");
  EXPECT_EQ(field(build(rec("b6b0b43843ea292: x")), "devEUI"), "\"\"");     // 15 digits
  EXPECT_EQ(field(build(rec("b6b0b43843ea29251: x")), "devEUI"), "\"\"");   // 17 digits
  EXPECT_EQ(field(build(rec("b6b0b43843ea292g: x")), "devEUI"), "\"\"");    // not hex
  EXPECT_EQ(field(build(rec("b6b0 b43843ea2925: x")), "devEUI"), "\"\"");   // space
}

TEST(ChannelMessageJson, FCntFromJsonText) {
  EXPECT_EQ(field(build(rec("Sensor: {\"depth\":164,\"fCnt\":42}")), "fCnt"), "42");
  EXPECT_EQ(field(build(rec("Sensor: { \"fCnt\" : 7 , \"x\":1}")), "fCnt"), "7");
  EXPECT_EQ(field(build(rec("Sensor: {\"fCnt\":4294967295}")), "fCnt"), "4294967295");
}

TEST(ChannelMessageJson, FCntDefaultsToZero) {
  EXPECT_EQ(field(build(rec("Alice: fCnt is 5")), "fCnt"), "0");                   // not JSON
  EXPECT_EQ(field(build(rec("Sensor: {\"depth\":164}")), "fCnt"), "0");           // no fCnt
  EXPECT_EQ(field(build(rec("Sensor: {\"fCnt\":\"5\"}")), "fCnt"), "0");          // a string
  EXPECT_EQ(field(build(rec("Sensor: {\"fCnt\":-1}")), "fCnt"), "0");             // negative
  EXPECT_EQ(field(build(rec("Sensor: {\"fCnt\":1.5}")), "fCnt"), "0");            // not an integer
  EXPECT_EQ(field(build(rec("Sensor: {\"fCnt\":4294967296}")), "fCnt"), "0");     // too big
  EXPECT_EQ(field(build(rec("Sensor: {\"a\":\"fCnt\",\"fCnt\":3}")), "fCnt"), "3"); // value, then key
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
  EXPECT_NE(j.find("\"path_len\":null,"), std::string::npos);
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
