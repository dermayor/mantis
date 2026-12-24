//! streaming through the uhd driver must not allocate on every call, as that may take long at the worst moment. Uses
//! the fake usrp, whose recv doesn't allocate, and whose send always does so equally. What UHD itself does isn't tested
#include "fake_uhd/fake_usrp.h"
#include "test_utils.h"
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <mantis/mantis.h>
#include <new>

using namespace mantis;
using fake::sample;
using ec = errors::error_code;

//! by this thread only, as the device manager has one of its own
static thread_local size_t allocations = 0;

void* operator new(size_t size) {
    allocations++;
    if (void* ptr = std::malloc(size == 0 ? 1 : size)) {
        return ptr;
    }
    throw std::bad_alloc();
}
void operator delete(void* ptr) noexcept { std::free(ptr); }
void operator delete(void* ptr, size_t) noexcept { std::free(ptr); }

static void init_fake(const temp_dir& dir) {
    use_config(dir, R"({"ALLOW_VIRTUAL": false})");
    setenv("MANTIS_FAKE_USRP", "x300", 1);
    REQUIRE(init(1, {}) == ec::SUCCESS);
}

//! allocations of 10 calls, after a first one which is allowed to
template <typename Func> static size_t count_allocations(Func func) {
    func();
    const size_t before = allocations;
    for (int i = 0; i < 10; i++) {
        func();
    }
    return allocations - before;
}

TEST_CASE("receiving doesn't allocate") {
    temp_dir dir;
    init_fake(dir);
    std::vector<sample> first(100), second(100);
    go::mrx_metadata md;
    size_t received = 0;
    {
        const auto rx = get_rx_channel({}, 0).second;
        REQUIRE(rx->start() == ec::SUCCESS);
        CHECK(count_allocations([&]() { received += rx->receive(first.data(), first.size(), md); }) == 0);
    }
    {
        const auto pipe = open_pipe({.tx_chan_num = 0, .rx_chan_num = 2, .source_params = {}}).second;
        REQUIRE(pipe->start() == ec::SUCCESS);
        const std::vector<char*> raw{reinterpret_cast<char*>(first.data()), reinterpret_cast<char*>(second.data())};
        CHECK(count_allocations([&]() { received += pipe->receive(raw, sizeof(sample), first.size(), md); }) == 0);
        // the templated version has to convert the pointers
        const std::vector<sample*> typed{first.data(), second.data()};
        CHECK(count_allocations([&]() { received += pipe->receive(typed, first.size(), md); }) == 10);
    }
    CHECK(received == 33 * first.size());
}

TEST_CASE("sending doesn't allocate") {
    temp_dir dir;
    init_fake(dir);
    const std::vector<sample> data(100);
    go::mtx_metadata md;
    // the fake keeps a copy of what was sent, which is all that may be allocated: a vector for each channel, and one
    // that holds them
    const auto tx = get_tx_channel({}, 0).second;
    CHECK(count_allocations([&]() { (void)tx->send(data.data(), data.size(), md); }) == 20);
}
