#include <feather/x86_64_identity_map.hpp>

int main() {
    static feather::x86_64::IdentityMap4G map;
    if (!map.initialize() || !map.is_mapped(0) ||
        !map.is_mapped(0x40000000ull) ||
        map.is_mapped(feather::x86_64::kIdentityMapLimit)) {
        return 1;
    }

    if (map.is_uncached(0x1ff000ull) ||
        !map.map_uncached_range(0x1fffffull, 2) ||
        !map.is_uncached(0x1ff000ull) ||
        !map.is_uncached(0x200000ull) ||
        map.is_uncached(0x201000ull) ||
        map.page_table_count() != 2) {
        return 2;
    }

    if (!map.map_uncached_range(0x400000ull, 0x400000ull) ||
        !map.is_uncached(0x400000ull) ||
        !map.is_uncached(0x7ff000ull) ||
        map.is_uncached(0x800000ull) ||
        !map.map_uncached_range(0x80000000ull, 0x200000ull) ||
        !map.is_uncached(0x80000000ull) ||
        !map.is_uncached(0x801ff000ull)) {
        return 3;
    }

    if (map.map_uncached_range(0xffffffffull, 2) ||
        map.map_uncached_range(feather::x86_64::kIdentityMapLimit, 1)) {
        return 4;
    }
}
