#include <feather/pci.hpp>

namespace feather::pci {
namespace {

constexpr std::uint16_t kConfigAddressPort = 0x0cf8;
constexpr std::uint16_t kConfigDataPort = 0x0cfc;

std::uint32_t read_config(std::uint8_t bus, std::uint8_t slot,
                          std::uint8_t function, std::uint8_t offset) {
    const std::uint32_t address =
        0x80000000u | (static_cast<std::uint32_t>(bus) << 16) |
        (static_cast<std::uint32_t>(slot) << 11) |
        (static_cast<std::uint32_t>(function) << 8) | (offset & 0xfcu);
    std::uint32_t value;
    asm volatile("outl %0, %1" : : "a"(address), "Nd"(kConfigAddressPort));
    asm volatile("inl %1, %0" : "=a"(value) : "Nd"(kConfigDataPort));
    return value;
}

} // namespace

void enumerate_devices(DeviceCallback callback) {
    for (std::uint16_t bus = 0; bus <= 0xff; ++bus) {
        for (std::uint8_t slot = 0; slot < 32; ++slot) {
            const std::uint32_t function_zero =
                read_config(static_cast<std::uint8_t>(bus), slot, 0, 0);
            if ((function_zero & 0xffffu) == 0xffffu) {
                continue;
            }

            const std::uint32_t header_register =
                read_config(static_cast<std::uint8_t>(bus), slot, 0, 0x0c);
            const bool multifunction = ((header_register >> 16) & 0x80u) != 0;
            const std::uint8_t function_count = multifunction ? 8 : 1;

            for (std::uint8_t function = 0; function < function_count; ++function) {
                const std::uint32_t identity =
                    function == 0
                        ? function_zero
                        : read_config(static_cast<std::uint8_t>(bus), slot, function, 0);
                const std::uint16_t vendor_id =
                    static_cast<std::uint16_t>(identity & 0xffffu);
                if (vendor_id == 0xffffu) {
                    continue;
                }

                const std::uint32_t class_register =
                    read_config(static_cast<std::uint8_t>(bus), slot, function, 0x08);
                callback({
                    static_cast<std::uint8_t>(bus),
                    slot,
                    function,
                    static_cast<std::uint8_t>(class_register >> 24),
                    static_cast<std::uint8_t>(class_register >> 16),
                    static_cast<std::uint8_t>(class_register >> 8),
                    vendor_id,
                    static_cast<std::uint16_t>(identity >> 16),
                });
            }
        }
    }
}

} // namespace feather::pci
