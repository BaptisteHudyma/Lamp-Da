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

namespace {
/// Save, forget the cache, and read the file back
void save_and_reload()
{
  fs::user::write_to_file();
  fs::user::clear_cached();
  fs::user::load_from_file();
}
size_t count_keys(const uint32_t prefix)
{
  uint32_t value = 0;
  size_t count = 0;
  for (uint32_t i = 1; i <= 8; ++i)
    count += fs::user::get_value(prefix + i, value) ? 1 : 0;
  return count;
}
} // namespace

// Every key removed: the file must not keep any old entry
TEST_F(FilesystemFixture, empty_list_erases_the_stored_list)
{
  for (uint32_t i = 1; i <= 4; ++i)
    fs::user::set_value(keepPrefix + i, i);
  save_and_reload();
  ASSERT_EQ(count_keys(keepPrefix), 4u);

  fs::user::clear_cached();
  save_and_reload();
  EXPECT_EQ(count_keys(keepPrefix), 0u);
}

// The list shrinks and the remaining values change: the new values win, nothing is padded or left over
TEST_F(FilesystemFixture, shorter_list_with_new_values)
{
  for (uint32_t i = 1; i <= 5; ++i)
    fs::user::set_value(keepPrefix + i, 100 + i);
  save_and_reload();

  fs::user::clear_cached();
  for (uint32_t i = 1; i <= 2; ++i)
    fs::user::set_value(keepPrefix + i, 900 + i);
  save_and_reload();

  EXPECT_EQ(count_keys(keepPrefix), 2u);
  uint32_t value = 0;
  for (uint32_t i = 1; i <= 2; ++i)
  {
    ASSERT_TRUE(fs::user::get_value(keepPrefix + i, value));
    EXPECT_EQ(value, 900 + i);
  }
}

// Same number of keys, other values
TEST_F(FilesystemFixture, same_size_list_overwrites_values)
{
  for (uint32_t i = 1; i <= 3; ++i)
    fs::user::set_value(keepPrefix + i, i);
  save_and_reload();

  for (uint32_t i = 1; i <= 3; ++i)
    fs::user::set_value(keepPrefix + i, i + 50);
  save_and_reload();

  uint32_t value = 0;
  for (uint32_t i = 1; i <= 3; ++i)
  {
    ASSERT_TRUE(fs::user::get_value(keepPrefix + i, value));
    EXPECT_EQ(value, i + 50);
  }
}

// Growing after a shrink, several times in a row
TEST_F(FilesystemFixture, list_can_shrink_and_grow_repeatedly)
{
  const uint32_t sizes[] = {6, 2, 5, 0, 3, 1, 7};
  for (const uint32_t size: sizes)
  {
    fs::user::clear_cached();
    for (uint32_t i = 1; i <= size; ++i)
      fs::user::set_value(keepPrefix + i, size * 10 + i);
    save_and_reload();

    ASSERT_EQ(count_keys(keepPrefix), size) << "after saving " << size << " keys";
    uint32_t value = 0;
    for (uint32_t i = 1; i <= size; ++i)
    {
      ASSERT_TRUE(fs::user::get_value(keepPrefix + i, value));
      EXPECT_EQ(value, size * 10 + i);
    }
  }
}

// The system file follows the same rules
TEST(filesystem_system, shorter_list_does_not_bring_old_keys_back)
{
  hal::filesystem::delete_file("/.internal.par");
  fs::system::clear_cached();
  for (uint32_t i = 1; i <= 4; ++i)
    fs::system::set_value(keepPrefix + i, i);
  fs::system::write_to_file();

  fs::system::clear_cached();
  fs::system::set_value(keepPrefix + 1, 77);
  fs::system::write_to_file();

  fs::system::clear_cached();
  fs::system::load_from_file();
  uint32_t value = 0;
  ASSERT_TRUE(fs::system::get_value(keepPrefix + 1, value));
  EXPECT_EQ(value, 77u);
  for (uint32_t i = 2; i <= 4; ++i)
    EXPECT_FALSE(fs::system::get_value(keepPrefix + i, value)) << "key " << i << " came back";

  fs::system::clear_cached();
  hal::filesystem::delete_file("/.internal.par");
}

} // namespace lampda
