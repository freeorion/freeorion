#include <boost/test/unit_test.hpp>


#include <array>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "util/CheckSums.h"

BOOST_AUTO_TEST_SUITE(TestCheckSums);

namespace {
    constexpr std::array<std::pair<std::string_view, std::int64_t>, 7> test_data{{
        {"alpha", 1l},
        {"beta", 2l},
        {"gamma", 3l},
        {"delta", static_cast<int64_t>(CheckSums::CHECKSUM_MODULUS) + 1l},
        {"epsilon", static_cast<std::int64_t>(UINT_MAX) + 2l},
        {"zeta", static_cast<int64_t>(CheckSums::CHECKSUM_MODULUS) - 2l},
        {"eta", static_cast<std::int64_t>(UINT_MAX) - 1l}
    }};
}

BOOST_AUTO_TEST_CASE(MapCheckSums) {
    constexpr int test_checksum = 9938129;
    
    const std::map<std::string_view, std::int64_t, std::less<>> less_map{test_data.begin(), test_data.end()};
    const std::map<std::string_view, std::int64_t, std::greater<>> greater_map{test_data.begin(), test_data.end()};
    const std::unordered_map<std::string_view, std::int64_t> unordered_map{test_data.begin(), test_data.end()};
    BOOST_CHECK_EQUAL(test_checksum, CheckSums::GetCheckSum(less_map));
    BOOST_CHECK_EQUAL(test_checksum, CheckSums::GetCheckSum(greater_map));
    BOOST_CHECK_EQUAL(test_checksum, CheckSums::GetCheckSum(unordered_map));
}

BOOST_AUTO_TEST_CASE(VectorCheckSum) {
    constexpr int test_checksum = 9938129;
    const std::vector<std::pair<std::string_view, std::int64_t>> reverse_vec{test_data.rbegin(), test_data.rend()};
    static_assert(CheckSums::GetCheckSum(test_data) == test_checksum);
    BOOST_CHECK_EQUAL(test_checksum, CheckSums::GetCheckSum(reverse_vec));
}

BOOST_AUTO_TEST_SUITE_END();

