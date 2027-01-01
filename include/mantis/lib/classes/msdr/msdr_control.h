#pragma once

#include <cstddef>
#include <mantis/config.h>
#include <mantis/lib/classes/gpio/gpio_group.h>
#include <mantis/lib/classes/gpio/gpio_pin.h>
#include <mantis/lib/errors/error_codes.h>
#include <memory>
#include <utility>
#include <vector>

namespace mantis::gpio {
    class gpio_bank;
    class gpio_session;
} // namespace mantis::gpio

namespace mantis::go {
    /**
     * @brief controls the parts of an SDR which don't belong to any channel, i.e. GPIO. Every channel and pipe has one,
     * see i_channel::get_control and mpipe::get_control. Thread safe
     *
     * They all control the same SDR, so a pin taken through one of them is in use for all others. What was taken
     * through a control stops working once its channel or pipe is closed, even if someone still holds the control.
     */
    class MANTIS_API msdr_control {
      public:
        using sptr = std::shared_ptr<msdr_control>;

        //! intended for internal use. The bank is shared by all controls of an SDR
        explicit msdr_control(std::shared_ptr<gpio::gpio_bank> bank);
        ~msdr_control();

        //! whether the SDR has any GPIO pins
        [[nodiscard]] bool has_gpio() const;

        //! numbers of all pins of the SDR, whether they are in use or not. They don't always start at 0
        [[nodiscard]] const std::vector<size_t>& get_gpio_pins() const;

        /**
         * @brief take a GPIO pin. It is in use for as long as the pointer exists and the channel isn't closed
         * @param num one of get_gpio_pins
         * @return SUCCESS and the pin, which is an input
         * @return GPIO_UNAVAILABLE and a nullptr if the SDR has no GPIO
         * @return INVALID_GPIO and a nullptr if there is no such pin
         * @return GPIO_IN_USE and a nullptr if someone else has it
         * @return CHANNEL_CLOSED / INVALID_SDR and a nullptr if the channel was closed, or the SDR is disconnected
         */
        [[nodiscard]] std::pair<errors::error_code, gpio_pin::sptr> get_gpio(size_t num);

        /**
         * @brief take several GPIO pins at once, or none of them if there is an error
         * @return SUCCESS and the pins, or a nullptr and one of the errors of get_gpio
         * @return INVALID_ARGUMENT and a nullptr if nums is empty, or has the same pin twice
         */
        [[nodiscard]] std::pair<errors::error_code, gpio_group::sptr> get_gpio_group(const std::vector<size_t>& nums);

        //! intended for internal use, called when the channel or pipe is closed. Frees all pins taken through this
        void close() noexcept;

      private:
        const std::shared_ptr<gpio::gpio_session> session;
    };
} // namespace mantis::go
