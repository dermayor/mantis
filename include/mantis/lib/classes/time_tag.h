#pragma once

#include <chrono>
#include <compare>
#include <cstdint>
#include <mantis/config.h>
#include <mantis/detail/utilities/time_utils.h>

/**
 * The amount of nanoseconds in a single second
 */
static constexpr double nanoseconds_in_second = 1e9;

namespace mantis {
    //! mantis time-tag. class is split into full seconds and fractional for increased accuracy
    class MANTIS_API time_tag {
        //! full seconds
        int64_t full_seconds{0};
        //! fractional seconds (decimal), always normalized to [0, 1)
        double frac_secs{0};

      public:
        time_tag() = default;

        //! frac_secs may be any value (including negatives), it is carried into full_secs as needed
        time_tag(int64_t full_secs, double frac_secs);

        time_tag(int64_t full_secs);

        template <typename TChrono, typename = std::enable_if_t<is_chrono_duration<TChrono>::value>>
        time_tag(TChrono rep) {
            // floor (and not duration_cast, which truncates towards 0) so that frac_secs is never negative
            auto full_secs = std::chrono::floor<std::chrono::seconds>(rep).count();
            auto frac_secs =
                std::chrono::duration_cast<std::chrono::nanoseconds>(rep - std::chrono::seconds(full_secs)).count();
            double frac_secs_d = static_cast<double>(frac_secs) / nanoseconds_in_second;

            this->full_seconds = full_secs;
            this->frac_secs = frac_secs_d;
        }

        [[nodiscard]] int64_t get_full_secs() const;
        [[nodiscard]] double get_frac_secs() const;

        //! full + fractional seconds as a single double. loses precision for large times, mainly useful for differences
        [[nodiscard]] double get_real_secs() const;

        bool operator==(const time_tag& other) const = default;
        // frac_secs is always normalized, so member-wise ordering is correct
        auto operator<=>(const time_tag& other) const = default;

        time_tag operator+(time_tag other) const;
        time_tag operator-(time_tag other) const;
        time_tag& operator+=(time_tag other);
        time_tag& operator-=(time_tag other);

        template <typename TChrono, typename = std::enable_if_t<is_chrono_duration<TChrono>::value>>
        time_tag operator+(TChrono rep) const;

        template <typename TChrono, typename = std::enable_if_t<is_chrono_duration<TChrono>::value>>
        time_tag operator-(TChrono rep) const;

        template <typename TChrono, typename = std::enable_if_t<is_chrono_duration<TChrono>::value>>
        time_tag& operator+=(TChrono rep);

        template <typename TChrono, typename = std::enable_if_t<is_chrono_duration<TChrono>::value>>
        time_tag& operator-=(TChrono rep);
    };
} // namespace mantis

#include "time_tag.tpp"
