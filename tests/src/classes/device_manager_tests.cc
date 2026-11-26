#include "mantis/lib/device_manager/device_manager.h"

// clang-tidy's include-order rule wants the gtest header first, while clang-format
// sorts this block alphabetically; both cannot hold, so the rule is suppressed
// for the first system include.
#include <algorithm>  // NOLINT
#include <atomic>
#include <chrono>
#include <cstdlib>  // setenv
#include <filesystem>
#include <format>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>
#include <thread>
#include <unistd.h>  // getpid
#include <vector>


// ============================================================================
// device_manager — concurrent access to connected_sdrs
// ============================================================================

namespace {

struct worker_stats {
    std::atomic<int> _rx_success{0};
    std::atomic<int> _tx_success{0};
    std::atomic<int> _connected_ok{0};
    std::atomic<int> _dump_ok{0};
    std::atomic<int> _failures{0};
};

bool contains_sdr(const std::vector<mantis::params::msdr_params>& connected,
                  const mantis::params::msdr_params& params) {
    return std::ranges::any_of(connected, [&params](const mantis::params::msdr_params& p) {
        return mantis::params::msdr_params::compare(params, p);
    });
}

void count_result(bool ok, std::atomic<int>& success, std::atomic<int>& failures) {
    if (ok) {
        success.fetch_add(1, std::memory_order_relaxed);
    } else {
        failures.fetch_add(1, std::memory_order_relaxed);
    }
}

bool write_file(const std::filesystem::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        return false;
    }
    out << content;
    return out.good();
}

}  // namespace

// ============================================================================
// Multithreaded hammering of get_rx_channel / get_tx_channel / get_connected /
// operator<< while the monitor thread is running — regression test for the
// data race on connected_sdrs (SCORPION-1033).
// ============================================================================

TEST(DeviceManagerTest, MultithreadedChannelAndConnectionAccess) {
    // The virtual rx file channel opens the file in read mode and throws if
    // it does not exist, so the temp file must be created first.
    const auto temp_file =
        std::filesystem::temp_directory_path() / std::format("mantis_gtest_{}.bin", ::getpid());
    ASSERT_TRUE(write_file(temp_file, std::string(64, '\0')));
    ASSERT_TRUE(std::filesystem::exists(temp_file));

    // Point MANTIS_CONFIG_FILE at a FORCE_VIRTUAL config so that dm.init()
    // takes the fast virtual-only branch (no UHD device finds): the writer
    // thread below then mutates connected_sdrs densely enough to reliably
    // race unlocked readers (mutants) under TSan. The env var must be set
    // before the singleton is first constructed, and this is the only test
    // in this binary that calls get_instance(), so setting it here is safe.
    const auto temp_config =
        std::filesystem::temp_directory_path() / std::format("mantis_gtest_{}.json", ::getpid());
    ASSERT_TRUE(
        write_file(temp_config, "{\n  \"ALLOW_VIRTUAL\": true,\n  \"FORCE_VIRTUAL\": true\n}\n"));
    ASSERT_EQ(::setenv("MANTIS_CONFIG_FILE", temp_config.string().c_str(), 1), 0);

    mantis::params::msdr_params params;
    params.name = "gtest_virtual_sdr";
    params.filename = temp_file.string();  // non-empty filename forces FILE mode

    auto& dm = mantis::device_manager::get_instance();

    const auto init_result = dm.init(1, params);
    EXPECT_EQ(init_result, mantis::errors::error_code::SUCCESS);

    worker_stats stats;
    const int num_threads = 6;
    const auto duration = std::chrono::milliseconds(1500);

    std::vector<std::jthread> threads;
    threads.reserve(num_threads + 1);
    for (int i = 0; i < num_threads; ++i) {
        threads.emplace_back([&dm, &params, &stats, duration]() {
            const auto deadline = std::chrono::steady_clock::now() + duration;
            while (std::chrono::steady_clock::now() < deadline) {
                // Channel sptrs live to the end of each loop iteration so
                // they are released before the next lookup.
                auto [rx_code, rx_channel] = dm.get_rx_channel(params, 0);
                count_result(rx_code == mantis::errors::error_code::SUCCESS &&
                                 rx_channel != nullptr,
                             stats._rx_success,
                             stats._failures);

                auto [tx_code, tx_channel] = dm.get_tx_channel(params, 0);
                count_result(tx_code == mantis::errors::error_code::SUCCESS &&
                                 tx_channel != nullptr,
                             stats._tx_success,
                             stats._failures);

                const auto connected = dm.get_connected();
                count_result(connected.size() >= 1 && contains_sdr(connected, params),
                             stats._connected_ok,
                             stats._failures);

                std::ostringstream ss;
                ss << dm;
                count_result(!ss.str().empty(), stats._dump_ok, stats._failures);
            }
        });
    }

    // Dedicated writer thread: keeps mutating connected_sdrs throughout the
    // window so that any unlocked accessor (mutants) races with a live write.
    //
    // dm.init_all(params) re-runs discovery; when UHD hardware is present this
    // appends to connected_sdrs (killing the init_all lock mutant). In this
    // hardware-less environment it early-returns NO_SDRS_FOUND without touching
    // the vector (verified) and each call costs a ~350 ms UHD find, so it is
    // only run occasionally here. The dense writes come from dm.init(1, params):
    // under FORCE_VIRTUAL it is a fast locked append of a new channelless
    // virtual SDR (no file descriptors), and the 5 ms interval bounds vector
    // growth to a few hundred SDRs so the readers' iterations stay cheap.
    threads.emplace_back([&dm, &params, duration]() {
        const auto deadline = std::chrono::steady_clock::now() + duration;
        int inits = 0;
        dm.init_all(params);
        while (std::chrono::steady_clock::now() < deadline) {
            dm.init(1, params);
            if (++inits % 50 == 0) {
                dm.init_all(params);  // keep init_all in the loop; its UHD find is slow
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });

    // jthreads join automatically when the vector is destroyed; clear() joins
    // them before the temp file is removed.
    threads.clear();
    std::filesystem::remove(temp_file);

    // Every worker must have succeeded at least once per accessor, with no
    // failed lookups.
    EXPECT_GT(stats._rx_success.load(), 0);
    EXPECT_GT(stats._tx_success.load(), 0);
    EXPECT_GT(stats._connected_ok.load(), 0);
    EXPECT_GT(stats._dump_ok.load(), 0);
    EXPECT_EQ(stats._failures.load(), 0);

    // Post-join sanity checks on the main thread.
    const auto connected = dm.get_connected();
    EXPECT_GE(connected.size(), 1);
    EXPECT_TRUE(contains_sdr(connected, params));

    auto [rx_code, rx_channel] = dm.get_rx_channel(params, 0);
    EXPECT_EQ(rx_code, mantis::errors::error_code::SUCCESS);
    EXPECT_NE(rx_channel, nullptr);

    auto [tx_code, tx_channel] = dm.get_tx_channel(params, 0);
    EXPECT_EQ(tx_code, mantis::errors::error_code::SUCCESS);
    EXPECT_NE(tx_channel, nullptr);
}
