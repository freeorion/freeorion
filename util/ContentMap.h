#ifndef ContentMap_h_
#define ContentMap_h_

#include <string_view>
#include <unordered_map>

struct hasher {
    using is_transparent = void;

    [[nodiscard]] size_t operator()(std::string_view key) const noexcept
    { return std::hash<std::string_view>{}(key); }

    [[nodiscard]] size_t operator()(const char* key) const noexcept
    { return std::hash<std::string_view>{}(std::string_view{key}); }
};

template <typename T>
using ContentMap = std::unordered_map<std::string, const T, hasher, std::equal_to<>>;

#endif
