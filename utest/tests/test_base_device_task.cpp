#include "ut_mocks.h"
#include "base_device_task.h"

namespace {

// BaseDeviceTask has a protected constructor and protected members.
class TestTask : public BaseDeviceTask {
public:
    osThreadId_t thread() const { return osThreadId_; }
    QueueHandle_t queue() const { return msgQueue_; }
};

osThreadId_t const THREAD = reinterpret_cast<osThreadId_t>(0x11);
osMessageQueueId_t const QUEUE = reinterpret_cast<osMessageQueueId_t>(0x22);

using BaseDeviceTaskSmoke = UtTest;
using BaseDeviceTaskDeep = UtTest;

}  // namespace

TEST_F(BaseDeviceTaskSmoke, SetupThenBoundedDelaySleeps) {
    TestTask t;
    t.setup(THREAD, QUEUE);
    t.boundedDelay(0);
    ASSERT_EQ(ut::delays.size(), 1u);
}

TEST_F(BaseDeviceTaskDeep, SetupStoresThreadAndQueue) {
    TestTask t;
    t.setup(THREAD, QUEUE);
    EXPECT_EQ(t.thread(), THREAD);
    EXPECT_EQ(t.queue(), reinterpret_cast<QueueHandle_t>(QUEUE));
}

TEST_F(BaseDeviceTaskDeep, ResumeResumesThreadThenWaits50ms) {
    TestTask t;
    t.setup(THREAD, QUEUE);
    t.resume();
    ASSERT_EQ(osThreadResume_fake.call_count, 1u);
    EXPECT_EQ(osThreadResume_fake.arg0_val, THREAD);
    EXPECT_EQ(osThreadTerminate_fake.call_count, 0u);
    ASSERT_EQ(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(50));
}

TEST_F(BaseDeviceTaskDeep, ResumeWithAbortTerminatesThreadAndDoesNotWait) {
    TestTask t;
    t.setup(THREAD, QUEUE);
    t.resume(true);
    ASSERT_EQ(osThreadTerminate_fake.call_count, 1u);
    EXPECT_EQ(osThreadTerminate_fake.arg0_val, THREAD);
    EXPECT_EQ(osThreadResume_fake.call_count, 0u);
    EXPECT_TRUE(ut::delays.empty());
}

TEST_F(BaseDeviceTaskDeep, BoundedDelaySleepsTheRestOfTheBudget) {
    TestTask t;
    t.boundedDelay(0);
    t.boundedDelay(1234);
    t.boundedDelay(DETECTION_SLEEP_LOOP_LIMIT - 1);
    ASSERT_EQ(ut::delays.size(), 3u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(DETECTION_SLEEP_LOOP_LIMIT));
    EXPECT_EQ(ut::delays[1], pdMS_TO_TICKS(DETECTION_SLEEP_LOOP_LIMIT - 1234));
    EXPECT_EQ(ut::delays[2], pdMS_TO_TICKS(1));
}

TEST_F(BaseDeviceTaskDeep, BoundedDelayAtExactlyTheLimitSleepsZero) {
    TestTask t;
    t.boundedDelay(DETECTION_SLEEP_LOOP_LIMIT);
    ASSERT_EQ(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], 0u);
}

TEST_F(BaseDeviceTaskDeep, BoundedDelayOverTheLimitYieldsFiveTicks) {
    TestTask t;
    t.boundedDelay(DETECTION_SLEEP_LOOP_LIMIT + 1);
    t.boundedDelay(0xFFFFFFFFu);
    ASSERT_EQ(ut::delays.size(), 2u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(5));
    EXPECT_EQ(ut::delays[1], pdMS_TO_TICKS(5));
}
