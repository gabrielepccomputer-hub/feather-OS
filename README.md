# Feather OS

> Leggero come una piuma.

Feather OS is an experimental x86_64 operating-system project. The current
prototype contains a freestanding C++ kernel entry point and a small C++20 SDK
for creating host-built applications and `.alcp` packages.

## Build

Requirements: CMake 3.20+ and a C++20 compiler.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The separate `feather-kernel.elf` target is a high-half ELF image and still
needs a loader such as Limine. The UEFI-only bootable kernel and ISO are built
with the `feather-uefi-kernel` and `feather-uefi-iso` targets below.

## Create and package a C++ app

```sh
build/feather-sdk new hello-app HelloFeather
cmake -S hello-app -B hello-app/build -DFEATHER_SDK_ROOT="$PWD"
cmake --build hello-app/build
build/feather-sdk pack hello-app hello-app/build/HelloFeather hello.alcp
build/feather-sdk inspect hello.alcp
```

On Windows, build the SDK with CMake and pass the resulting executable (usually
`.exe`) to `feather-sdk pack`. The same C++ source and SDK header work with
standard Windows and Linux toolchains. A Feather OS application ABI/runtime is
not implemented yet, so packages are currently a defined format and build
artifact, not installable/runnable Feather apps.

## Software 3D

The SDK includes a small CPU triangle rasterizer with perspective projection,
perspective-correct vertex colors, and a depth buffer. It is intended as a
low-memory fallback for machines without usable 3D acceleration; it is not a
GPU driver or a replacement for Direct3D. Render a demo image with:

```sh
build/feather-soft3d-demo
```

This writes `feather-3d.ppm` in the current directory. The renderer is a
host-side SDK component and is not connected to the kernel framebuffer yet.

## Current scope

This is a small bring-up scaffold, not a daily-use operating system. The kernel
can scan PCI configuration space and report AMD display-class devices and
VirtualBox devices. Radeon R2 support currently reaches PCI BAR discovery, a
GRBM status probe, CIK GPUVM/GART setup, and a one-shot SDMA0 linear-copy and
constant-fill test. The test only reports success after its fence and both
destination regions are verified; the ring is disabled, the engine halted,
and previous VM registers restored. These are memory-transfer primitives,
not framebuffer/desktop 2D acceleration or 3D rendering. The hardware path has
not been tested on a physical Radeon R2.
Wi-Fi, Bluetooth, storage, and AMD E1-specific drivers are also not implemented.

AMD E1 is a family, not a single device. Exact CPU/APU and Wi-Fi/Bluetooth
chipset models are needed before hardware support can be implemented or tested.
AMD graphics support identifies AMD PCI display-class devices, including the
Radeon R2 PCI ID, and can read a status register after setting up the kernel's
early identity map. This does not initialize the graphics engine or accelerate
rendering. VirtualBox devices are identified by PCI vendor ID, but there is no
Guest Additions or VMSVGA driver.

`.alcp` version 1 is a minimal, uncompressed container: `ALCP` magic, a
little-endian 16-bit version, a little-endian 32-bit entry count, followed by
entries containing a 16-bit name length, 64-bit content length, UTF-8 name,
and file bytes. It has no installer, signature, compression, or runtime loader
yet.

## Feather desktop in VirtualBox

The `feather-desktop-v3-iso` target builds a 32-bit Multiboot v1 image that
requests a 1024x768 RGB framebuffer (16/24/32 bpp, with lower-resolution
fallbacks). It boots directly to a lightweight desktop with PS/2 mouse support,
a start menu, terminal, about panel, hardware diagnostics, and the original
Feather Flight bird game. Third-party applications and GPU acceleration are not
implemented.
On Debian/Ubuntu, install `grub-pc-bin` and `xorriso`, then build the ISO:

```sh
sudo apt install grub-pc-bin xorriso
cmake -S . -B build
cmake --build build --target feather-desktop-v3-iso
```

In VirtualBox, create a VM with type **Other Linux (32-bit)**, at least 64 MiB
of RAM, attach `build/feather-desktop-v3.iso` as its optical disk, and
configure BIOS/legacy boot (disable EFI). Start the VM and click its display
to capture the keyboard.

```sh
VBoxManage modifyvm "Feather OS" --firmware bios
```

Desktop shortcuts: `S` opens Start, `D` runs diagnostics, `T` opens the
terminal, `A` shows About, `G` opens Feather Flight, and `R` requests a VM
restart. With a PS/2 mouse, click desktop icons or move the standard arrow
cursor; the Start menu also accepts mouse clicks. Feather Flight now runs at a
higher pace; press Space or click to flap, and Esc to return. The terminal
accepts `help`, `info`, `mem`, `pci`, `clear`, `halt`, `reboot`, `desktop`, and
`start diag`. The C++ diagnostic shows a graphical dashboard, framebuffer
color swatches and RGB gradients, checks keyboard/memory/PCI, and plays a
short legacy PC-speaker beep.
Audio-controller listing is detection only, not a sound-card driver; the beep
does not test AC97/HDA playback. Desktop apps are currently built into the
kernel, not installable `.alcp` apps; Feather OS has no app loader yet.

The PCI command lists detected AMD display-class and VirtualBox devices; this
is detection only, not a graphics driver. If no framebuffer is provided, the
kernel falls back to VGA text mode.

This debug image is a minimal bring-up utility, not a complete OS. Its PCI
scanner uses legacy x86 PCI configuration I/O. Hardware discovery, VGA text
output, and keyboard input still need testing in an actual VirtualBox VM; the
test suite validates the kernel build and its Multiboot header.

## UEFI x86_64 kernel

Build the 64-bit UEFI kernel image or the UEFI-only ISO with:

```sh
cmake --build build --target feather-uefi-kernel
cmake --build build --target feather-live-iso
```

This creates `build/feather-uefi.iso`, a live image with no installer and only
an UEFI El Torito boot entry. The firmware loads `BOOTX64.EFI` from a FAT EFI
System Partition image. Enable UEFI and disable Secure Boot when testing it;
it has no BIOS/Legacy boot path. On Debian/Ubuntu, the ISO target requires
`xorriso` and `mtools`.

`BOOTX64.EFI` now gets the UEFI memory map and calls `ExitBootServices` before
rendering the dashboard; it is an early kernel bring-up, not merely a UI demo.
It still relies on the firmware-established x86_64 execution environment and
GOP framebuffer. A polled PS/2 keyboard operates the built-in desktop apps:
`1`/`G` Flight, `2`/`D` diagnostics, `3`/`S` display settings, `4`/`T`
terminal, and `5`/`A` About. `Space` flaps in Flight; `Esc` returns home. The
terminal accepts `help`, `info`, `clear`, `diag`, `flight`, and `settings`.
Diagnostics scans PCI configuration space and reports display-controller IDs,
the decoded 64-bit BAR0 address, and USB host-controller count. After `ExitBootServices`, the kernel can install an identity map for the first
4 GiB, mark UEFI MMIO and the GOP framebuffer uncached, and read the CIK GRBM
status register on Radeon R2. The ISO packages AMD's Mullins CIK firmware on
its EFI system partition; the kernel validates it and, on PCI device
`1002:9852` with a supported low GART layout, sets up VMID 0 and submits one
SDMA0 copy and one linear fill through a ring. Diagnostics report a pass only
when the GPU fence and both output regions match; the ring is stopped and
previous VM settings are restored afterward. QEMU's emulated adapter cannot
validate this AMD hardware path. SDMA memory operations do not accelerate GOP
rendering or provide the graphics command processor, shaders, 2D desktop
compositing, or 3D rendering. This is still an early kernel:
interrupt handlers, scheduler, and a general-purpose driver framework are
missing. GOP drawing remains CPU/software rendering; OpenGL/Vulkan, networking,
and a browser are not implemented.
