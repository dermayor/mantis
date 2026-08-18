#pragma once

#include <memory>

namespace mantis::go {
    /**
     * @brief object to control expanded SDR functionality -- i.e GPIO
     * TODO: may need to make this CRTP for each sdr type
     *
     */
    class control {
        using sptr = std::shared_ptr<control>;
    };
} // namespace mantis::go
