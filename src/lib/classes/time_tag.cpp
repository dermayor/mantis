#include <cmath>
#include <mantis/lib/classes/time_tag.h>

mantis::time_tag::time_tag(int64_t full_secs, double frac_secs) : full_seconds(full_secs), frac_secs(frac_secs) {
    if (this->frac_secs < 0.0 || this->frac_secs >= 1.0) {
        const double carry = std::floor(this->frac_secs);
        this->full_seconds += static_cast<int64_t>(carry);
        this->frac_secs -= carry;
    }

    // a tiny negative fraction (e.g. -1e-20) rounds to exactly 1.0 above
    if (this->frac_secs >= 1.0) {
        this->full_seconds += 1;
        this->frac_secs = 0.0;
    }
}

mantis::time_tag::time_tag(int64_t full_secs) : full_seconds(full_secs), frac_secs(0) {}

int64_t mantis::time_tag::get_full_secs() const { return this->full_seconds; }

double mantis::time_tag::get_frac_secs() const { return this->frac_secs; }

double mantis::time_tag::get_real_secs() const { return static_cast<double>(this->full_seconds) + this->frac_secs; }

// the constructor takes care of carrying the fractional part
mantis::time_tag mantis::time_tag::operator+(time_tag other) const {
    return {this->full_seconds + other.full_seconds, this->frac_secs + other.frac_secs};
}

mantis::time_tag mantis::time_tag::operator-(time_tag other) const {
    return {this->full_seconds - other.full_seconds, this->frac_secs - other.frac_secs};
}

mantis::time_tag& mantis::time_tag::operator+=(time_tag other) {
    *this = *this + other;
    return *this;
}

mantis::time_tag& mantis::time_tag::operator-=(time_tag other) {
    *this = *this - other;
    return *this;
}
