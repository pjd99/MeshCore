#include <gtest/gtest.h>

#include <string>
#include <helpers/ChannelMask.h>

static std::string fmt(uint64_t mask, size_t buf_size = 200) {
  char buf[200];
  EXPECT_TRUE(formatChannelMask(mask, buf, buf_size));
  return buf;
}

TEST(ChannelMask, ParsesList) {
  uint64_t m = 0;
  EXPECT_TRUE(parseChannelMask("0,3,5", 40, m));
  EXPECT_EQ(m, (1ULL << 0) | (1ULL << 3) | (1ULL << 5));
}

TEST(ChannelMask, ParsesSingleAndSpaces) {
  uint64_t m = 0;
  EXPECT_TRUE(parseChannelMask("7", 40, m));
  EXPECT_EQ(m, 1ULL << 7);
  EXPECT_TRUE(parseChannelMask(" 1 , 2,  39 ", 40, m));
  EXPECT_EQ(m, (1ULL << 1) | (1ULL << 2) | (1ULL << 39));
}

TEST(ChannelMask, DuplicatesAreHarmless) {
  uint64_t m = 0;
  EXPECT_TRUE(parseChannelMask("2,2,2", 40, m));
  EXPECT_EQ(m, 1ULL << 2);
}

TEST(ChannelMask, AllAndNone) {
  uint64_t m = 123;
  EXPECT_TRUE(parseChannelMask("none", 40, m));
  EXPECT_EQ(m, 0u);
  EXPECT_TRUE(parseChannelMask("all", 40, m));
  EXPECT_EQ(m, (1ULL << 40) - 1);
  EXPECT_TRUE(parseChannelMask("all", 64, m));
  EXPECT_EQ(m, ~0ULL);
}

TEST(ChannelMask, HighestChannelOf64) {
  uint64_t m = 0;
  EXPECT_TRUE(parseChannelMask("63", 64, m));
  EXPECT_EQ(m, 1ULL << 63);
}

TEST(ChannelMask, RejectsInvalidAndLeavesMaskUnchanged) {
  const char* bad[] = { "", " ", "40", "1,40", "1,,2", "1,", ",1", "-1", "a", "1 2", "0x1", "999999999999",
                        "ALL", "1;2" };
  for (const char* text : bad) {
    uint64_t m = 42;
    EXPECT_FALSE(parseChannelMask(text, 40, m)) << "'" << text << "'";
    EXPECT_EQ(m, 42u) << "'" << text << "'";
  }
  uint64_t m = 42;
  EXPECT_FALSE(parseChannelMask(nullptr, 40, m));
  EXPECT_FALSE(parseChannelMask("0", 0, m));
  EXPECT_FALSE(parseChannelMask("0", 65, m));
}

TEST(ChannelMask, Formats) {
  EXPECT_EQ(fmt(0), "none");
  EXPECT_EQ(fmt(1), "0");
  EXPECT_EQ(fmt((1ULL << 0) | (1ULL << 3) | (1ULL << 39)), "0,3,39");
  EXPECT_EQ(fmt(1ULL << 63), "63");
}

TEST(ChannelMask, FormatParseRoundTrip) {
  uint64_t in = (1ULL << 1) | (1ULL << 10) | (1ULL << 20) | (1ULL << 33);
  uint64_t out = 0;
  EXPECT_TRUE(parseChannelMask(fmt(in).c_str(), 40, out));
  EXPECT_EQ(in, out);
}

TEST(ChannelMask, FormatTruncatesWholeItems) {
  char buf[6];   // room for "0,1,2" but not "0,1,2,3"
  EXPECT_FALSE(formatChannelMask(0xF, buf, sizeof(buf)));
  EXPECT_STREQ(buf, "0,1,2");
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
