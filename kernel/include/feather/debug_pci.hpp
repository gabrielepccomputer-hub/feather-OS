#pragma once

namespace feather_debug {

using u8 = unsigned char;
using u16 = unsigned short;
using u32 = unsigned int;

struct PciDevice {
    u8 bus;
    u8 slot;
    u8 function;
    u8 class_code;
    u8 subclass;
    u16 vendor_id;
    u16 device_id;
};

using PciCallback = void (*)(const PciDevice&);

void enumerate_pci(PciCallback callback);

} // namespace feather_debug
