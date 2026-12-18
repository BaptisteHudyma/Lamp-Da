#include <gtest/gtest.h>

#include "src/system/bsp/filesystem.h"
#include "src/system/logic/alerts.h"

namespace lampda {

/// Finding 7 of AUDIT.md: clearing the user settings must not run the boot-time loading step
class user_format_test : public ::testing::Test
{
protected:
  void SetUp() override { logic::alerts::manager.clear(logic::alerts::Type::SYSTEM_SLEEP_SKIPPED); }
  void TearDown() override { logic::alerts::manager.clear(logic::alerts::Type::SYSTEM_SLEEP_SKIPPED); }
};

TEST_F(user_format_test, clearing_user_settings_does_not_raise_the_dirty_sleep_alert)
{
  bsp::filesystem::user::set_value(42, 1);

  bsp::filesystem::user::format();

  EXPECT_FALSE(logic::alerts::manager.is_raised(logic::alerts::Type::SYSTEM_SLEEP_SKIPPED));
}

TEST_F(user_format_test, clearing_user_settings_forgets_the_values)
{
  bsp::filesystem::user::set_value(42, 1);
  ASSERT_TRUE(bsp::filesystem::user::doKeyExists(42));

  bsp::filesystem::user::format();

  EXPECT_FALSE(bsp::filesystem::user::doKeyExists(42));
}

} // namespace lampda
