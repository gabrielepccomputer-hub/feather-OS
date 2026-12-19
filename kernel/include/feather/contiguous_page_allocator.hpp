#pragma once

namespace feather::memory {

using u32 = unsigned int;
using u64 = unsigned long long;

inline constexpr u64 kContiguousPageSize = 4096;

struct ContiguousPageRange {
    u64 cursor;
    u64 end;
};

inline u64 allocate_contiguous_pages(
    ContiguousPageRange* ranges, u32 range_count, u64 page_count,
    u64 maximum_address, u64* free_pages) noexcept {
    constexpr u64 kNoAddressLimit = ~u64{0};
    if (ranges == nullptr || free_pages == nullptr || page_count == 0 ||
        page_count > kNoAddressLimit / kContiguousPageSize ||
        *free_pages < page_count) {
        return 0;
    }

    const u64 bytes = page_count * kContiguousPageSize;
    for (u32 index = 0; index < range_count; ++index) {
        ContiguousPageRange& range = ranges[index];
        u64 allowed_end = range.end;
        if (maximum_address != 0 && maximum_address != kNoAddressLimit &&
            allowed_end > maximum_address + 1) {
            allowed_end = maximum_address + 1;
        }
        if ((range.cursor & (kContiguousPageSize - 1)) == 0 &&
            range.cursor <= allowed_end && bytes <= allowed_end - range.cursor) {
            const u64 address = range.cursor;
            range.cursor += bytes;
            *free_pages -= page_count;
            return address;
        }
    }
    return 0;
}

} // namespace feather::memory
