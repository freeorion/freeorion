#include "Meter.h"

#include "../util/Serialize.h"

#include <algorithm>
#include <array>

#if !__has_include(<charconv>)
#include <cstdio>
#endif

namespace {
    // rounding checks
    constexpr Meter r1{65000.001f};
    constexpr Meter r2 = []() {
        Meter r2r = r1;
        r2r.AddToCurrent(-1.0f);
        return r2r;
    }();
    static_assert(r2.Current() == 64999.001f);
    constexpr Meter r3 = []() {
        Meter r3r = r2;
        r3r.AddToCurrent(-0.01f);
        return r3r;
    }();
    static_assert(r3.Current() == 64998.991f);
    constexpr Meter r4 = []() {
        Meter r4r = r3;
        r4r.AddToCurrent(40.009f);
        return r4r;
    }();
    static_assert(r4.Current() == 65039.0f);

    constexpr Meter q1{2.01f};
    constexpr Meter q2 = []() {
        Meter q2r = q1;
        q2r.AddToCurrent(-1.0f);
        return q2r;
    }();
    static_assert(q2.Current() == 1.01f);
    constexpr Meter q3 = []() {
        Meter q3r = q2;
        q3r.AddToCurrent(-1.0f);
        return q3r;
    }();
    static_assert(q3.Current() == 0.01f);
}

std::array<std::string::value_type, 64> Meter::Dump(uint8_t ntabs) const noexcept(dump_noexcept) {
    std::array<std::string::value_type, 64> buffer{"Cur: "}; // rest should be nulls
#if defined(__cpp_lib_to_chars)
    auto ToChars4Dump = [buf_end{buffer.data() + buffer.size()}](char* buf_start, float num)
        noexcept(have_noexcept_to_from_chars) -> char *
    {
        const int precision = num < 10 ? 2 : 1;
        return std::to_chars(buf_start, buf_end, num, std::chars_format::fixed, precision).ptr;
    };
#else
    auto ToChars4Dump = [buf_end{buffer.data() + buffer.size()}](char* buf_start, float num) -> char * {
        const auto count = snprintf(buf_start, 10, num < 10 ? "%1.2f" : "%5.1f", num);
        return buf_start + std::max(0, count);
    };
#endif
    auto result_ptr = ToChars4Dump(buffer.data() + 5, FromInt(cur));
    // due to decimal precision of at most 2, the biggest result of to_chars
    // should be like "-65535.99" or 9 chars per number, if constrained by
    // LARGE_VALUE, but Meter can be initialized with larger values, so
    // a full 64-char array is used as the buffer and returned.
    static constexpr std::string_view init_label = " Init: ";
    std::copy_n(init_label.data(), init_label.size(), result_ptr); // assuming noexcept since result_ptr should point into buffer and init_label is constexpr
    result_ptr += init_label.size();
    ToChars4Dump(result_ptr, FromInt(init));

    return buffer;
}

void Meter::ClampCurrentToRange(float min, float max) // no noexcept because using std::max and std::min in header cause symbol definintion problems on Windows
{ cur = std::max(std::min(cur, FromFloat(max)), FromFloat(min)); }

namespace {
    template <typename T>
    consteval T Pow(T base, T exp) {
        T retval = 1;
        while (exp--)
            retval *= base;
        return retval;
    }
}

Meter::ToCharsArrayT Meter::ToChars() const noexcept(have_noexcept_to_from_chars) {
    static constexpr auto max_val = std::numeric_limits<int>::max();
    static_assert(max_val < Pow(10LL, 10LL)); // ensure serialized form of int can fit in 11 digits
    static_assert(max_val > Pow(10, 9));
    static constexpr auto digits_one_int = 1 + 10;
    static constexpr auto digits_meter = 2*digits_one_int + 1 + 1; // two numbers, one space, one padding to be safe
    static_assert(std::size(ToCharsArrayT()) == digits_meter);

    ToCharsArrayT buffer{};
    ToChars(buffer.data(), buffer.data() + buffer.size());
    return buffer;
}

namespace {
    constexpr bool tcnx = noexcept(Meter{}.ToChars());

#if defined(__cpp_lib_to_chars) && defined(__cpp_lib_constexpr_charconv)
    constexpr
#endif
    int MeterToCharsTC(int cur, int init, char* const buffer, char* const buffer_end) noexcept(tcnx) {
        const auto result = std::to_chars(buffer, buffer_end, cur);
        if (result.ec != std::errc{})
            return 0;
        auto result_ptr = result.ptr;
        if (result_ptr != buffer_end)
            *result_ptr++ = ' ';
        const auto result2 = std::to_chars(result_ptr, buffer_end, init);
        if (result2.ec != std::errc{})
            return result_ptr - buffer;
        return buffer, result2.ptr - buffer;
    }

#if defined(__cpp_lib_to_chars) && defined(__cpp_lib_constexpr_charconv)
    static_assert([]() {
                    std::array<char, 1> buffer{};
                    const auto buf_end = buffer.data() + buffer.size();
                    auto result = std::to_chars(buffer.data(), buf_end, 1);
                    return result.ec == std::errc{} &&
                        result.ptr == buf_end &&
                        buffer.front() == '1';
                  }());
    static_assert([]() {
                    std::array<char, 1> buffer{};
                    auto result = std::to_chars(buffer.data(), buffer.data(), 1);
                    return result.ec == std::errc::value_too_large &&
                        result.ptr == buffer.data();
                  }());
    static_assert([]() {
                    std::array<char, 1> buffer{};
                    const auto buf_end = buffer.data() + buffer.size();
                    auto result = std::to_chars(buffer.data(), buf_end, 99999);
                    return result.ec == std::errc::value_too_large &&
                        result.ptr == buf_end;
                  }());
    static_assert([]() {
                    std::array<char, 20> buffer{};
                    auto written = MeterToCharsTC(4, 10001, buffer.data(), buffer.data() + buffer.size());
                    return written == 7 &&
                        std::string_view{buffer.data()} == "4 10001";
                  }());
    static_assert([]() {
                    std::array<char, 2> buffer{};
                    auto written = MeterToCharsTC(12, 10001, buffer.data(), buffer.data() + buffer.size());
                    return written == 2 && buffer[0] == '1' && buffer[1] == '2';
                  }());
    static_assert([]() {
                    std::array<char, 2> buffer{};
                    auto written = MeterToCharsTC(4, 10001, buffer.data(), buffer.data() + buffer.size());
                    return written == 2 && buffer[0] == '4' && buffer[1] == ' ';
                  }());
    static_assert([]() {
                    std::array<char, 5> buffer{};
                    auto written = MeterToCharsTC(4, 10001, buffer.data(), buffer.data() + buffer.size());
                    return written == 2 && buffer[0] == '4' && buffer[1] == ' ';
                  }());
#endif

    [[maybe_unused]] int MeterToCharsManual(int cur, int init, char* buffer, char* const buffer_end) {
        std::size_t buffer_sz = static_cast<std::size_t>(std::distance(buffer, buffer_end));

        const auto str = std::to_string(cur);
        const auto str_sz = str.size();
        if (str_sz > buffer_sz)
            return 0; // not enough space for first number

        std::copy_n(str.begin(), str_sz, buffer);
        std::advance(buffer, str_sz);
        buffer_sz -= str_sz;

        if (buffer_sz < 1)
            return str_sz; // not enough space for a space character
        *buffer++ = ' ';
        buffer_sz -= 1u;

        const auto str2 = std::to_string(init);
        const auto str2_sz = str2.size();
        if (str2_sz > buffer_sz)
            return str_sz + 1u; // not enough space for second number

        std::copy_n(str2.begin(), str2_sz, buffer);
        return str_sz + 1u + str2_sz;
    }
}

int Meter::ToChars(char* buffer, char* const buffer_end) const noexcept(have_noexcept_to_from_chars) {
#if defined(__cpp_lib_to_chars)
    return MeterToCharsTC(cur, init, buffer, buffer_end);
#else
    return MeterToCharsManual(cur, init, buffer, buffer_end);
#endif
}

int Meter::SetFromChars(std::string_view chars) noexcept(have_noexcept_to_from_chars) {
#if defined(__cpp_lib_to_chars)
    if (chars.data() == nullptr || chars.empty())
        return 0; // ??
    const auto buffer_end = chars.data() + chars.size();
    auto result1 = std::from_chars(chars.data(), buffer_end, cur);
    if (result1.ec != std::errc())
        return 0; // couldn't parse first number

    if (result1.ptr == buffer_end)
        return chars.size(); // used up whole input buffer
    if (*result1.ptr != ' ')
        return chars.size(); // not expected separator ' '

    ++result1.ptr; // for ' ' separator
    if (result1.ptr == buffer_end)
        return chars.size(); // used up whole input buffer

    const auto result2 = std::from_chars(result1.ptr, buffer_end, init);
    if (result2.ec != std::errc())
        return result1.ptr - chars.data(); // couldn't parse second number

    return result2.ptr - chars.data();

    static_assert(noexcept(result1.ptr - chars.data()));
#else
    const std::string null_terminated_chars{chars};
    int chars_consumed = 0;
    std::sscanf(null_terminated_chars.data(), "%d %d%n", std::addressof(cur), std::addressof(init), std::addressof(chars_consumed));
    return chars_consumed;
#endif

    static_assert(DEFAULT_INT == FromFloat(DEFAULT_VALUE));
    static_assert(LARGE_INT == FromFloat(LARGE_VALUE));
}

template <>
void Meter::serialize(boost::archive::xml_iarchive& ar, const unsigned int version)
{
    using namespace boost::serialization;
    using Archive_t = typename std::remove_reference_t<decltype(ar)>;
    static_assert(Archive_t::is_loading::value);
    if (version < 2) {
        float c = 0.0f, i = 0.0f;
        ar  & make_nvp("c", c)
            & make_nvp("i", i);
        cur = FromFloat(c);
        init = FromFloat(i);

    } else {
        std::string buffer;
        ar >> make_nvp("m", buffer);
        SetFromChars(buffer);
    }
}

template <>
void Meter::serialize(boost::archive::xml_oarchive& ar, const unsigned int version)
{
    using namespace boost::serialization;
    using Archive_t = typename std::remove_reference_t<decltype(ar)>;
    static_assert(Archive_t::is_saving::value);
    std::string s{ToChars().data()};
    ar << make_nvp("m", s);
}
