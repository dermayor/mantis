#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace mantis::interfaces {
    /**
     * @brief the GPIO pins of a single SDR. Implemented by drivers that support them, see msdr::set_gpio. Bit n of
     * every mask is pin number n.
     *
     * Implementations don't have to be thread safe, nor to check whether pins exist or are in use: gpio_bank does. All
     * functions may throw driver exceptions.
     */
    class i_gpio {
      public:
        using uptr = std::unique_ptr<i_gpio>;

        static constexpr size_t MAX_PINS = 32; //!< pin numbers must be lower than this

        virtual ~i_gpio() = default;

        //! numbers of all pins, in ascending order. They may start at any number, and must never change
        [[nodiscard]] virtual std::vector<size_t> get_pins() const = 0;

        //! turn pins into inputs, which is also what they must be when the SDR is opened
        virtual void set_inputs(uint32_t mask) = 0;

        //! turn pins into outputs. They must never have any other level than the given one, not even for a moment
        virtual void set_outputs(uint32_t mask, uint32_t levels) = 0;

        //! change the levels of outputs, all at once
        virtual void write(uint32_t mask, uint32_t levels) = 0;

        //! levels of all pins, of outputs as well
        [[nodiscard]] virtual uint32_t read() = 0;
    };
} // namespace mantis::interfaces
