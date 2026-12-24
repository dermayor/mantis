#pragma once

#include <memory>

namespace mantis::go {
    /**
     * @brief object to control expanded SDR functionality -- i.e GPIO
     * TODO: may need to make this CRTP for each sdr type
     *
     */
    class msdr_control {
      public:
        using sptr = std::shared_ptr<msdr_control>;
    };
} // namespace mantis::go
