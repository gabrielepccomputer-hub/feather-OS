#pragma once

#include <iostream>
#include <string_view>

namespace feather {

inline void print(std::string_view message) {
    std::cout << message << '\n';
}

} // namespace feather
