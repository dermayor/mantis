#pragma once

#include <chrono>
#include <mantis/lib/classes/time_tag.h>

#define UNIX_TIME_NOW std::chrono::high_resolution_clock::now().time_since_epoch()

#define UNIX_TIME_NOW_S  std::chrono::duration_cast<std::chrono::seconds>(UNIX_TIME_NOW)
#define UNIX_TIME_NOW_MS std::chrono::duration_cast<std::chrono::milliseconds>(UNIX_TIME_NOW)
#define UNIX_TIME_NOW_US std::chrono::duration_cast<std::chrono::microseconds>(UNIX_TIME_NOW)
#define UNIX_TIME_NOW_NS std::chrono::duration_cast<std::chrono::nanoseconds>(UNIX_TIME_NOW)

#define UNIX_TIME_NOW_S_COUNT  UNIX_TIME_NOW_S.count()
#define UNIX_TIME_NOW_MS_COUNT UNIX_TIME_NOW_MS.count()
#define UNIX_TIME_NOW_US_COUNT UNIX_TIME_NOW_US.count()
#define UNIX_TIME_NOW_NS_COUNT UNIX_TIME_NOW_NS.count()

/**
 * Unit Constants
 */
static constexpr double NANO = 1e-9;
static constexpr double MEGA = 1e6;

template<typename T>
concept is_chrono_duration =
    std::is_base_of_v<std::chrono::duration<typename T::rep, typename T::period>, T>;
