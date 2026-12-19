#include <feather/debug_pci.hpp>

namespace feather_debug {
namespace {

constexpr u16 kPciAddressPort = 0x0cf8;
constexpr u16 kPciDataPort = 0x0cfc;

u32 read_config(u8 bus, u8 slot, u8 function, u8 offset) {
    const u32 address = 0x80000000u | (static_cast<u32>(bus) << 16) |
                        (static_cast<u32>(slot) << 11) |
                        (static_cast<u32>(function) << 8) | (offset & 0xfcu);
    u32 value;
    asm volatile("outl %0, %1" : : "a"(address), "Nd"(kPciAddressPort));
    asm volatile("inl %1, %0" : "=a"(value) : "Nd"(kPciDataPort));
    return value;
}

} // namespace

void enumerate_pci(PciCallback callback) {
    for (u32 bus = 0; bus < 256; ++bus) {
        for (u8 slot = 0; slot < 32; ++slot) {
            const u32 first = read_config(static_cast<u8>(bus), slot, 0, 0);
            if ((first & 0xffffu) == 0xffffu) {
                continue;
            }

            const u32 header = read_config(static_cast<u8>(bus), slot, 0, 0x0c);
            const u8 functions = ((header >> 16) & 0x80u) != 0 ? 8 : 1;
            for (u8 function = 0; function < functions; ++function) {
                const u32 identity =
                    function == 0
                        ? first
                        : read_config(static_cast<u8>(bus), slot, function, 0);
                const u16 vendor = static_cast<u16>(identity & 0xffffu);
                if (vendor == 0xffffu) {
                    continue;
                }

                const u32 class_data =
                    read_config(static_cast<u8>(bus), slot, function, 0x08);
                callback({
                    static_cast<u8>(bus),
                    slot,
                    function,
                    static_cast<u8>(class_data >> 24),
                    static_cast<u8>(class_data >> 16),
                    vendor,
                    static_cast<u16>(identity >> 16),
                });
            }
        }
    }
}

} // namespace feather_debug
