#pragma once

template<is_chrono_duration TChrono>
mantis::time_tag::time_tag(TChrono rep) {
    auto full_secs = std::chrono::duration_cast<std::chrono::seconds>(rep).count();
    auto frac_nano = std::chrono::duration_cast<std::chrono::nanoseconds>(
                         rep - std::chrono::seconds(full_secs))
                         .count();
    this->_integer_seconds = std::abs(full_secs);
    this->_frac_seconds = static_cast<double>(frac_nano) * NANO;
}

template<is_chrono_duration TChrono>
mantis::time_tag mantis::time_tag::operator+(TChrono rep) const {
    time_tag tag(rep);
    return *this + tag;
}

template<is_chrono_duration TChrono>
mantis::time_tag mantis::time_tag::operator-(TChrono rep) const {
    time_tag tag(rep);
    return *this - tag;
}

template<is_chrono_duration TChrono>
mantis::time_tag mantis::time_tag::operator*(TChrono rep) const {
    time_tag tag(rep);
    return *this * tag;
}

template<is_chrono_duration TChrono>
mantis::time_tag mantis::time_tag::operator/(TChrono rep) const {
    time_tag tag(rep);
    return *this / tag;
}

template<is_chrono_duration TChrono>
mantis::time_tag& mantis::time_tag::operator+=(TChrono rep) {
    time_tag tag(rep);

    *this += tag;
    return *this;
}

template<is_chrono_duration TChrono>
mantis::time_tag& mantis::time_tag::operator-=(TChrono rep) {
    time_tag tag(rep);

    *this -= tag;
    return *this;
}


template<is_chrono_duration TChrono>
mantis::time_tag& mantis::time_tag::operator/=(TChrono rep) {
    time_tag tag(rep);

    *this /= tag;
    return *this;
}


template<is_chrono_duration TChrono>
mantis::time_tag& mantis::time_tag::operator*=(TChrono rep) {
    time_tag tag(rep);

    *this *= tag;
    return *this;
}