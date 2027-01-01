#pragma once

#include <mantis/lib/driver_specific/interfaces/i_gpio.h>
#include <numeric>

namespace mantis::driver_impl::virtual_i {
    /**
     * @brief GPIO pins which only exist in memory, numbered from 0. Nothing is connected to them: inputs are always
     * low, and outputs have the level that was written
     */
    class virtual_gpio : public interfaces::i_gpio {
      public:
        //! @param _pin_num number of pins, up to MAX_PINS
        explicit virtual_gpio(size_t _pin_num) : pin_num(_pin_num) {}

        [[nodiscard]] std::vector<size_t> get_pins() const override {
            std::vector<size_t> pins(this->pin_num);
            std::iota(pins.begin(), pins.end(), 0);
            return pins;
        }

        void set_inputs(uint32_t mask) override { this->levels &= ~mask; }

        void set_outputs(uint32_t mask, uint32_t new_levels) override { this->write(mask, new_levels); }

        void write(uint32_t mask, uint32_t new_levels) override {
            this->levels = (this->levels & ~mask) | (new_levels & mask);
        }

        [[nodiscard]] uint32_t read() override { return this->levels; }

      private:
        const size_t pin_num;
        uint32_t levels = 0;
    };
} // namespace mantis::driver_impl::virtual_i
