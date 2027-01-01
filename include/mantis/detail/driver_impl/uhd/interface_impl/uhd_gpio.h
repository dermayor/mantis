#pragma once

#include <mantis/lib/classes/msdr/msdr_params.h>
#include <mantis/lib/driver_specific/interfaces/i_gpio.h>
#include <uhd/usrp/multi_usrp.hpp>

namespace mantis::driver_impl::uhd_i {
    /**
     * @brief GPIO pins of the connectors of a USRP (called FP0 by UHD), always controlled manually and never by the
     * radio (ATR)
     */
    class uhd_gpio : public interfaces::i_gpio {
      public:
        /**
         * @brief find out which pins a device has
         * @param usrp the open device
         * @param params params of the device. The type and product tell which pins a b200 series device has, as UHD
         * always claims 32 of them. The x300 series is asked for its pins
         * @return nullptr if it has none, or if we don't know them
         */
        [[nodiscard]] static interfaces::i_gpio::uptr make(const uhd::usrp::multi_usrp::sptr& usrp,
                                                           const params::msdr_params& params);

        //! see make
        uhd_gpio(uhd::usrp::multi_usrp::sptr _usrp, std::vector<size_t> _pins)
            : usrp(std::move(_usrp)), pins(std::move(_pins)) {}

        [[nodiscard]] std::vector<size_t> get_pins() const override { return this->pins; }
        void set_inputs(uint32_t mask) override;
        void set_outputs(uint32_t mask, uint32_t levels) override;
        void write(uint32_t mask, uint32_t levels) override;
        [[nodiscard]] uint32_t read() override;

      private:
        const uhd::usrp::multi_usrp::sptr usrp;
        const std::vector<size_t> pins;
    };
} // namespace mantis::driver_impl::uhd_i
