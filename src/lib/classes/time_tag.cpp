#include "mantis/lib/utilities/prints.h"

#include <format>
#include <mantis/lib/classes/time_tag.h>

mantis::time_tag::time_tag(int64_t full_secs, double frac_secs) :
    _integer_seconds(full_secs), _frac_seconds(frac_secs) {
    if (std::isnan(frac_secs) || std::isinf(frac_secs)) {
        throw std::invalid_argument("frac_secs is NaN or Inf");
    }
    if (frac_secs >= 1.0 || frac_secs <= -1.0) {
        throw std::invalid_argument("frac_secs out of range (-1, 1)");
    }
    if (frac_secs < 0 && full_secs > 0) {
        throw std::invalid_argument("frac_secs is negative but full_secs is positive");
    }
    if (full_secs < 0 && frac_secs > 0) {
        _frac_seconds = -frac_secs;
    }
}

mantis::time_tag::time_tag(int64_t full_secs) : _integer_seconds(full_secs), _frac_seconds(0) {}

int64_t mantis::time_tag::get_full_secs() const {
    return this->_integer_seconds;
}

double mantis::time_tag::get_frac_secs() const {
    return this->_frac_seconds;
}

double mantis::time_tag::get_real_secs() const {
    return static_cast<double>(this->_integer_seconds) + this->_frac_seconds;
}

mantis::time_tag mantis::time_tag::normalize(int64_t full, double frac) {
    if (std::isnan(frac) || std::isinf(frac)) {
        throw std::invalid_argument("frac is NaN or Inf");
    }

    // keeping the absolute value while ensuring frac is in (-1,+1)
    auto carry = static_cast<int64_t>(frac);
    full += carry;
    frac -= static_cast<double>(carry);

    // handling case full and frac are of opposite signs
    if (full > 0 && frac < 0.0) {
        full -= 1;
        frac += 1.0;
    } else if (full < 0 && frac > 0.0) {
        full += 1;
        frac -= 1.0;
    }

    return {full, frac};
}

mantis::time_tag::operator std::string() const {
    std::time_t tt = this->_integer_seconds;

    std::tm tm{};

    localtime_r(&tt, &tm);

    auto frac_micro = static_cast<int32_t>(std::round(this->_frac_seconds * MEGA));

    // Handle rounding overflow (rare)
    if (frac_micro == MEGA) {
        frac_micro = 0;
        tt += 1;
        localtime_r(&tt, &tm);
    }

    return std::format("{:02}-{:02}-{:04}__{:02}-{:02}-{:02}.{:06}",
                       tm.tm_mday,
                       tm.tm_mon + 1,
                       tm.tm_year + 1900,
                       tm.tm_hour,
                       tm.tm_min,
                       tm.tm_sec,
                       frac_micro);
}

std::partial_ordering mantis::time_tag::operator<=>(const mantis::time_tag& other) const {
    if (auto cmp = this->_integer_seconds <=> other._integer_seconds; cmp != 0) {
        return cmp;
    }

    return this->_frac_seconds <=> other._frac_seconds;
}

mantis::time_tag mantis::time_tag::operator*(const mantis::time_tag& other) const {
    const double frac_product = static_cast<double>(this->_integer_seconds) * other._frac_seconds +
                                static_cast<double>(other._integer_seconds) * this->_frac_seconds +
                                this->_frac_seconds * other._frac_seconds;
    const int64_t full = this->_integer_seconds * other._integer_seconds;
    return normalize(full, frac_product);
}

mantis::time_tag mantis::time_tag::operator/(const mantis::time_tag& other) const {
    const double dividend = this->get_real_secs();
    const double divisor = other.get_real_secs();
    if (divisor == 0.0) {
        throw std::invalid_argument("Division by zero");
    }

    const double result = dividend / divisor;

    long double full_part{};
    const long double frac_part = std::modf(result, &full_part);

    return {static_cast<int64_t>(full_part), static_cast<double>(frac_part)};
}

mantis::time_tag mantis::time_tag::operator+(const mantis::time_tag& other) const {
    const int64_t full_sum = this->_integer_seconds + other._integer_seconds;
    const double frac_sum = this->_frac_seconds + other._frac_seconds;
    return normalize(full_sum, frac_sum);
}

mantis::time_tag mantis::time_tag::operator-(const mantis::time_tag& other) const {
    const int64_t full_difference = this->_integer_seconds - other._integer_seconds;
    const double frac_difference = this->_frac_seconds - other._frac_seconds;
    return normalize(full_difference, frac_difference);
}

mantis::time_tag& mantis::time_tag::operator+=(const mantis::time_tag& other) {
    auto result = *this + other;
    *this = result;
    return *this;
}

mantis::time_tag& mantis::time_tag::operator-=(const mantis::time_tag& other) {
    auto result = *this - other;
    *this = result;
    return *this;
}

mantis::time_tag& mantis::time_tag::operator*=(const mantis::time_tag& other) {
    auto result = *this * other;
    *this = result;
    return *this;
}

mantis::time_tag& mantis::time_tag::operator/=(const mantis::time_tag& other) {
    auto result = *this / other;
    *this = result;
    return *this;
}

void mantis::from_json(const nlohmann::json& j, time_tag& tag) {
    if (!j.is_object()) {
        throw std::invalid_argument("time_tag from_json expects a JSON object");
    }

    auto has_key = [&](const char* key) {
        return j.contains(key);
    };

    if (has_key("full_secs") && has_key("frac_secs")) {
        const int64_t full_secs = j.at("full_secs").get<int64_t>();
        const double frac_secs = j.at("frac_secs").get<double>();
        tag = time_tag(full_secs, frac_secs);
    } else if (has_key("full_secs")) {
        const int64_t full_secs = j.at("full_secs").get<int64_t>();
        tag = time_tag(full_secs);
    } else if (has_key("real_secs")) {
        const double real_secs = j.at("real_secs").get<double>();
        double full_part{};
        const double frac_part = std::modf(real_secs, &full_part);
        tag = time_tag(static_cast<int64_t>(full_part), frac_part);
    } else if (has_key("milliseconds")) {
        tag = time_tag(std::chrono::milliseconds(j.at("milliseconds").get<int64_t>()));
    } else if (has_key("microseconds")) {
        tag = time_tag(std::chrono::microseconds(j.at("microseconds").get<int64_t>()));
    } else if (has_key("nanoseconds")) {
        tag = time_tag(std::chrono::nanoseconds(j.at("nanoseconds").get<int64_t>()));
    } else {
        tag = time_tag();
    }
}