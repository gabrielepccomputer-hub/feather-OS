#include <feather/pci.hpp>
#include <feather/pci_bar.hpp>

int main() {
    using feather::pci::Device;
    using feather::pci::DeviceKind;

    constexpr Device amd_radeon_r2{0, 1, 0, 0x03, 0x00, 0x00, 0x1002, 0x9852};
    constexpr Device amd_graphics{0, 1, 0, 0x03, 0x00, 0x00, 0x1002, 0x9999};
    constexpr Device virtualbox_graphics{0, 2, 0, 0x03, 0x00, 0x00, 0x80ee, 0xbeef};
    constexpr Device virtualbox_other{0, 3, 0, 0x06, 0x01, 0x00, 0x80ee, 0xcafe};
    constexpr Device unrelated{0, 4, 0, 0x03, 0x00, 0x00, 0x1234, 0x5678};

    if (feather::pci::classify(amd_radeon_r2) != DeviceKind::AmdRadeonR2Graphics ||
        feather::pci::classify(amd_graphics) != DeviceKind::AmdGraphics ||
        feather::pci::classify(virtualbox_graphics) != DeviceKind::VirtualBoxGraphics ||
        feather::pci::classify(virtualbox_other) != DeviceKind::VirtualBoxDevice ||
        feather::pci::classify(unrelated) != DeviceKind::Other) {
        return 1;
    }

    constexpr auto memory_bar = feather::pci::decode_bar(0xfebc0008u);
    constexpr auto wide_bar = feather::pci::decode_bar(0x0000000cu, 0x00000012u);
    constexpr auto io_bar = feather::pci::decode_bar(0x0000c001u);
    constexpr auto reserved_bar = feather::pci::decode_bar(0x00000006u);
    constexpr auto invalid_wide_bar =
        feather::pci::decode_bar(0x0000000cu, 0xffffffffu);
    constexpr auto unassigned_bar = feather::pci::decode_bar(0x00000008u);
    constexpr auto empty_bar = feather::pci::decode_bar(0);

    if (!memory_bar.present || memory_bar.io_space || memory_bar.is_64_bit ||
        !memory_bar.prefetchable || memory_bar.base != 0xfebc0000ull ||
        !wide_bar.present || wide_bar.io_space || !wide_bar.is_64_bit ||
        !wide_bar.prefetchable || wide_bar.base != 0x1200000000ull ||
        !io_bar.present || !io_bar.io_space || io_bar.base != 0xc000ull ||
        reserved_bar.present || invalid_wide_bar.present ||
        unassigned_bar.present || empty_bar.present) {
        return 2;
    }
}
