#pragma once

#include <mantis/lib/driver_specific/interfaces/i_device_finder.h>

namespace mantis::driver_impl::virtual_i {
    //! "finds" virtual sdrs by creating them
    class virtual_device_finder : public interfaces::i_device_finder<virtual_device_finder> {
      public:
        [[nodiscard]] static mantis::errors::error_code init(unsigned int required_num,
                                                             std::vector<mantis::go::msdr::sptr>& o_initialized_sdrs,
                                                             const params::msdr_params& params = {});

        //! there are no virtual sdrs until they are created
        [[nodiscard]] static std::vector<params::msdr_params> find_unused(const params::msdr_params& params);

        [[nodiscard]] static size_t get_num_connected_unused(const params::msdr_params& params);
    };
} // namespace mantis::driver_impl::virtual_i
