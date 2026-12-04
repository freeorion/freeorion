#include <boost/test/unit_test.hpp>


#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "util/CheckSums.h"

BOOST_AUTO_TEST_SUITE(TestCheckSums);

namespace {
    const std::vector<std::pair<std::string, int>> test_data{
        {"alpha", 1},
        {"beta", 2},
        {"gamma", 3},
        {"delta", 4},
        {"epsilon", 5}
    };
}

BOOST_AUTO_TEST_CASE(MapCheckSums) {
    const int test_checksum = 2785;
    
    const std::map<std::string, int, std::less<>> less_map{test_data.begin(), test_data.end()};
    const std::map<std::string, int, std::greater<>> greater_map{test_data.begin(), test_data.end()};
    const std::unordered_map<std::string, int> unordered_map{test_data.begin(), test_data.end()};
    BOOST_CHECK_EQUAL(test_checksum, CheckSums::GetCheckSum(less_map));
    BOOST_CHECK_EQUAL(test_checksum, CheckSums::GetCheckSum(greater_map));
    BOOST_CHECK_EQUAL(test_checksum, CheckSums::GetCheckSum(unordered_map));
}

BOOST_AUTO_TEST_CASE(VectorCheckSum) {
    const int test_checksum = 2785;
    const std::vector<std::pair<std::string, int>> reverse_vec{test_data.rbegin(), test_data.rend()};
    BOOST_CHECK_EQUAL(test_checksum, CheckSums::GetCheckSum(test_data));
    BOOST_CHECK_EQUAL(test_checksum, CheckSums::GetCheckSum(reverse_vec));
}

BOOST_AUTO_TEST_SUITE_END();

