#pragma once

#include <cstddef>
#include <mantis/config.h>
#include <mantis/lib/errors/error_codes.h>
#include <memory>
#include <utility>

namespace mantis::gpio {
    class gpio_claim;
}

namespace mantis::go {
    /**
     * @brief a single GPIO pin of an SDR, see msdr_control::get_gpio. It belongs to whoever holds the pointer, no one
     * else can take it meanwhile. Thread safe
     *
     * It starts as an input. Once the pointer is gone, or the channel (or pipe) it was taken through is closed, it goes
     * back to being an input and is free again.
     *
     * All functions that talk to the SDR return CHANNEL_CLOSED if that channel was closed, INVALID_SDR if the SDR is
     * disconnected, and GPIO_FAILURE if the driver failed.
     */
    class MANTIS_API gpio_pin {
      public:
        using sptr = std::shared_ptr<gpio_pin>;

        //! intended for internal use, see msdr_control::get_gpio
        gpio_pin(size_t _num, std::unique_ptr<gpio::gpio_claim> _claim);
        ~gpio_pin();

        [[nodiscard]] size_t get_number() const { return this->num; }

        //! false once the channel it was taken through is closed, or the SDR is disconnected
        [[nodiscard]] bool is_valid() const;

        /**
         * @brief turn the pin into an output
         * @param level level to start at, true for high. It never has the wrong one, not even for a moment
         */
        errors::error_code set_output(bool level);

        //! turn the pin into an input
        errors::error_code set_input();

        /**
         * @brief change the level of an output, true for high
         * @return GPIO_NOT_OUTPUT if set_output wasn't called before
         */
        errors::error_code write(bool level);

        /**
         * @brief get the current level, true for high. Outputs can be read as well
         * @return {SUCCESS, level}, or an error and false
         */
        [[nodiscard]] std::pair<errors::error_code, bool> read();

      private:
        const size_t num;
        const std::unique_ptr<gpio::gpio_claim> claim;
    };
} // namespace mantis::go
