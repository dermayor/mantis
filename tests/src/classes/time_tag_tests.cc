#include "mantis/lib/classes/time_tag.h"

#include <chrono>  // NOLINT(llvm-include-order)
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <stdexcept>


// ============================================================================
// Default Constructor
// ============================================================================

TEST(TimeTagTest, DefaultConstructorUninitialized) {
    // Default constructor is = default; members are left uninitialized.
    // We verify the constructor doesn't throw and doesn't crash, but don't
    // read the values since they're indeterminate and the compiler would warn.
    // NOLINTNEXTLINE(misc-const-correctness)
    mantis::time_tag tag;
    // Verify it doesn't throw on construction
    EXPECT_NO_THROW((void) std::addressof(tag));
}

// ============================================================================
// time_tag(int64_t, double) — valid inputs
// ============================================================================

TEST(TimeTagTwoArgConstructor, ValidPositive) {
    const mantis::time_tag tag(5, 0.5);
    EXPECT_EQ(tag.get_full_secs(), 5);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.5);
    EXPECT_DOUBLE_EQ(tag.get_real_secs(), 5.5);
}

TEST(TimeTagTwoArgConstructor, ValidNegative) {
    const mantis::time_tag tag(-5, -0.5);
    EXPECT_EQ(tag.get_full_secs(), -5);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), -0.5);
    EXPECT_DOUBLE_EQ(tag.get_real_secs(), -5.5);
}

TEST(TimeTagTwoArgConstructor, ZeroFullPositiveFrac) {
    const mantis::time_tag tag(0, 0.123456);
    EXPECT_EQ(tag.get_full_secs(), 0);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.123456);
    EXPECT_DOUBLE_EQ(tag.get_real_secs(), 0.123456);
}

TEST(TimeTagTwoArgConstructor, ZeroFullZeroFrac) {
    const mantis::time_tag tag(0, 0.0);
    EXPECT_EQ(tag.get_full_secs(), 0);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
    EXPECT_DOUBLE_EQ(tag.get_real_secs(), 0.0);
}

TEST(TimeTagTwoArgConstructor, SmallFractional) {
    const mantis::time_tag tag(100, 1e-12);
    EXPECT_EQ(tag.get_full_secs(), 100);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 1e-12);
}

TEST(TimeTagTwoArgConstructor, LargeFullSeconds) {
    const mantis::time_tag tag(INT64_MAX, 0.0);
    EXPECT_EQ(tag.get_full_secs(), INT64_MAX);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
}

TEST(TimeTagTwoArgConstructor, FractionCloseToBoundary) {
    // Just below 1.0
    const mantis::time_tag tag(1, 0.999999999);
    EXPECT_EQ(tag.get_full_secs(), 1);
    EXPECT_LT(tag.get_frac_secs(), 1.0);

    // Just above -1.0 (negative full + positive frac: silently negated for consistency)
    const mantis::time_tag tag2(-1, 0.999999999);
    EXPECT_EQ(tag2.get_full_secs(), -1);
    EXPECT_LT(tag2.get_frac_secs(), 0.0);  // positive frac was negated
}

// ============================================================================
// time_tag(int64_t, double) — NaN/Inf rejection
// ============================================================================

TEST(TimeTagTwoArgConstructor, NaNFractionThrows) {
    EXPECT_THROW(mantis::time_tag(5, std::nan("")), std::invalid_argument);
    EXPECT_THROW(mantis::time_tag(-5, std::nan("")), std::invalid_argument);
}

TEST(TimeTagTwoArgConstructor, InfinityFractionThrows) {
    EXPECT_THROW(mantis::time_tag(5, std::numeric_limits<double>::infinity()),
                 std::invalid_argument);
    EXPECT_THROW(mantis::time_tag(5, -std::numeric_limits<double>::infinity()),
                 std::invalid_argument);
}

// ============================================================================
// time_tag(int64_t, double) — frac out of range
// ============================================================================

TEST(TimeTagTwoArgConstructor, FractionEqualToOneThrows) {
    EXPECT_THROW(mantis::time_tag(5, 1.0), std::invalid_argument);
}

TEST(TimeTagTwoArgConstructor, FractionLessThanNegativeOneThrows) {
    EXPECT_THROW(mantis::time_tag(5, -1.0), std::invalid_argument);
}

TEST(TimeTagTwoArgConstructor, FractionGreaterThanOneThrows) {
    EXPECT_THROW(mantis::time_tag(5, 2.0), std::invalid_argument);
}

TEST(TimeTagTwoArgConstructor, FractionLessThanNegativeTwoThrows) {
    EXPECT_THROW(mantis::time_tag(5, -2.0), std::invalid_argument);
}

// ============================================================================
// time_tag(int64_t, double) — sign mismatch handling
// ============================================================================

TEST(TimeTagTwoArgConstructor, PositiveFullNegativeFracThrows) {
    // full > 0 but frac < 0: throws std::invalid_argument
    EXPECT_THROW(mantis::time_tag(5, -0.5), std::invalid_argument);
}

TEST(TimeTagTwoArgConstructor, NegativeFullPositiveFracSilentlyNegates) {
    // full < 0 but frac > 0: silently negates frac to make signs consistent
    const mantis::time_tag tag(-5, 0.5);
    EXPECT_EQ(tag.get_full_secs(), -5);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), -0.5);
    EXPECT_DOUBLE_EQ(tag.get_real_secs(), -5.5);
}

TEST(TimeTagTwoArgConstructor, NegativeFullPositiveFracSmall) {
    const mantis::time_tag tag(-10, 0.01);
    EXPECT_EQ(tag.get_full_secs(), -10);
    EXPECT_LT(tag.get_frac_secs(), 0.0);
}

// ============================================================================
// time_tag(int64_t) — single-argument constructor
// ============================================================================

TEST(TimeTagSingleArgConstructor, PositiveFull) {
    const mantis::time_tag tag(42);
    EXPECT_EQ(tag.get_full_secs(), 42);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
    EXPECT_DOUBLE_EQ(tag.get_real_secs(), 42.0);
}

TEST(TimeTagSingleArgConstructor, NegativeFull) {
    const mantis::time_tag tag(-42);
    EXPECT_EQ(tag.get_full_secs(), -42);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
    EXPECT_DOUBLE_EQ(tag.get_real_secs(), -42.0);
}

TEST(TimeTagSingleArgConstructor, Zero) {
    const mantis::time_tag tag(0);
    EXPECT_EQ(tag.get_full_secs(), 0);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
}

// ============================================================================
// Template constructor: std::chrono durations
// ============================================================================

TEST(TimeTagDurationConstructor, Seconds) {
    const mantis::time_tag tag(std::chrono::seconds(10));
    EXPECT_EQ(tag.get_full_secs(), 10);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
    EXPECT_DOUBLE_EQ(tag.get_real_secs(), 10.0);
}

TEST(TimeTagDurationConstructor, Milliseconds) {
    const mantis::time_tag tag(std::chrono::milliseconds(1500));
    EXPECT_EQ(tag.get_full_secs(), 1);
    // 500ms = 0.5 seconds
    EXPECT_NEAR(tag.get_frac_secs(), 0.5, 1e-10);
}

TEST(TimeTagDurationConstructor, Microseconds) {
    const mantis::time_tag tag(std::chrono::microseconds(1234567));
    EXPECT_EQ(tag.get_full_secs(), 1);
    // 234567 us = 0.234567 s
    EXPECT_NEAR(tag.get_frac_secs(), 0.234567, 1e-6);
}

TEST(TimeTagDurationConstructor, Nanoseconds) {
    const mantis::time_tag tag(std::chrono::nanoseconds(500000000));  // 500ms
    EXPECT_EQ(tag.get_full_secs(), 0);
    EXPECT_NEAR(tag.get_frac_secs(), 0.5, 1e-9);
}

TEST(TimeTagDurationConstructor, ZeroDuration) {
    const mantis::time_tag tag(std::chrono::seconds(0));
    EXPECT_EQ(tag.get_full_secs(), 0);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
}

TEST(TimeTagDurationConstructor, NegativeDurationAbs) {
    // Duration constructor takes abs(full_secs), so negative durations
    // become positive time_tag (full_secs is always non-negative).
    // frac_secs comes from remainder of negative duration, which is negative.
    const mantis::time_tag tag(std::chrono::milliseconds(-1500));
    EXPECT_EQ(tag.get_full_secs(), 1);
    EXPECT_NEAR(tag.get_frac_secs(), -0.5, 1e-10);
}

TEST(TimeTagDurationConstructor, MixedUnits) {
    auto duration = std::chrono::hours(2) + std::chrono::minutes(30) + std::chrono::seconds(15);
    const mantis::time_tag tag(duration);
    EXPECT_EQ(tag.get_full_secs(), 9015);  // 2*3600 + 30*60 + 15
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
}

TEST(TimeTagDurationConstructor, FractionalFromMixedUnits) {
    auto duration = std::chrono::milliseconds(100) + std::chrono::microseconds(250);
    const mantis::time_tag tag(duration);
    // 100250 us = 0.100250 s
    EXPECT_EQ(tag.get_full_secs(), 0);
    EXPECT_NEAR(tag.get_frac_secs(), 0.100250, 1e-9);
}

// ============================================================================
// Getter: get_full_secs()
// ============================================================================

TEST(TimeTagGetters, FullSeconds) {
    const mantis::time_tag tag(12345, 0.75);
    EXPECT_EQ(tag.get_full_secs(), 12345);

    const mantis::time_tag tag2(-12345, -0.75);
    EXPECT_EQ(tag2.get_full_secs(), -12345);

    const mantis::time_tag tag3(0, 0.0);
    EXPECT_EQ(tag3.get_full_secs(), 0);
}

// ============================================================================
// Getter: get_frac_secs()
// ============================================================================

TEST(TimeTagGetters, FractionSeconds) {
    const mantis::time_tag tag(100, 0.123);
    EXPECT_NEAR(tag.get_frac_secs(), 0.123, 1e-15);

    // Negative full + negative frac is the valid negative representation
    const mantis::time_tag tag2(-100, -0.456);
    EXPECT_NEAR(tag2.get_frac_secs(), -0.456, 1e-15);
}

// ============================================================================
// Getter: get_real_secs()
// ============================================================================

TEST(TimeTagGetters, RealSeconds) {
    const mantis::time_tag tag(100, 0.5);
    EXPECT_DOUBLE_EQ(tag.get_real_secs(), 100.5);

    const mantis::time_tag tag2(-100, -0.5);
    EXPECT_DOUBLE_EQ(tag2.get_real_secs(), -100.5);

    const mantis::time_tag tag3(100, 0.0);
    EXPECT_DOUBLE_EQ(tag3.get_real_secs(), 100.0);

    // Check precision loss (documented in the header)
    const double real = tag.get_real_secs();
    // Converting back should lose sub-double precision of the internal split
    EXPECT_EQ(static_cast<int64_t>(std::floor(real)), 100);
}

// ============================================================================
// normalize() — static method
// ============================================================================

TEST(TimeTagNormalize, OverflowFraction) {
    // frac > 1.0: carry over to full
    auto result = mantis::time_tag::normalize(10, 1.5);
    EXPECT_EQ(result.get_full_secs(), 11);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.5);
}

TEST(TimeTagNormalize, UnderflowFraction) {
    // frac < -1.0: truncation carry toward zero (-1), then opposite-sign
    // correction (full=9>0, frac=-0.5<0) shifts one more: 10 - 1.5 = 8.5
    auto result = mantis::time_tag::normalize(10, -1.5);
    EXPECT_EQ(result.get_full_secs(), 8);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.5);
}

TEST(TimeTagNormalize, LargeOverflow) {
    auto result = mantis::time_tag::normalize(10, 5.9);
    EXPECT_EQ(result.get_full_secs(), 15);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.9);
}

TEST(TimeTagNormalize, LargeUnderflow) {
    // 10 - 5.9 = 4.1; truncation + opposite-sign correction
    auto result = mantis::time_tag::normalize(10, -5.9);
    EXPECT_EQ(result.get_full_secs(), 4);
    EXPECT_NEAR(result.get_frac_secs(), 0.1, 1e-9);
}

TEST(TimeTagNormalize, FractionAlreadyInRange) {
    auto result = mantis::time_tag::normalize(10, 0.5);
    EXPECT_EQ(result.get_full_secs(), 10);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.5);
}

TEST(TimeTagNormalize, ZeroFraction) {
    auto result = mantis::time_tag::normalize(10, 0.0);
    EXPECT_EQ(result.get_full_secs(), 10);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

TEST(TimeTagNormalize, NaNThrows) {
    EXPECT_THROW(mantis::time_tag::normalize(10, std::nan("")), std::invalid_argument);
}

TEST(TimeTagNormalize, InfinityThrows) {
    EXPECT_THROW(mantis::time_tag::normalize(10, std::numeric_limits<double>::infinity()),
                 std::invalid_argument);
}

TEST(TimeTagNormalize, PositiveFullNegativeFracCorrection) {
    // After normalization carry, if full > 0 and frac < 0, move 1 from full to frac
    auto result = mantis::time_tag::normalize(10, -0.3);
    // normalize: carry = static_cast<int64_t>(-0.3) = 0
    // full stays 10, frac stays -0.3
    // Then correction: full > 0 && frac < 0 → full -= 1, frac += 1.0
    // Result: full=9, frac=0.7
    EXPECT_EQ(result.get_full_secs(), 9);
    EXPECT_NEAR(result.get_frac_secs(), 0.7, 1e-15);
}

TEST(TimeTagNormalize, NegativeFullPositiveFracCorrection) {
    // After normalization carry, if full < 0 and frac > 0, move 1 from frac to full
    auto result = mantis::time_tag::normalize(-10, 0.3);
    // normalize: carry = static_cast<int64_t>(0.3) = 0
    // full stays -10, frac stays 0.3
    // Then correction: full < 0 && frac > 0 → full += 1, frac -= 1.0
    // Result: full=-9, frac=-0.7
    EXPECT_EQ(result.get_full_secs(), -9);
    EXPECT_NEAR(result.get_frac_secs(), -0.7, 1e-15);
}

TEST(TimeTagNormalize, FractionExactlyMinusOne) {
    // frac = -1.0: carry = -1, full becomes 9, frac becomes 0
    auto result = mantis::time_tag::normalize(10, -1.0);
    EXPECT_EQ(result.get_full_secs(), 9);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

TEST(TimeTagNormalize, FractionExactlyOne) {
    // frac = 1.0: carry = 1, full becomes 11, frac becomes 0
    auto result = mantis::time_tag::normalize(10, 1.0);
    EXPECT_EQ(result.get_full_secs(), 11);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

// ============================================================================
// String conversion operator (requires TZ=UTC for deterministic results)
// ============================================================================

TEST(TimeTagStringConversion, BasicFormat) {
    // Set timezone for deterministic results
    setenv("TZ", "UTC", 1);
    tzset();

    // 01-01-2000 00:00:00 UTC is epoch + 946684800 seconds
    // Actually let's use the Unix epoch: 01-01-1970 00:00:00 UTC
    const mantis::time_tag tag(0, 0.0);
    auto s = static_cast<std::string>(tag);
    EXPECT_EQ(s, "01-01-1970__00-00-00.000000");
}

TEST(TimeTagStringConversion, WithFractionalSeconds) {
    setenv("TZ", "UTC", 1);
    tzset();

    // 100 seconds + 0.5 seconds from epoch
    const mantis::time_tag tag(100, 0.5);
    auto s = static_cast<std::string>(tag);
    // Should be 01-01-1970__00-01-40.500000
    EXPECT_EQ(s, "01-01-1970__00-01-40.500000");
}

TEST(TimeTagStringConversion, RoundingOverflow) {
    setenv("TZ", "UTC", 1);
    tzset();

    // frac = 0.9999996 rounds to 1000000 microseconds → overflow → increment seconds
    const mantis::time_tag tag(0, 0.9999996);
    auto s = static_cast<std::string>(tag);
    // Should become 00:00:01.000000
    EXPECT_EQ(s, "01-01-1970__00-00-01.000000");
}

TEST(TimeTagStringConversion, FullDate) {
    setenv("TZ", "UTC", 1);
    tzset();

    // 15 March 2024, 14:30:45 UTC = 1710513045 seconds since epoch
    const mantis::time_tag tag(1710513045, 0.123456);
    auto s = static_cast<std::string>(tag);
    EXPECT_EQ(s, "15-03-2024__14-30-45.123456");
}

// ============================================================================
// Comparison operators (<=>, <, >, ==)
// ============================================================================

TEST(TimeTagComparison, EqualTimeTags) {
    const mantis::time_tag tag1(100, 0.5);
    const mantis::time_tag tag2(100, 0.5);
    EXPECT_EQ(tag1, tag2);
    EXPECT_FALSE(tag1 != tag2);
    EXPECT_TRUE(tag1 == tag2);
}

TEST(TimeTagComparison, DifferentFullSecs) {
    const mantis::time_tag tag1(100, 0.5);
    const mantis::time_tag tag2(101, 0.5);
    EXPECT_LT(tag1, tag2);
    EXPECT_GT(tag2, tag1);
    EXPECT_FALSE(tag1 > tag2);
    EXPECT_FALSE(tag2 < tag1);
}

TEST(TimeTagComparison, SameFullDifferentFrac) {
    const mantis::time_tag tag1(100, 0.3);
    const mantis::time_tag tag2(100, 0.7);
    EXPECT_LT(tag1, tag2);
    EXPECT_GT(tag2, tag1);
}

TEST(TimeTagComparison, NegativeVsPositive) {
    const mantis::time_tag tag1(-100, -0.5);
    const mantis::time_tag tag2(100, 0.5);
    EXPECT_LT(tag1, tag2);
    EXPECT_GT(tag2, tag1);
}

TEST(TimeTagComparison, NegativeVsNegative) {
    const mantis::time_tag tag1(-100, -0.7);
    const mantis::time_tag tag2(-100, -0.3);
    EXPECT_LT(tag1, tag2);  // -0.7 < -0.3
    EXPECT_GT(tag2, tag1);
}

TEST(TimeTagComparison, ZeroVsZero) {
    const mantis::time_tag tag1(0, 0.0);
    const mantis::time_tag tag2(0, 0.0);
    EXPECT_EQ(tag1, tag2);
    EXPECT_FALSE(tag1 < tag2);
    EXPECT_FALSE(tag1 > tag2);
}

TEST(TimeTagComparison, PartialOrdering) {
    const mantis::time_tag tag1(100, 0.5);
    const mantis::time_tag tag2(100, 0.5);
    const mantis::time_tag tag3(101, 0.5);

    // <=> returns std::partial_ordering — verify via regular comparison operators
    EXPECT_EQ(tag1, tag2);
    EXPECT_FALSE(tag1 < tag2);
    EXPECT_FALSE(tag2 < tag1);

    EXPECT_LT(tag1, tag3);
    EXPECT_FALSE(tag3 < tag1);
}

// ============================================================================
// Addition operator (+)
// ============================================================================

TEST(TimeTagArithmetic, SimpleAddition) {
    const mantis::time_tag tag1(100, 0.3);
    const mantis::time_tag tag2(50, 0.4);
    auto result = tag1 + tag2;
    EXPECT_EQ(result.get_full_secs(), 150);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.7);
}

TEST(TimeTagArithmetic, AdditionNormalizeOverflow) {
    const mantis::time_tag tag1(100, 0.6);
    const mantis::time_tag tag2(50, 0.5);
    auto result = tag1 + tag2;
    // 100+50=150, 0.6+0.5=1.1 → normalize → 151, 0.1
    EXPECT_EQ(result.get_full_secs(), 151);
    EXPECT_NEAR(result.get_frac_secs(), 0.1, 1e-15);
}

TEST(TimeTagArithmetic, AdditionNegative) {
    const mantis::time_tag tag1(-100, -0.3);
    const mantis::time_tag tag2(-50, -0.4);
    auto result = tag1 + tag2;
    EXPECT_EQ(result.get_full_secs(), -150);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), -0.7);
}

TEST(TimeTagArithmetic, AdditionSignCorrect) {
    // Negative full + negative frac is valid
    const mantis::time_tag tag1(-100, -0.3);
    const mantis::time_tag tag2(50, 0.4);
    auto result = tag1 + tag2;
    // -100+50=-50, -0.3+0.4=0.1 → opposite-sign correction (full=-50<0, frac=0.1>0):
    // full = -50+1 = -49, frac = 0.1-1.0 = -0.9 → no, check normalization
    // Actually: -50 + 0.1 → full=-50, frac=0.1 → opposite sign → full=-49, frac=-0.9
    EXPECT_EQ(result.get_full_secs(), -49);
    EXPECT_NEAR(result.get_frac_secs(), -0.9, 1e-15);
}

// ============================================================================
// Subtraction operator (-)
// ============================================================================

TEST(TimeTagArithmetic, SimpleSubtraction) {
    const mantis::time_tag tag1(100, 0.6);
    const mantis::time_tag tag2(50, 0.3);
    auto result = tag1 - tag2;
    EXPECT_EQ(result.get_full_secs(), 50);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.3);
}

TEST(TimeTagArithmetic, SubtractionNegativeResult) {
    const mantis::time_tag tag1(50, 0.3);
    const mantis::time_tag tag2(100, 0.6);
    auto result = tag1 - tag2;
    // 50-100=-50, 0.3-0.6=-0.3 → normalize(-50, -0.3) → opposite sign correction
    // normalize: carry = -0 → no carry, then full=-50, frac=-0.3, signs match
    EXPECT_EQ(result.get_full_secs(), -50);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), -0.3);
}

TEST(TimeTagArithmetic, SubtractionFractionUnderflow) {
    const mantis::time_tag tag1(100, 0.3);
    const mantis::time_tag tag2(50, 0.6);
    auto result = tag1 - tag2;
    // 100-50=50, 0.3-0.6=-0.3 → normalize(50, -0.3)
    // carry = static_cast<int64_t>(-0.3) = 0, full stays 50, frac stays -0.3
    // Then correction: full > 0 && frac < 0 → full -= 1, frac += 1.0 → 49, 0.7
    EXPECT_EQ(result.get_full_secs(), 49);
    EXPECT_NEAR(result.get_frac_secs(), 0.7, 1e-15);
}

// ============================================================================
// Multiplication operator (*)
// ============================================================================

TEST(TimeTagArithmetic, SimpleMultiplication) {
    const mantis::time_tag tag1(100, 0.0);
    const mantis::time_tag tag2(50, 0.0);
    auto result = tag1 * tag2;
    // full = 100*50 = 5000, frac = 0
    EXPECT_EQ(result.get_full_secs(), 5000);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

TEST(TimeTagArithmetic, MultiplicationWithFraction) {
    // (100.5) * (2.0) = 201.0
    const mantis::time_tag tag1(100, 0.5);
    const mantis::time_tag tag2(2, 0.0);
    auto result = tag1 * tag2;
    EXPECT_EQ(result.get_full_secs(), 201);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

TEST(TimeTagArithmetic, MultiplicationBothFraction) {
    // (100.5) * (2.5) = 251.25
    // frac_product = 100*0.5 + 2*0.5 + 0.5*0.5 = 50 + 1 + 0.25 = 51.25
    // full = 100*2 = 200
    // normalize(200, 51.25) → 251.25
    const mantis::time_tag tag1(100, 0.5);
    const mantis::time_tag tag2(2, 0.5);
    auto result = tag1 * tag2;
    EXPECT_EQ(result.get_full_secs(), 251);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.25);
}

TEST(TimeTagArithmetic, MultiplicationNegative) {
    // (-100.5) * (2) = -201.0 // NOSONAR(S125)
    const mantis::time_tag tag1(-100, -0.5);
    const mantis::time_tag tag2(2, 0.0);
    auto result = tag1 * tag2;
    EXPECT_EQ(result.get_full_secs(), -201);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

// ============================================================================
// Division operator (/)
// ============================================================================

TEST(TimeTagArithmetic, SimpleDivision) {
    const mantis::time_tag tag1(100, 0.0);
    const mantis::time_tag tag2(10, 0.0);
    auto result = tag1 / tag2;
    // 100.0 / 10.0 = 10.0
    EXPECT_EQ(result.get_full_secs(), 10);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

TEST(TimeTagArithmetic, DivisionWithFraction) {
    // 100.5 / 2.0 = 50.25
    const mantis::time_tag tag1(100, 0.5);
    const mantis::time_tag tag2(2, 0.0);
    auto result = tag1 / tag2;
    EXPECT_EQ(result.get_full_secs(), 50);
    EXPECT_NEAR(result.get_frac_secs(), 0.25, 1e-15);
}

TEST(TimeTagArithmetic, DivisionByZeroThrows) {
    const mantis::time_tag tag1(100, 0.0);
    const mantis::time_tag tag2(0, 0.0);
    EXPECT_THROW(tag1 / tag2, std::invalid_argument);
}

TEST(TimeTagArithmetic, DivisionSmallResult) {
    // 1.0 / 100.0 = 0.01
    const mantis::time_tag tag1(1, 0.0);
    const mantis::time_tag tag2(100, 0.0);
    auto result = tag1 / tag2;
    EXPECT_EQ(result.get_full_secs(), 0);
    EXPECT_NEAR(result.get_frac_secs(), 0.01, 1e-15);
}

// ============================================================================
// Compound assignment: +=
// ============================================================================

TEST(TimeTagCompound, PlusEquals) {
    mantis::time_tag tag1(100, 0.3);
    const mantis::time_tag tag2(50, 0.4);
    tag1 += tag2;
    EXPECT_EQ(tag1.get_full_secs(), 150);
    EXPECT_DOUBLE_EQ(tag1.get_frac_secs(), 0.7);
}

TEST(TimeTagCompound, PlusEqualsSelfAssignment) {
    mantis::time_tag tag1(100, 0.5);
    tag1 += tag1;
    // 100.5 + 100.5 = 201.0
    EXPECT_EQ(tag1.get_full_secs(), 201);
    EXPECT_DOUBLE_EQ(tag1.get_frac_secs(), 0.0);
}

TEST(TimeTagCompound, PlusEqualsReference) {
    mantis::time_tag tag1(100, 0.3);
    const mantis::time_tag tag2(50, 0.4);
    const auto& ref = tag1 += tag2;
    EXPECT_TRUE(&ref == &tag1);
}

// ============================================================================
// Compound assignment: -=
// ============================================================================

TEST(TimeTagCompound, MinusEquals) {
    mantis::time_tag tag1(100, 0.6);
    const mantis::time_tag tag2(50, 0.3);
    tag1 -= tag2;
    EXPECT_EQ(tag1.get_full_secs(), 50);
    EXPECT_DOUBLE_EQ(tag1.get_frac_secs(), 0.3);
}

TEST(TimeTagCompound, MinusEqualsSelfAssignment) {
    mantis::time_tag tag1(100, 0.5);
    tag1 -= tag1;
    EXPECT_EQ(tag1.get_full_secs(), 0);
    EXPECT_DOUBLE_EQ(tag1.get_frac_secs(), 0.0);
}

TEST(TimeTagCompound, MinusEqualsReference) {
    mantis::time_tag tag1(100, 0.3);
    const mantis::time_tag tag2(50, 0.4);
    const auto& ref = tag1 -= tag2;
    EXPECT_TRUE(&ref == &tag1);
}

// ============================================================================
// Compound assignment: *=
// ============================================================================

TEST(TimeTagCompound, TimesEquals) {
    mantis::time_tag tag1(100, 0.0);
    const mantis::time_tag tag2(2, 0.0);
    tag1 *= tag2;
    EXPECT_EQ(tag1.get_full_secs(), 200);
    EXPECT_DOUBLE_EQ(tag1.get_frac_secs(), 0.0);
}

TEST(TimeTagCompound, TimesEqualsReference) {
    mantis::time_tag tag1(100, 0.0);
    const mantis::time_tag tag2(2, 0.0);
    const auto& ref = tag1 *= tag2;
    EXPECT_TRUE(&ref == &tag1);
}

// ============================================================================
// Compound assignment: /=
// ============================================================================

TEST(TimeTagCompound, DivideEquals) {
    mantis::time_tag tag1(100, 0.0);
    const mantis::time_tag tag2(10, 0.0);
    tag1 /= tag2;
    EXPECT_EQ(tag1.get_full_secs(), 10);
    EXPECT_DOUBLE_EQ(tag1.get_frac_secs(), 0.0);
}

TEST(TimeTagCompound, DivideEqualsThrows) {
    mantis::time_tag tag1(100, 0.0);
    const mantis::time_tag tag2(0, 0.0);
    EXPECT_THROW(tag1 /= tag2, std::invalid_argument);
}

TEST(TimeTagCompound, DivideEqualsReference) {
    mantis::time_tag tag1(100, 0.0);
    const mantis::time_tag tag2(10, 0.0);
    const auto& ref = tag1 /= tag2;
    EXPECT_TRUE(&ref == &tag1);
}

// ============================================================================
// Duration-based operators: +
// ============================================================================

TEST(TimeTagDurationOps, PlusDurationSeconds) {
    const mantis::time_tag tag(100, 0.5);
    auto result = tag + std::chrono::seconds(50);
    EXPECT_EQ(result.get_full_secs(), 150);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.5);
}

TEST(TimeTagDurationOps, PlusDurationMilliseconds) {
    const mantis::time_tag tag(100, 0.5);
    auto result = tag + std::chrono::milliseconds(500);
    // 0.5 + 0.5 = 1.0 → normalize → 101, 0.0
    EXPECT_EQ(result.get_full_secs(), 101);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

// ============================================================================
// Duration-based operators: -
// ============================================================================

TEST(TimeTagDurationOps, MinusDurationSeconds) {
    const mantis::time_tag tag(100, 0.5);
    auto result = tag - std::chrono::seconds(50);
    EXPECT_EQ(result.get_full_secs(), 50);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.5);
}

// ============================================================================
// Duration-based operators: *
// ============================================================================

TEST(TimeTagDurationOps, TimesDuration) {
    const mantis::time_tag tag(100, 0.0);
    // Explicitly construct time_tag from duration, then multiply
    const mantis::time_tag dur_tag(std::chrono::seconds(2));
    const mantis::time_tag result = tag * dur_tag;
    // 100 * 2 = 200
    EXPECT_EQ(result.get_full_secs(), 200);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

// ============================================================================
// Duration-based operators: /
// ============================================================================

TEST(TimeTagDurationOps, DivideByDuration) {
    const mantis::time_tag tag(100, 0.0);
    // Explicitly construct time_tag from duration, then divide
    const mantis::time_tag dur_tag(std::chrono::seconds(10));
    const mantis::time_tag result = tag / dur_tag;
    // 100 / 10 = 10
    EXPECT_EQ(result.get_full_secs(), 10);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

// ============================================================================
// Duration-based compound assignment: +=
// ============================================================================

TEST(TimeTagDurationCompound, PlusEqualsDuration) {
    mantis::time_tag tag(100, 0.5);
    tag += std::chrono::seconds(50);
    EXPECT_EQ(tag.get_full_secs(), 150);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.5);
}

// ============================================================================
// Duration-based compound assignment: -=
// ============================================================================

TEST(TimeTagDurationCompound, MinusEqualsDuration) {
    mantis::time_tag tag(100, 0.5);
    tag -= std::chrono::seconds(50);
    EXPECT_EQ(tag.get_full_secs(), 50);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.5);
}

// ============================================================================
// Duration-based compound assignment: *=
// ============================================================================

TEST(TimeTagDurationCompound, TimesEqualsDuration) {
    mantis::time_tag tag(100, 0.0);
    tag *= std::chrono::seconds(2);
    EXPECT_EQ(tag.get_full_secs(), 200);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
}

// ============================================================================
// Duration-based compound assignment: /=
// ============================================================================

TEST(TimeTagDurationCompound, DivideEqualsDuration) {
    mantis::time_tag tag(100, 0.0);
    tag /= std::chrono::seconds(10);
    EXPECT_EQ(tag.get_full_secs(), 10);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
}

// ============================================================================
// Edge cases: boundary values and precision
// ============================================================================

TEST(TimeTagEdgeCases, MicrosecondPrecisionInString) {
    setenv("TZ", "UTC", 1);
    tzset();

    // 0.123456 → should produce exactly "0.123456"
    const mantis::time_tag tag(0, 0.123456);
    auto s = static_cast<std::string>(tag);
    EXPECT_EQ(s, "01-01-1970__00-00-00.123456");
}

TEST(TimeTagEdgeCases, VerySmallFraction) {
    const mantis::time_tag tag(0, 1e-15);
    EXPECT_EQ(tag.get_full_secs(), 0);
    EXPECT_NEAR(tag.get_frac_secs(), 1e-15, 1e-20);
    EXPECT_NEAR(tag.get_real_secs(), 1e-15, 1e-20);
}

TEST(TimeTagEdgeCases, ChainedOperations) {
    // (100 + 50) * 2 / 5 = 60
    mantis::time_tag tag(100, 0.0);
    tag += mantis::time_tag(50, 0.0);
    EXPECT_EQ(tag.get_full_secs(), 150);
    tag *= mantis::time_tag(2, 0.0);
    EXPECT_EQ(tag.get_full_secs(), 300);
    tag /= mantis::time_tag(5, 0.0);
    EXPECT_EQ(tag.get_full_secs(), 60);
}

TEST(TimeTagEdgeCases, IdentityAddition) {
    const mantis::time_tag tag(100, 0.5);
    const mantis::time_tag zero(0, 0.0);
    auto result = tag + zero;
    EXPECT_EQ(result.get_full_secs(), 100);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.5);
}

TEST(TimeTagEdgeCases, IdentityMultiplication) {
    const mantis::time_tag tag(100, 0.5);
    const mantis::time_tag one(1, 0.0);
    auto result = tag * one;
    // (100.5) * 1 = 100.5
    EXPECT_EQ(result.get_full_secs(), 100);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.5);
}

TEST(TimeTagEdgeCases, SelfSubtraction) {
    const mantis::time_tag tag(100, 0.5);
    auto result = tag - tag;  // NOSONAR(S1764)
    EXPECT_EQ(result.get_full_secs(), 0);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

TEST(TimeTagEdgeCases, ZeroDivisionProducesZero) {
    // 0 / 100 = 0
    const mantis::time_tag tag1(0, 0.0);
    const mantis::time_tag tag2(100, 0.0);
    auto result = tag1 / tag2;
    EXPECT_EQ(result.get_full_secs(), 0);
    EXPECT_DOUBLE_EQ(result.get_frac_secs(), 0.0);
}

// ============================================================================
// from_json() — JSON deserialization
// ============================================================================

TEST(TimeTagFromJson, EmptyObject) {
    const nlohmann::json j = R"({})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 0);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
}

TEST(TimeTagFromJson, FullSecsAndFracSecsPositive) {
    const nlohmann::json j = R"({"full_secs": 5, "frac_secs": 0.5})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 5);
    EXPECT_NEAR(tag.get_frac_secs(), 0.5, 1e-12);
}

TEST(TimeTagFromJson, FullSecsAndFracSecsNegative) {
    const nlohmann::json j = R"({"full_secs": -5, "frac_secs": -0.5})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), -5);
    EXPECT_NEAR(tag.get_frac_secs(), -0.5, 1e-12);
}

TEST(TimeTagFromJson, FullSecsOnly) {
    const nlohmann::json j = R"({"full_secs": 42})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 42);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
}

TEST(TimeTagFromJson, RealSecsPositive) {
    const nlohmann::json j = R"({"real_secs": 12.5})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 12);
    EXPECT_NEAR(tag.get_frac_secs(), 0.5, 1e-12);
}

TEST(TimeTagFromJson, RealSecsNegative) {
    const nlohmann::json j = R"({"real_secs": -12.5})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), -12);
    EXPECT_NEAR(tag.get_frac_secs(), -0.5, 1e-12);
}

TEST(TimeTagFromJson, Milliseconds) {
    const nlohmann::json j = R"({"milliseconds": 1500})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 1);
    EXPECT_NEAR(tag.get_frac_secs(), 0.5, 1e-12);
}

TEST(TimeTagFromJson, Microseconds) {
    const nlohmann::json j = R"({"microseconds": 1500000})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 1);
    EXPECT_NEAR(tag.get_frac_secs(), 0.5, 1e-12);
}

TEST(TimeTagFromJson, Nanoseconds) {
    const nlohmann::json j = R"({"nanoseconds": 1500000000})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 1);
    EXPECT_NEAR(tag.get_frac_secs(), 0.5, 1e-12);
}

TEST(TimeTagFromJson, NanosecondsTicketExample) {
    // 100 ns = 0.0000001 s
    const nlohmann::json j = R"({"nanoseconds": 100})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 0);
    EXPECT_NEAR(tag.get_frac_secs(), 1e-7, 1e-15);
}

TEST(TimeTagFromJson, NegativeMilliseconds) {
    // Chrono constructor takes abs(full_secs) and keeps the negative remainder:
    // -1500 ms → full_secs = 1, frac = -0.5 (same as
    // TimeTagDurationConstructor.NegativeDurationAbs)
    const nlohmann::json j = R"({"milliseconds": -1500})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 1);
    EXPECT_NEAR(tag.get_frac_secs(), -0.5, 1e-12);
}

TEST(TimeTagFromJson, ZeroNanoseconds) {
    const nlohmann::json j = R"({"nanoseconds": 0})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 0);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
}

TEST(TimeTagFromJson, NonObjectThrows) {
    const auto number = nlohmann::json(5);
    mantis::time_tag tag;
    EXPECT_THROW(mantis::from_json(number, tag), std::invalid_argument);

    const auto str = nlohmann::json("not an object");
    EXPECT_THROW(mantis::from_json(str, tag), std::invalid_argument);
}

TEST(TimeTagFromJson, UnknownKeysFallToDefault) {
    const nlohmann::json j = R"({"foo": 1})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 0);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
}

// Precedence: with multiple recognized keys present, the first matching
// branch in the documented order (full_secs+frac_secs > full_secs > real_secs
// > milliseconds > microseconds > nanoseconds) must win.

TEST(TimeTagFromJson, FullSecsAndFracSecsWinOverUnitKeys) {
    const nlohmann::json j =
        R"({"full_secs": 5, "frac_secs": 0.5, "milliseconds": 2500, "microseconds": 1500000, "nanoseconds": 3500000000})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 5);
    EXPECT_NEAR(tag.get_frac_secs(), 0.5, 1e-12);
}

TEST(TimeTagFromJson, FullSecsWinsOverUnitKeys) {
    const nlohmann::json j =
        R"({"full_secs": 5, "milliseconds": 2500, "microseconds": 1500000, "nanoseconds": 3500000000})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 5);
    EXPECT_DOUBLE_EQ(tag.get_frac_secs(), 0.0);
}

TEST(TimeTagFromJson, RealSecsWinsOverUnitKeys) {
    const nlohmann::json j =
        R"({"real_secs": 12.5, "milliseconds": 2500, "microseconds": 1500000, "nanoseconds": 3500000000})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 12);
    EXPECT_NEAR(tag.get_frac_secs(), 0.5, 1e-12);
}

TEST(TimeTagFromJson, MillisecondsWinsOverMicroAndNano) {
    const nlohmann::json j =
        R"({"milliseconds": 2500, "microseconds": 1500000, "nanoseconds": 3500000000})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 2);
    EXPECT_NEAR(tag.get_frac_secs(), 0.5, 1e-12);
}

TEST(TimeTagFromJson, MicrosecondsWinsOverNanoseconds) {
    const nlohmann::json j = R"({"microseconds": 1500000, "nanoseconds": 3500000000})"_json;
    mantis::time_tag tag;
    mantis::from_json(j, tag);
    EXPECT_EQ(tag.get_full_secs(), 1);
    EXPECT_NEAR(tag.get_frac_secs(), 0.5, 1e-12);
}
