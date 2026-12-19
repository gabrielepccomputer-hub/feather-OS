#pragma once

namespace feather::x86_64 {

using PhysicalAddress = unsigned long long;

constexpr PhysicalAddress kPageSize = 4096;
constexpr PhysicalAddress kLargePageSize = 2 * 1024 * 1024;
constexpr PhysicalAddress kIdentityMapLimit = 1ull << 32;

struct alignas(4096) PageTable {
    PhysicalAddress entries[512];
};

class alignas(4096) IdentityMap4G {
public:
    static constexpr unsigned int kMaximumPageTables = 128;

    bool initialize() {
        clear(pml4_);
        clear(pdpt_);
        for (unsigned int index = 0; index < 4; ++index) {
            clear(page_directories_[index]);
        }
        for (unsigned int index = 0; index < kMaximumPageTables; ++index) {
            clear(page_tables_[index]);
        }
        page_table_count_ = 0;

        pml4_.entries[0] = address_of(pdpt_) | kPresent | kWritable;
        for (unsigned int pdpt_index = 0; pdpt_index < 4; ++pdpt_index) {
            PageTable& directory = page_directories_[pdpt_index];
            pdpt_.entries[pdpt_index] = address_of(directory) |
                                        kPresent | kWritable;
            for (unsigned int pde_index = 0; pde_index < 512; ++pde_index) {
                const PhysicalAddress base =
                    (static_cast<PhysicalAddress>(pdpt_index) * 512 +
                     pde_index) *
                    kLargePageSize;
                directory.entries[pde_index] =
                    base | kPresent | kWritable | kLargePage;
            }
        }
        return true;
    }

    bool map_uncached_range(PhysicalAddress base, PhysicalAddress length) {
        if (length == 0) {
            return true;
        }
        if (base >= kIdentityMapLimit ||
            length > kIdentityMapLimit - base) {
            return false;
        }

        PhysicalAddress end = base + length;
        if ((end & (kPageSize - 1)) != 0) {
            end = (end + kPageSize - 1) & ~(kPageSize - 1);
        }
        const PhysicalAddress first = base & ~(kPageSize - 1);
        if (end > kIdentityMapLimit) {
            return false;
        }

        for (PhysicalAddress cursor = first; cursor < end;) {
            const PhysicalAddress large_base =
                cursor & ~(kLargePageSize - 1);
            const PhysicalAddress large_end = large_base + kLargePageSize;
            const PhysicalAddress segment_end =
                end < large_end ? end : large_end;
            const unsigned int pdpt_index =
                static_cast<unsigned int>(cursor >> 30);
            const unsigned int pde_index =
                static_cast<unsigned int>((cursor >> 21) & 0x1ffu);
            PageTable& directory = page_directories_[pdpt_index];

            if (cursor == large_base && segment_end == large_end) {
                PhysicalAddress& entry = directory.entries[pde_index];
                if ((entry & kLargePage) != 0) {
                    entry |= kWriteThrough | kCacheDisable;
                } else {
                    PageTable* table = page_table_from(entry);
                    for (unsigned int index = 0; index < 512; ++index) {
                        table->entries[index] |=
                            kWriteThrough | kCacheDisable;
                    }
                }
            } else {
                PageTable* table = ensure_page_table(directory, pde_index,
                                                     large_base);
                if (table == nullptr) {
                    return false;
                }
                const unsigned int first_pte =
                    static_cast<unsigned int>((cursor >> 12) & 0x1ffu);
                const unsigned int pte_count =
                    static_cast<unsigned int>((segment_end - cursor) /
                                              kPageSize);
                for (unsigned int index = 0; index < pte_count; ++index) {
                    table->entries[first_pte + index] |=
                        kWriteThrough | kCacheDisable;
                }
            }
            cursor = segment_end;
        }
        return true;
    }

    bool is_mapped(PhysicalAddress address) const {
        if (address >= kIdentityMapLimit) {
            return false;
        }
        const PhysicalAddress pde =
            page_directories_[address >> 30]
                .entries[(address >> 21) & 0x1ffu];
        if ((pde & kLargePage) != 0) {
            return (pde & kPresent) != 0;
        }
        const PageTable* table = page_table_from(pde);
        return table != nullptr &&
               (table->entries[(address >> 12) & 0x1ffu] & kPresent) != 0;
    }

    bool is_uncached(PhysicalAddress address) const {
        if (address >= kIdentityMapLimit) {
            return false;
        }
        const PhysicalAddress pde =
            page_directories_[address >> 30]
                .entries[(address >> 21) & 0x1ffu];
        PhysicalAddress leaf = pde;
        if ((pde & kLargePage) == 0) {
            const PageTable* table = page_table_from(pde);
            if (table == nullptr) {
                return false;
            }
            leaf = table->entries[(address >> 12) & 0x1ffu];
        }
        return (leaf & (kWriteThrough | kCacheDisable)) ==
               (kWriteThrough | kCacheDisable);
    }

    PhysicalAddress root_address() const {
        return address_of(pml4_);
    }

    PhysicalAddress storage_address() const {
        return reinterpret_cast<PhysicalAddress>(this);
    }

    unsigned int page_table_count() const {
        return page_table_count_;
    }

private:
    static constexpr PhysicalAddress kPresent = 1;
    static constexpr PhysicalAddress kWritable = 2;
    static constexpr PhysicalAddress kWriteThrough = 1ull << 3;
    static constexpr PhysicalAddress kCacheDisable = 1ull << 4;
    static constexpr PhysicalAddress kLargePage = 1ull << 7;
    static constexpr PhysicalAddress kAddressMask = 0x000ffffffffff000ull;

    static void clear(PageTable& table) {
        for (unsigned int index = 0; index < 512; ++index) {
            table.entries[index] = 0;
        }
    }

    static PhysicalAddress address_of(const PageTable& table) {
        return reinterpret_cast<PhysicalAddress>(&table);
    }

    static PageTable* page_table_from(PhysicalAddress entry) {
        if ((entry & kPresent) == 0 || (entry & kLargePage) != 0) {
            return nullptr;
        }
        return reinterpret_cast<PageTable*>(entry & kAddressMask);
    }

    PageTable* ensure_page_table(PageTable& directory,
                                 unsigned int pde_index,
                                 PhysicalAddress large_base) {
        PhysicalAddress& entry = directory.entries[pde_index];
        if ((entry & kLargePage) != 0) {
            if (page_table_count_ == kMaximumPageTables) {
                return nullptr;
            }
            PageTable& table = page_tables_[page_table_count_++];
            for (unsigned int index = 0; index < 512; ++index) {
                table.entries[index] =
                    (large_base + static_cast<PhysicalAddress>(index) *
                                      kPageSize) |
                    kPresent | kWritable;
            }
            entry = address_of(table) | kPresent | kWritable;
        }
        return page_table_from(entry);
    }

    PageTable pml4_;
    PageTable pdpt_;
    PageTable page_directories_[4];
    PageTable page_tables_[kMaximumPageTables];
    unsigned int page_table_count_;
};

static_assert(sizeof(PageTable) == kPageSize);

} // namespace feather::x86_64
