#include <feather/pci.hpp>

using u8 = unsigned char;
using u16 = unsigned short;
namespace {

constexpr u16 kCom1 = 0x3f8;

inline void out8(u16 port, u8 value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

inline u8 in8(u16 port) {
    u8 value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

void serial_init() {
    out8(kCom1 + 1, 0x00);
    out8(kCom1 + 3, 0x80);
    out8(kCom1 + 0, 0x03);
    out8(kCom1 + 1, 0x00);
    out8(kCom1 + 3, 0x03);
    out8(kCom1 + 2, 0xc7);
    out8(kCom1 + 4, 0x0b);
}

void serial_write(const char* text) {
    while (*text != '\0') {
        while ((in8(kCom1 + 5) & 0x20) == 0) {
        }
        out8(kCom1, static_cast<u8>(*text++));
    }
}

char hex_digit(u8 value) {
    return value < 10 ? static_cast<char>('0' + value)
                      : static_cast<char>('A' + value - 10);
}

void serial_hex8(u8 value) {
    const char digits[] = {hex_digit(value >> 4), hex_digit(value & 0x0f), '\0'};
    serial_write(digits);
}

void serial_hex16(u16 value) {
    serial_hex8(static_cast<u8>(value >> 8));
    serial_hex8(static_cast<u8>(value & 0xff));
}

void report_pci_device(const feather::pci::Device& device) {
    const feather::pci::DeviceKind kind = feather::pci::classify(device);
    if (kind == feather::pci::DeviceKind::Other) {
        return;
    }

    switch (kind) {
    case feather::pci::DeviceKind::AmdRadeonR2Graphics:
        serial_write("AMD Radeon R2 Graphics PCI device ");
        break;
    case feather::pci::DeviceKind::AmdGraphics:
        serial_write("AMD display-class PCI device ");
        break;
    case feather::pci::DeviceKind::VirtualBoxGraphics:
        serial_write("VirtualBox graphics PCI device ");
        break;
    case feather::pci::DeviceKind::VirtualBoxDevice:
        serial_write("VirtualBox PCI device ");
        break;
    case feather::pci::DeviceKind::Other:
        return;
    }

    serial_write("vendor=");
    serial_hex16(device.vendor_id);
    serial_write(" device=");
    serial_hex16(device.device_id);
    serial_write(" bus=");
    serial_hex8(device.bus);
    serial_write(" slot=");
    serial_hex8(device.slot);
    serial_write("\r\n");
}

} // namespace

extern "C" [[noreturn]] void _start() {
    serial_init();
    serial_write("Feather OS - Leggero come una piuma.\r\n");
    serial_write("Scanning PCI devices...\r\n");
    feather::pci::enumerate_devices(report_pci_device);

    for (;;) {
        asm volatile("cli; hlt");
    }
}
