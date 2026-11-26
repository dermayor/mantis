#pragma once

#include <chrono>
#include <cmath>
#include <mantis/config.h>
#include <mantis/lib/utilities/time_utils.h>
#include <nlohmann/json.hpp>

namespace mantis {
//! mantis time-tag. struct is split into full seconds and fractional for increased accuracy
class MANTIS_API time_tag {
    //! full seconds
    int64_t _integer_seconds;
    //! fractional seconds (decimal)
    double _frac_seconds;

public:
    time_tag() = default;

    /**
     * @brief Construct a time tag from full and fractional seconds.
     * @param full_secs integer seconds
     * @param frac_secs fractional seconds, must lie within (-1, 1)
     */
    time_tag(int64_t full_secs, double frac_secs);

    /**
     * @brief Construct a time tag from whole seconds (fractional part is zero).
     * @param full_secs integer seconds
     */
    time_tag(int64_t full_secs);  // NOSONAR(S109) NOLINT(google-explicit-constructor)

    /**
     * @brief Construct a time tag from a std::chrono duration (e.g. 100ns, 5ms).
     * @tparam TChrono a std::chrono duration type
     * @param rep duration to convert
     */
    template<is_chrono_duration TChrono>
    explicit time_tag(TChrono rep);

    /**
     * @return the full_seconds
     */
    [[nodiscard]] int64_t get_full_secs() const;

    /**
     * @return the frac_seconds
     */
    [[nodiscard]] double get_frac_secs() const;

    /**
     * @return signed double version of the number(frac and full together).
     * @note When calling it you lose some accuracy. Because it convert the number to just double.
     */
    [[nodiscard]] double get_real_secs() const;

    /**
     * Make sure _frac_seconds is between -1 and 1 and fix it if not.
     */
    static time_tag normalize(int64_t full, double frac);

    /**
     * Converts the time tag to a formatted string representation.
     *
     * The output follows the pattern:
     * "DD-MM-YYYY__HH-MM-SS.MMMMMM" where MMMMMM represents microseconds (6 digits).
     *
     * The conversion handles rounding overflow for fractional seconds by incrementing
     * the seconds component when microsecond value reaches 1,000,000.
     *
     * @return std::string Formatted time string in DD-MM-YYYY__HH-MM-SS.MMMMMM format
     *
     * Example output: "15-03-2024__14-30-45.123456"
     */
    explicit operator std::string() const;

    //! three-way comparison of two time tags
    std::partial_ordering operator<=>(const time_tag& other) const;
    //! equality comparison of two time tags
    bool operator==(const time_tag& other) const = default;
    //! product of two time tags (seconds times seconds)
    time_tag operator*(const time_tag& other) const;
    //! quotient of two time tags, throws on division by zero
    time_tag operator/(const time_tag& other) const;
    //! sum of two time tags
    time_tag operator+(const time_tag& other) const;
    //! difference of two time tags
    time_tag operator-(const time_tag& other) const;
    //! multiply in place by another time tag
    time_tag& operator*=(const time_tag& other);
    //! divide in place by another time tag, throws on division by zero
    time_tag& operator/=(const time_tag& other);
    //! add in place another time tag
    time_tag& operator+=(const time_tag& other);
    //! subtract in place another time tag
    time_tag& operator-=(const time_tag& other);

    //! add a std::chrono duration to this time tag
    template<is_chrono_duration TChrono>
    time_tag operator+(TChrono rep) const;

    //! subtract a std::chrono duration from this time tag
    template<is_chrono_duration TChrono>
    time_tag operator-(TChrono rep) const;

    //! product of this time tag and a std::chrono duration
    template<is_chrono_duration TChrono>
    time_tag operator*(TChrono rep) const;

    //! quotient of this time tag and a std::chrono duration
    template<is_chrono_duration TChrono>
    time_tag operator/(TChrono rep) const;

    //! add a std::chrono duration in place
    template<is_chrono_duration TChrono>
    time_tag& operator+=(TChrono rep);

    //! subtract a std::chrono duration in place
    template<is_chrono_duration TChrono>
    time_tag& operator-=(TChrono rep);

    //! multiply in place by a std::chrono duration
    template<is_chrono_duration TChrono>
    time_tag& operator*=(TChrono rep);

    //! divide in place by a std::chrono duration
    template<is_chrono_duration TChrono>
    time_tag& operator/=(TChrono rep);
};

/**
 * @brief Deserialize a time_tag from JSON.
 *
 * Supports multiple JSON formats:
 *   - {"full_secs": N, "frac_secs": D} — two-parameter constructor
 *   - {"full_secs": N} — integer seconds constructor
 *   - {"real_secs": D} — single double, split into full + fractional seconds
 *   - {"milliseconds": N} — std::chrono::milliseconds constructor
 *   - {"microseconds": N} — std::chrono::microseconds constructor
 *   - {"nanoseconds": N} — std::chrono::nanoseconds constructor
 *   - {} or missing keys — default constructor
 *
 * @param j JSON object containing time tag parameters
 * @param tag time_tag instance to populate
 * @throws std::invalid_argument if j is not an object or values cannot be converted
 */
MANTIS_API void from_json(const nlohmann::json& j, time_tag& tag);

}  // namespace mantis

#include "time_tag.tpp"