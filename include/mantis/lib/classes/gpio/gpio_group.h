#pragma once

#include <cstddef>
#include <mantis/config.h>
#include <mantis/lib/errors/error_codes.h>
#include <memory>
#include <utility>
#include <vector>

namespace mantis::gpio {
    class gpio_claim;
}

namespace mantis::go {
    /**
     * @brief several GPIO pins of an SDR which belong together, see msdr_control::get_gpio_group. Everything said about
     * gpio_pin applies here too, including the errors
     *
     * Functions ending with _all, and write_levels, change all pins at once. For a single one of them use its number,
     * which returns INVALID_GPIO if it isn't part of the group.
     */
    class MANTIS_API gpio_group {
      public:
        using sptr = std::shared_ptr<gpio_group>;

        //! intended for internal use, see msdr_control::get_gpio_group
        gpio_group(std::vector<size_t> _pins, std::unique_ptr<gpio::gpio_claim> _claim);
        ~gpio_group();

        //! numbers of the pins, in the order they were asked for
        [[nodiscard]] const std::vector<size_t>& get_pins() const { return this->pins; }

        //! see gpio_pin::is_valid
        [[nodiscard]] bool is_valid() const;

        //! turn all pins into outputs which start at the same level. See gpio_pin::set_output
        errors::error_code set_output_all(bool level);

        //! turn all pins into inputs
        errors::error_code set_input_all();

        //! give all pins the same level. GPIO_NOT_OUTPUT if any of them is an input, in which case none change
        errors::error_code write_all(bool level);

        /**
         * @brief give every pin a level of its own
         * @param levels a level for each pin, in the order of get_pins
         * @return INVALID_ARGUMENT if there isn't exactly one level per pin, otherwise see write_all
         */
        errors::error_code write_levels(const std::vector<bool>& levels);

        //! {SUCCESS, level of each pin in the order of get_pins}, or an error and an empty vector
        [[nodiscard]] std::pair<errors::error_code, std::vector<bool>> read_all();

        //! see gpio_pin::set_output
        errors::error_code set_output(size_t num, bool level);

        //! see gpio_pin::set_input
        errors::error_code set_input(size_t num);

        //! see gpio_pin::write
        errors::error_code write(size_t num, bool level);

        //! see gpio_pin::read
        [[nodiscard]] std::pair<errors::error_code, bool> read(size_t num);

      private:
        const std::vector<size_t> pins;
        const std::unique_ptr<gpio::gpio_claim> claim;
    };
} // namespace mantis::go
