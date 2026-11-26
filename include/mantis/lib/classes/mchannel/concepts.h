#pragma once

#include "mantis/lib/driver_specific/interfaces/i_channel.h"
#include <concepts>

namespace mantis::go::concepts {
    /**
     * The inverse of the other is_mchannel helper struct
     */
    template<typename>
    struct is_mchannel: std::false_type {};

    /**
     * Helper struct that should only work for mantis channels (like mantis::mrx_channel and mantis::mtx_channel)
     */
    template<typename T>
    struct is_mchannel<mantis::interfaces::i_channel<T>> : std::true_type {};

    /**
     * Concept that fits for mantis channels (like mantis::mrx_channel and mantis::mtx_channel)
     */
    template<typename U>
    concept mchannel = is_mchannel<std::remove_cvref_t<U>>::value;
}