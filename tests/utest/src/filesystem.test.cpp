#include <gtest/gtest.h>

#include <cstdint>

#include "src/system/bsp/filesystem.h"
#include "src/system/hal/filesystem.h"

namespace lampda {

namespace {

namespace fs = bsp::filesystem;

/// Same file name as the one used by the user parameters
constexpr const char* userFile = "/.lampda.par";

constexpr uint32_t keepPrefix = 0x00100000;
constexpr uint32_t dropPrefix = 0x00200000;
constexpr uint32_t prefixMask = 0xfff00000;

/// Start and end each test without a parameter file or cached values
struct FilesystemFixture : public ::testing::Test
{
  void SetUp() override
  {
    hal::filesystem::delete_file(userFile);
    fs::user::clear_cached();
  }
  void TearDown() override
  {
    hal::filesystem::delete_file(userFile);
    fs::user::clear_cached();
  }
};

} // namespace

TEST_F(FilesystemFixture, saved_values_are_loaded_back)
{
  for (uint32_t i = 1; i <= 3; ++i)
    fs::user::set_value(keepPrefix + i, i * 10);
  fs::user::write_to_file();

  fs::user::clear_cached();
  ASSERT_TRUE(fs::user::load_from_file());

  for (uint32_t i = 1; i <= 3; ++i)
  {
    uint32_t value = 0;
    ASSERT_TRUE(fs::user::get_value(keepPrefix + i, value));
    EXPECT_EQ(value, i * 10);
  }
}

// A shorter list is written over the start of the old file: the old entries after it must not come back
TEST_F(FilesystemFixture, dropped_keys_do_not_come_back)
{
  for (uint32_t i = 1; i <= 3; ++i)
    fs::user::set_value(keepPrefix + i, i);
  for (uint32_t i = 1; i <= 2; ++i)
    fs::user::set_value(dropPrefix + i, i);
  fs::user::write_to_file();

  // same as a mode store migration
  EXPECT_EQ(fs::user::dropMatchingKeys(dropPrefix, prefixMask), 2u);
  fs::user::write_to_file();

  fs::user::clear_cached();
  ASSERT_TRUE(fs::user::load_from_file());

  uint32_t value = 0;
  for (uint32_t i = 1; i <= 3; ++i)
    EXPECT_TRUE(fs::user::get_value(keepPrefix + i, value)) << "kept key " << i << " is missing";
  for (uint32_t i = 1; i <= 2; ++i)
    EXPECT_FALSE(fs::user::get_value(dropPrefix + i, value)) << "dropped key " << i << " came back";
}

// A save interrupted by a power loss leaves a half written temporary file: the real file must still be the old one
TEST_F(FilesystemFixture, interrupted_save_keeps_previous_file)
{
  fs::user::set_value(keepPrefix + 1, 111);
  fs::user::write_to_file();

  {
    const uint8_t garbage[3] = {1, 2, 3};
    hal::filesystem::HAL_File tmp;
    ASSERT_TRUE(tmp.open("/.lampda.par.tmp", hal::filesystem::HAL_File::OpenType::WRITE));
    tmp.write(garbage, sizeof(garbage));
    tmp.close();
  }

  fs::user::clear_cached();
  ASSERT_TRUE(fs::user::load_from_file());
  uint32_t value = 0;
  ASSERT_TRUE(fs::user::get_value(keepPrefix + 1, value));
  EXPECT_EQ(value, 111u);

  // the next save must not be disturbed by the leftover
  fs::user::set_value(keepPrefix + 2, 222);
  fs::user::write_to_file();
  fs::user::clear_cached();
  ASSERT_TRUE(fs::user::load_from_file());
  EXPECT_TRUE(fs::user::get_value(keepPrefix + 1, value));
  ASSERT_TRUE(fs::user::get_value(keepPrefix + 2, value));
  EXPECT_EQ(value, 222u);

  hal::filesystem::delete_file("/.lampda.par.tmp");
}

} // namespace lampda
