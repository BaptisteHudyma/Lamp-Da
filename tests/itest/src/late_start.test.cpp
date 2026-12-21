#include <gtest/gtest.h>
#include <chrono>
#include <thread>

#include "src/system/hal/time.h"

#include "src/system/logic/behavior.h"

namespace lampda {

using namespace std::chrono_literals;

/// The shutdown must not run while the late start thread (bluetooth, imu) is still starting components: it would
/// restart them after they were shut down, or write to a disabled I2C bus
TEST(late_start_test, shutdown_waits_for_the_late_start_thread)
{
  logic::behavior::internal::set_late_start_pending(true);
  const uint32_t startTime = hal::time_ms();
  std::thread lateStart([]() {
    std::this_thread::sleep_for(400ms);
    logic::behavior::internal::set_late_start_pending(false);
  });

  logic::behavior::internal::wait_late_start_done();
  const uint32_t waited = hal::time_ms() - startTime;
  lateStart.join();

  EXPECT_GE(waited, 400u);
  EXPECT_LT(waited, 1000u);
}

TEST(late_start_test, shutdown_does_not_wait_without_a_late_start_thread)
{
  logic::behavior::internal::set_late_start_pending(false);

  const uint32_t startTime = hal::time_ms();
  logic::behavior::internal::wait_late_start_done();

  EXPECT_LT(hal::time_ms() - startTime, 50u);
}

} // namespace lampda
