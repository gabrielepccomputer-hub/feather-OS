#pragma once

namespace feather::pci {

struct Bar {
    bool present;
    bool io_space;
    bool is_64_bit;
    bool prefetchable;
    unsigned long long base;
};

constexpr Bar decode_bar(unsigned int low, unsigned int high = 0) {
    if (low == 0 || low == 0xffffffffu) {
        return {};
    }

    if ((low & 1u) != 0) {
        const unsigned int base = low & ~3u;
        if (base == 0) {
            return {};
        }
        return {true, true, false, false,
                static_cast<unsigned long long>(base)};
    }

    const unsigned int type = (low >> 1) & 3u;
    if (type == 3u) {
        return {};
    }

    const bool is_64_bit = type == 2u;
    if (is_64_bit && high == 0xffffffffu) {
        return {};
    }
    const unsigned long long base =
        (is_64_bit ? static_cast<unsigned long long>(high) << 32 : 0) |
        static_cast<unsigned long long>(low & (type == 1u ? 0x000ffff0u
                                                            : 0xfffffff0u));
    if (base == 0) {
        return {};
    }
    return {true, false, is_64_bit, (low & 8u) != 0, base};
}

} // namespace feather::pci
