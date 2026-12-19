#pragma once

#include <cstdint>

namespace feather::pci {

struct Device {
    std::uint8_t bus;
    std::uint8_t slot;
    std::uint8_t function;
    std::uint8_t class_code;
    std::uint8_t subclass;
    std::uint8_t programming_interface;
    std::uint16_t vendor_id;
    std::uint16_t device_id;
};

enum class DeviceKind : std::uint8_t {
    Other,
    AmdRadeonR2Graphics,
    AmdGraphics,
    VirtualBoxGraphics,
    VirtualBoxDevice,
};

constexpr DeviceKind classify(const Device& device) {
    if (device.vendor_id == 0x1002 && device.device_id == 0x9852 &&
        device.class_code == 0x03) {
        return DeviceKind::AmdRadeonR2Graphics;
    }
    if (device.vendor_id == 0x1002 && device.class_code == 0x03) {
        return DeviceKind::AmdGraphics;
    }
    if (device.vendor_id == 0x80ee && device.class_code == 0x03) {
        return DeviceKind::VirtualBoxGraphics;
    }
    if (device.vendor_id == 0x80ee) {
        return DeviceKind::VirtualBoxDevice;
    }
    return DeviceKind::Other;
}

using DeviceCallback = void (*)(const Device&);

void enumerate_devices(DeviceCallback callback);

} // namespace feather::pci
