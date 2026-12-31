#pragma once

#include <atomic>
#include <cstdint>
#include <mantis/lib/driver_specific/interfaces/i_gpio.h>
#include <mantis/lib/errors/error_codes.h>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

/**
 * @file
 * @brief tracks who uses which GPIO pin of an SDR.
 *
 * There is one gpio_bank per SDR. Whoever takes channels gets a gpio_session, and every pin or group of pins taken
 * through it is a gpio_claim. A pin becomes an input and is free again once its claim is destroyed or its session is
 * closed, whichever happens first.
 */
namespace mantis::gpio {
    //! all pins of an SDR, and which of them are in use. Thread safe
    class gpio_bank {
      public:
        //! @param _driver nullptr if the SDR has no GPIO
        explicit gpio_bank(interfaces::i_gpio::uptr _driver);

        //! numbers of all pins, empty if the SDR has no GPIO
        [[nodiscard]] const std::vector<size_t>& get_pins() const { return this->pins; }

        //! numbers of the pins that are in use
        [[nodiscard]] std::vector<size_t> get_taken();

        //! the SDR is gone, from now on nothing is sent to it. Doesn't wait for calls which are talking to it
        void invalidate() { this->valid = false; }

        //! turn pins that are still in use into inputs, and let go of the driver so that the device can be closed
        void close();

      private:
        friend class gpio_session;
        friend class gpio_claim;

        //! turn pins into inputs and free them. Never throws. The lock must be held
        void free_pins(uint32_t mask) noexcept;

        const std::vector<size_t> pins;
        std::atomic<bool> valid{true};
        //! guards everything below, and all calls to the driver: a driver may read all pins, and then write them back
        std::mutex lock;
        interfaces::i_gpio::uptr driver;
        uint32_t taken = 0;
        uint32_t outputs = 0;
    };

    class gpio_claim;

    //! the pins which are used through the same channel or pipe. Thread safe
    class gpio_session : public std::enable_shared_from_this<gpio_session> {
      public:
        explicit gpio_session(std::shared_ptr<gpio_bank> _bank) : bank(std::move(_bank)) {}

        /**
         * @brief take pins, either all of them or none
         * @return SUCCESS and the claim, or an error (see msdr_control::get_gpio_group) and a nullptr
         */
        [[nodiscard]] std::pair<errors::error_code, std::unique_ptr<gpio_claim>> take(const std::vector<size_t>& nums);

        //! free all pins of this session. What was taken through it stops working
        void close() noexcept;

        [[nodiscard]] const gpio_bank& get_bank() const { return *this->bank; }

      private:
        friend class gpio_claim;

        const std::shared_ptr<gpio_bank> bank;
        // guarded by the lock of the bank
        bool open = true;
        uint32_t held = 0;
    };

    /**
     * @brief pins that belong to someone, who may use them until this is destroyed. Thread safe
     *
     * Everything returns CHANNEL_CLOSED if the session was closed, INVALID_SDR if the SDR is gone, INVALID_GPIO if the
     * mask has pins that aren't part of the claim, and GPIO_FAILURE if the driver failed.
     */
    class gpio_claim {
      public:
        gpio_claim(std::shared_ptr<gpio_session> _session, uint32_t _mask)
            : session(std::move(_session)), mask(_mask) {}
        gpio_claim(const gpio_claim&) = delete;
        gpio_claim& operator=(const gpio_claim&) = delete;
        ~gpio_claim();

        [[nodiscard]] uint32_t get_mask() const { return this->mask; }
        [[nodiscard]] bool is_valid() const;

        errors::error_code set_inputs(uint32_t which);
        errors::error_code set_outputs(uint32_t which, uint32_t levels);
        //! GPIO_NOT_OUTPUT if any of the pins is an input, in which case none are changed
        errors::error_code write(uint32_t which, uint32_t levels);
        [[nodiscard]] std::pair<errors::error_code, uint32_t> read(uint32_t which);

      private:
        //! check that the pins can be used, and call func(bank) while holding the lock
        template <typename Func> errors::error_code use(uint32_t which, Func func);

        const std::shared_ptr<gpio_session> session;
        const uint32_t mask;
    };
} // namespace mantis::gpio
