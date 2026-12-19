#include <feather/pci_bar.hpp>
#include <feather/cik_firmware.hpp>
#include <feather/cik_sdma.hpp>
#include <feather/contiguous_page_allocator.hpp>
#include <feather/x86_64_identity_map.hpp>

using u8 = unsigned char;
using u16 = unsigned short;
using u32 = unsigned int;
using u64 = unsigned long long;
using usize = unsigned long long;
using Status = u64;
using Handle = void*;

#define EFIAPI __attribute__((ms_abi))

constexpr Status kSuccess = 0;
constexpr u64 kErrorBit = 1ull << 63;
constexpr Status kBufferTooSmall = kErrorBit | 5;
constexpr Status kInvalidParameter = kErrorBit | 2;
constexpr u32 kLoaderData = 2;
constexpr usize kMemoryMapSlack = 16 * 1024;
constexpr u32 kMemoryMapAttempts = 4;
constexpr u64 kPageSize = 4096;
constexpr u64 kMinimumPageAddress = 0x100000;
constexpr u32 kMaximumPageRanges = 128;
constexpr u64 kGpuMmioProbeBytes = 0x10000;
constexpr u64 kGrbmStatusRegisterOffset = 0x2004ull * sizeof(u32);
constexpr u32 kRgbReserved8 = 0;
constexpr u32 kBgrReserved8 = 1;
constexpr u32 kPixelBitMask = 2;

struct Guid {
    u32 data1;
    u16 data2;
    u16 data3;
    u8 data4[8];
};

struct TableHeader {
    u64 signature;
    u32 revision;
    u32 header_size;
    u32 crc32;
    u32 reserved;
};

struct TextOutput {
    Status(EFIAPI* reset)(TextOutput*, u8);
    Status(EFIAPI* output_string)(TextOutput*, u16*);
};

using LocateProtocolFn = Status(EFIAPI*)(const Guid*, void*, void**);
using HandleProtocolFn = Status(EFIAPI*)(Handle, const Guid*, void**);
using GetMemoryMapFn = Status(EFIAPI*)(usize*, void*, usize*, usize*, u32*);
using AllocatePoolFn = Status(EFIAPI*)(u32, usize, void**);
using FreePoolFn = Status(EFIAPI*)(void*);
using ExitBootServicesFn = Status(EFIAPI*)(Handle, usize);

struct FileProtocol;
using FileOpenFn = Status(EFIAPI*)(FileProtocol*, FileProtocol**, u16*, u64, u64);
using FileCloseFn = Status(EFIAPI*)(FileProtocol*);
using FileReadFn = Status(EFIAPI*)(FileProtocol*, usize*, void*);

struct FileProtocol {
    u64 revision;
    FileOpenFn open;
    FileCloseFn close;
    void* delete_file;
    FileReadFn read;
};

struct LoadedImage {
    u32 revision;
    u32 padding;
    Handle parent_handle;
    void* system_table;
    Handle device_handle;
};

struct SimpleFileSystem {
    u64 revision;
    Status(EFIAPI* open_volume)(SimpleFileSystem*, FileProtocol**);
};

struct BootServices {
    TableHeader header;
    void* preceding_get_memory_map[4];
    GetMemoryMapFn get_memory_map;
    AllocatePoolFn allocate_pool;
    FreePoolFn free_pool;
    void* preceding_handle_protocol[9];
    HandleProtocolFn handle_protocol;
    void* preceding_exit_boot_services[9];
    ExitBootServicesFn exit_boot_services;
    void* get_next_monotonic_count;
    void* stall;
    void* preceding_locate_protocol[8];
    LocateProtocolFn locate_protocol;
};

struct SystemTable {
    TableHeader header;
    u16* firmware_vendor;
    u32 firmware_revision;
    Handle console_in_handle;
    void* console_in;
    Handle console_out_handle;
    TextOutput* console_out;
    Handle standard_error_handle;
    TextOutput* standard_error;
    void* runtime_services;
    BootServices* boot_services;
    usize number_of_table_entries;
    void* configuration_table;
};

struct GraphicsInfo {
    u32 version;
    u32 horizontal_resolution;
    u32 vertical_resolution;
    u32 pixel_format;
    u32 pixel_information[4];
    u32 pixels_per_scan_line;
};

struct GraphicsMode {
    u32 max_mode;
    u32 mode;
    GraphicsInfo* info;
    usize size_of_info;
    u64 framebuffer_base;
    usize framebuffer_size;
};

struct GraphicsOutput {
    Status(EFIAPI* query_mode)(GraphicsOutput*, u32, usize*, GraphicsInfo**);
    Status(EFIAPI* set_mode)(GraphicsOutput*, u32);
    void* blt;
    GraphicsMode* mode;
};

struct MemoryDescriptor {
    u32 type;
    u32 padding;
    u64 physical_start;
    u64 virtual_start;
    u64 number_of_pages;
    u64 attribute;
};

using PageRange = feather::memory::ContiguousPageRange;

static_assert(sizeof(TableHeader) == 24);
static_assert(__builtin_offsetof(SystemTable, boot_services) == 96);
static_assert(__builtin_offsetof(BootServices, get_memory_map) == 56);
static_assert(__builtin_offsetof(BootServices, allocate_pool) == 64);
static_assert(__builtin_offsetof(BootServices, free_pool) == 72);
static_assert(__builtin_offsetof(BootServices, handle_protocol) == 152);
static_assert(__builtin_offsetof(BootServices, exit_boot_services) == 232);
static_assert(__builtin_offsetof(BootServices, stall) == 248);
static_assert(__builtin_offsetof(BootServices, locate_protocol) == 320);
static_assert(__builtin_offsetof(LoadedImage, device_handle) == 24);
static_assert(__builtin_offsetof(SimpleFileSystem, open_volume) == 8);
static_assert(__builtin_offsetof(FileProtocol, read) == 32);
static_assert(sizeof(MemoryDescriptor) == 40);

namespace {

constexpr Guid kGraphicsOutputGuid{
    0x9042a9de, 0x23dc, 0x4a38, {0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a}};
constexpr Guid kLoadedImageGuid{
    0x5b1b31a1, 0x9562, 0x11d2, {0x8e, 0x3f, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
constexpr Guid kSimpleFileSystemGuid{
    0x964e5b22, 0x6459, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
constexpr usize kCikFirmwareMaximumBytes = 32 * 1024;
constexpr u32 kCikFirmwareFileCount = 7;
constexpr u32 kCikSdma0FirmwareIndex = 5;
constexpr u32 kCikSdma1FirmwareIndex = 6;
constexpr u32 kSdma0UcodeAddressRegister = 0x3400;
constexpr u32 kSdma0UcodeDataRegister = 0x3401;
constexpr u32 kSdma0ControlRegister = 0x3412;
constexpr u32 kSdma1UcodeAddressRegister = 0x3600;
constexpr u32 kSdma1UcodeDataRegister = 0x3601;
constexpr u32 kSdma1ControlRegister = 0x3612;
constexpr u32 kSdmaControlHalt = 1;
constexpr u32 kVmL2ControlRegister = 0x500;
constexpr u32 kVmL2Control2Register = 0x501;
constexpr u32 kVmL2Control3Register = 0x502;
constexpr u32 kVmContext0ControlRegister = 0x504;
constexpr u32 kVmContext0Control2Register = 0x50c;
constexpr u32 kVmInvalidateRequestRegister = 0x51e;
constexpr u32 kVmInvalidateResponseRegister = 0x51f;
constexpr u32 kVmContext0FaultDefaultRegister = 0x546;
constexpr u32 kVmContext0PageTableBaseRegister = 0x54f;
constexpr u32 kVmContext0PageTableStartRegister = 0x557;
constexpr u32 kVmContext0PageTableEndRegister = 0x55f;
constexpr u32 kMcVmAgpBaseRegister = 0x80c;
constexpr u32 kMcVmAgpTopRegister = 0x80a;
constexpr u32 kMcVmAgpBottomRegister = 0x80b;
constexpr u32 kMcVmSystemApertureLowRegister = 0x80d;
constexpr u32 kMcVmSystemApertureHighRegister = 0x80e;
constexpr u32 kMcVmSystemApertureDefaultRegister = 0x80f;
constexpr u32 kMcVmL1TlbControlRegister = 0x819;
constexpr u32 kMcVmFramebufferLocationRegister = 0x809;
constexpr u32 kSdma0RingControlRegister = 0x3480;
constexpr u32 kSdma0RingBaseRegister = 0x3481;
constexpr u32 kSdma0RingBaseHighRegister = 0x3482;
constexpr u32 kSdma0RingReadPointerRegister = 0x3483;
constexpr u32 kSdma0RingWritePointerRegister = 0x3484;
constexpr u32 kSdma0RingReadPointerAddressHighRegister = 0x3488;
constexpr u32 kSdma0RingReadPointerAddressLowRegister = 0x3489;
constexpr u32 kSdma0IndirectBufferControlRegister = 0x348a;
constexpr u32 kSdma0VirtualAddressRegister = 0x34a7;
constexpr u32 kSdma0ApertureControlRegister = 0x34a8;
constexpr u32 kSrbmGraphicsControlRegister = 0x391;
constexpr u32 kSdmaRingBytes = 4096;
constexpr u32 kSdmaRingDwords = kSdmaRingBytes / sizeof(u32);
constexpr u32 kSdmaRingSizeField = 10;
constexpr u32 kSdmaFenceValue = 0xa5a55a5a;
constexpr u32 kSdmaCopyBytes = 16;
constexpr u32 kSdmaFillBytes = 16;
constexpr u32 kSdmaFillValue = 0xdeadbeefu;
constexpr u32 kGpuWaitIterations = 10'000'000;
constexpr u64 kCikGartBytes = 1ull << 30;
constexpr u64 kCikGpuBufferVirtualOffset = 16 * kPageSize;
constexpr u32 kGpuMmioRegisterCount = 0x4000;
constexpr const char* kCikFirmwarePaths[kCikFirmwareFileCount] = {
    "\\EFI\\FEATHER\\MULLINS_CE.BIN",
    "\\EFI\\FEATHER\\MULLINS_ME.BIN",
    "\\EFI\\FEATHER\\MULLINS_MEC.BIN",
    "\\EFI\\FEATHER\\MULLINS_PFP.BIN",
    "\\EFI\\FEATHER\\MULLINS_RLC.BIN",
    "\\EFI\\FEATHER\\MULLINS_SDMA.BIN",
    "\\EFI\\FEATHER\\MULLINS_SDMA1.BIN",
};

struct FirmwareBlob {
    u8 bytes[kCikFirmwareMaximumBytes];
    usize size;
};

constexpr u8 kFont[36][7] = {
    {14, 17, 17, 31, 17, 17, 17}, {30, 17, 17, 30, 17, 17, 30},
    {15, 16, 16, 16, 16, 16, 15}, {30, 17, 17, 17, 17, 17, 30},
    {31, 16, 16, 30, 16, 16, 31}, {31, 16, 16, 30, 16, 16, 16},
    {15, 16, 16, 23, 17, 17, 15}, {17, 17, 17, 31, 17, 17, 17},
    {31, 4, 4, 4, 4, 4, 31}, {7, 2, 2, 2, 2, 18, 12},
    {17, 18, 20, 24, 20, 18, 17}, {16, 16, 16, 16, 16, 16, 31},
    {17, 27, 21, 21, 17, 17, 17}, {17, 25, 21, 19, 17, 17, 17},
    {14, 17, 17, 17, 17, 17, 14}, {30, 17, 17, 30, 16, 16, 16},
    {14, 17, 17, 17, 21, 18, 13}, {30, 17, 17, 30, 20, 18, 17},
    {15, 16, 16, 14, 1, 1, 30}, {31, 4, 4, 4, 4, 4, 4},
    {17, 17, 17, 17, 17, 17, 14}, {17, 17, 17, 17, 17, 10, 4},
    {17, 17, 17, 21, 21, 21, 10}, {17, 17, 10, 4, 10, 17, 17},
    {17, 17, 10, 4, 4, 4, 4}, {31, 1, 2, 4, 8, 16, 31},
    {14, 17, 19, 21, 25, 17, 14}, {4, 12, 4, 4, 4, 4, 14},
    {14, 17, 1, 2, 4, 8, 31}, {30, 1, 1, 14, 1, 1, 30},
    {2, 6, 10, 18, 31, 2, 2}, {31, 16, 16, 30, 1, 1, 30},
    {14, 16, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 8, 8, 8},
    {14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 1, 14},
};

GraphicsOutput* g_graphics;
FirmwareBlob g_cik_firmware[kCikFirmwareFileCount];
u32 g_cik_firmware_loaded_count;
bool g_cik_firmware_ready;
bool g_gpu_sdma_microcode_loaded;
bool g_gpu_vm_ready;
bool g_gpu_sdma_copy_test_passed;
volatile u32* g_pixels;
u32 g_width;
u32 g_height;
u32 g_stride;
u32 g_pixel_format;
u32 g_red_mask;
u32 g_green_mask;
u32 g_blue_mask;
void* g_memory_map;
usize g_memory_map_size;
usize g_memory_descriptor_size;
PageRange g_page_ranges[kMaximumPageRanges];
feather::x86_64::IdentityMap4G g_identity_map;
u32 g_page_range_count;
u64 g_free_pages;
u64 g_keyboard_events;
u64 g_flight_flaps;
u32 g_gpu_count;
u32 g_usb_host_count;
u16 g_gpu_vendor;
u16 g_gpu_device;
u64 g_gpu_bar0;
u32 g_gpu_grbm_status;
u8 g_gpu_bus;
u8 g_gpu_slot;
u8 g_gpu_function;
bool g_gpu_found;
bool g_gpu_bar0_valid;
bool g_gpu_grbm_status_valid;
bool g_page_allocator_ready;
bool g_page_tables_ready;
char g_terminal_line[48];
u32 g_terminal_length;
const char* g_terminal_output = "TYPE HELP TO LIST COMMANDS";

enum class Screen : u8 {
    Home,
    Flight,
    Diagnostics,
    Settings,
    Terminal,
    About,
};

Screen g_screen = Screen::Home;

inline u8 in8(u16 port) {
    u8 value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

inline u32 pci_read32(u8 bus, u8 slot, u8 function, u8 offset) {
    const u32 address = 0x80000000u |
                        (static_cast<u32>(bus) << 16) |
                        (static_cast<u32>(slot) << 11) |
                        (static_cast<u32>(function) << 8) |
                        (offset & 0xfcu);
    asm volatile("outl %0, %w1" : : "a"(address), "Nd"(static_cast<u16>(0x0cf8)));
    u32 value;
    asm volatile("inl %w1, %0" : "=a"(value) : "Nd"(static_cast<u16>(0x0cfc)));
    return value;
}

feather::pci::Bar pci_read_bar0(u8 bus, u8 slot, u8 function) {
    const u32 low = pci_read32(bus, slot, function, 0x10);
    u32 high = 0;
    if ((low & 1u) == 0 && ((low >> 1) & 3u) == 2u) {
        high = pci_read32(bus, slot, function, 0x14);
    }
    return feather::pci::decode_bar(low, high);
}

void probe_pci_devices() {
    for (u32 bus = 0; bus < 256; ++bus) {
        for (u8 slot = 0; slot < 32; ++slot) {
            const u32 function_zero = pci_read32(static_cast<u8>(bus), slot, 0, 0);
            if ((function_zero & 0xffffu) == 0xffffu) {
                continue;
            }

            const u32 header = pci_read32(static_cast<u8>(bus), slot, 0, 0x0c);
            const u8 function_count = ((header >> 23) & 1u) != 0 ? 8 : 1;
            for (u8 function = 0; function < function_count; ++function) {
                const u32 identity = function == 0
                                         ? function_zero
                                         : pci_read32(static_cast<u8>(bus), slot,
                                                      function, 0);
                const u16 vendor = static_cast<u16>(identity);
                if (vendor == 0xffffu) {
                    continue;
                }

                const u32 class_register =
                    pci_read32(static_cast<u8>(bus), slot, function, 0x08);
                const u8 class_code = static_cast<u8>(class_register >> 24);
                const u8 subclass = static_cast<u8>(class_register >> 16);
                if (class_code == 0x03) {
                    ++g_gpu_count;
                    if (!g_gpu_found || vendor == 0x1002u) {
                        g_gpu_found = true;
                        g_gpu_vendor = vendor;
                        g_gpu_device = static_cast<u16>(identity >> 16);
                        g_gpu_bus = static_cast<u8>(bus);
                        g_gpu_slot = slot;
                        g_gpu_function = function;
                        const feather::pci::Bar bar0 =
                            pci_read_bar0(static_cast<u8>(bus), slot, function);
                        g_gpu_bar0_valid = bar0.present && !bar0.io_space;
                        g_gpu_bar0 = bar0.base;
                    }
                } else if (class_code == 0x0c && subclass == 0x03) {
                    ++g_usb_host_count;
                }
            }
        }
    }
}

constexpr u32 rgb(u8 red, u8 green, u8 blue) {
    return (static_cast<u32>(red) << 16) | (static_cast<u32>(green) << 8) | blue;
}

u32 masked_component(u8 value, u32 mask) {
    if (mask == 0) {
        return 0;
    }
    u32 shift = 0;
    while (shift < 32 && ((mask >> shift) & 1u) == 0) {
        ++shift;
    }
    if (shift == 32) {
        return 0;
    }
    const u32 range = mask >> shift;
    return (((static_cast<u32>(value) * range + 127) / 255) << shift) & mask;
}

void pixel(u32 x, u32 y, u32 color) {
    if (x >= g_width || y >= g_height || g_pixels == nullptr) {
        return;
    }
    const u32 red = (color >> 16) & 0xff;
    const u32 green = (color >> 8) & 0xff;
    const u32 blue = color & 0xff;
    u32 value;
    if (g_pixel_format == kRgbReserved8) {
        value = red | (green << 8) | (blue << 16);
    } else if (g_pixel_format == kBgrReserved8) {
        value = blue | (green << 8) | (red << 16);
    } else {
        value = masked_component(static_cast<u8>(red), g_red_mask) |
                masked_component(static_cast<u8>(green), g_green_mask) |
                masked_component(static_cast<u8>(blue), g_blue_mask);
    }
    g_pixels[y * g_stride + x] = value;
}

void rectangle(u32 x, u32 y, u32 width, u32 height, u32 color) {
    for (u32 row = 0; row < height && y + row < g_height; ++row) {
        for (u32 column = 0; column < width && x + column < g_width; ++column) {
            pixel(x + column, y + row, color);
        }
    }
}

const u8* glyph(char character) {
    if (character >= 'a' && character <= 'z') {
        character = static_cast<char>(character - 'a' + 'A');
    }
    if (character >= 'A' && character <= 'Z') {
        return kFont[character - 'A'];
    }
    if (character >= '0' && character <= '9') {
        return kFont[26 + character - '0'];
    }
    return nullptr;
}

void text(u32 x, u32 y, const char* value, u32 color, u32 scale) {
    while (*value != '\0') {
        const u8* rows = glyph(*value++);
        if (rows != nullptr) {
            for (u32 row = 0; row < 7; ++row) {
                for (u32 column = 0; column < 5; ++column) {
                    if ((rows[row] & (1u << (4 - column))) != 0) {
                        rectangle(x + column * scale, y + row * scale,
                                  scale, scale, color);
                    }
                }
            }
        }
        x += 6 * scale;
    }
}

void text_number(u32 x, u32 y, u64 value, u32 color) {
    char digits[21];
    u32 index = 20;
    digits[index] = '\0';
    do {
        digits[--index] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0 && index > 0);
    text(x, y, &digits[index], color, 1);
}

void text_hex(u32 x, u32 y, u32 value, u32 digits, u32 color) {
    char buffer[9];
    buffer[digits] = '\0';
    for (u32 index = 0; index < digits; ++index) {
        const u32 shift = (digits - index - 1) * 4;
        const u32 nibble = (value >> shift) & 0x0fu;
        buffer[index] = static_cast<char>(nibble < 10 ? '0' + nibble
                                                       : 'A' + nibble - 10);
    }
    text(x, y, buffer, color, 1);
}

void text_hex64(u32 x, u32 y, u64 value, u32 color) {
    char buffer[17];
    buffer[16] = '\0';
    for (u32 index = 0; index < 16; ++index) {
        const u32 shift = (15 - index) * 4;
        const u32 nibble = static_cast<u32>((value >> shift) & 0x0fu);
        buffer[index] = static_cast<char>(nibble < 10 ? '0' + nibble
                                                       : 'A' + nibble - 10);
    }
    text(x, y, buffer, color, 1);
}

void draw_dashboard(u64 usable_memory_mb) {
    for (u32 y = 0; y < g_height; ++y) {
        const u8 blue = static_cast<u8>(68 + (y * 52) / g_height);
        rectangle(0, y, g_width, 1, rgb(15, 32, blue));
    }
    rectangle(0, 0, g_width, 68, rgb(16, 23, 38));
    text(32, 25, "FEATHER OS", rgb(244, 248, 255), 2);
    text(g_width - 210, 30, "UEFI 64", rgb(130, 205, 255), 1);
    text(40, 112, "LIGHTWEIGHT DESKTOP", rgb(245, 248, 255), 3);
    text(40, 150, "UEFI ONLY BOOT IMAGE", rgb(180, 203, 226), 1);
    text(40, 184, "1 FLIGHT  2 DIAGNOSTICS  3 SETTINGS  T TERMINAL  A ABOUT",
         rgb(180, 203, 226), 1);

    const u32 card_y = g_height / 2 - 48;
    const u32 card_width = (g_width - 128) / 3;
    const u32 card_height = 152;
    const u32 colors[3] = {rgb(53, 117, 184), rgb(50, 151, 117), rgb(137, 92, 178)};
    const char* labels[3] = {"FLIGHT GAME", "DIAGNOSTICS", "SETTINGS"};
    for (u32 card = 0; card < 3; ++card) {
        const u32 x = 32 + card * (card_width + 32);
        rectangle(x, card_y, card_width, card_height, rgb(29, 43, 64));
        rectangle(x, card_y, card_width, 8, colors[card]);
        text(x + 24, card_y + 36, labels[card], rgb(248, 250, 255), 2);
        text(x + 24, card_y + 88, card == 0 ? "KEY 1" : card == 1 ? "KEY 2" : "KEY 3",
             colors[card], 1);
    }

    text(48, g_height - 110, "G FLIGHT  D DIAGNOSTICS  S SETTINGS  T TERMINAL  A ABOUT",
         rgb(180, 203, 226), 1);
    rectangle(32, g_height - 82, g_width - 64, 50, rgb(16, 23, 38));
    text(48, g_height - 64, "KERNEL ACTIVE  BOOT SERVICES EXITED",
         rgb(180, 203, 226), 1);
    text(408, g_height - 64,
         g_gpu_sdma_copy_test_passed
             ? "SDMA COPY+FILL TEST PASSED"
             : (g_gpu_vm_ready
                    ? "VM RESTORED; SDMA TEST FAILED"
                    : (g_gpu_sdma_microcode_loaded
                           ? "SDMA UCODE SENT; ENGINE HALTED"
                           : (g_cik_firmware_ready
                                  ? "CIK FW STAGED; GPU NOT STARTED"
                                  : "CIK FW MISSING; GPU OFF"))),
         rgb(180, 203, 226), 1);
    text(48, g_height - 44, "USABLE MEMORY MB", rgb(180, 203, 226), 1);
    text_number(170, g_height - 44, usable_memory_mb, rgb(180, 203, 226));
}

void draw_app_background(const char* title) {
    for (u32 y = 0; y < g_height; ++y) {
        const u8 blue = static_cast<u8>(68 + (y * 52) / g_height);
        rectangle(0, y, g_width, 1, rgb(15, 32, blue));
    }
    rectangle(0, 0, g_width, 68, rgb(16, 23, 38));
    text(32, 25, title, rgb(244, 248, 255), 2);
    text(g_width - 210, 30, "UEFI 64", rgb(130, 205, 255), 1);
}

void draw_diagnostics(u64 usable_memory_mb) {
    draw_app_background("HARDWARE DIAGNOSTICS");
    text(48, 120, g_page_tables_ready ? "KERNEL PAGE TABLES ACTIVE"
                                      : "UEFI PAGE TABLES RETAINED",
         rgb(245, 248, 255), 2);
    text(48, 168, "USABLE MEMORY MB", rgb(180, 203, 226), 1);
    text_number(210, 168, usable_memory_mb, rgb(180, 203, 226));
    text(48, 196, "FRAMEBUFFER", rgb(180, 203, 226), 1);
    text_number(162, 196, g_width, rgb(180, 203, 226));
    text(192, 196, "X", rgb(180, 203, 226), 1);
    text_number(210, 196, g_height, rgb(180, 203, 226));
    text(48, 224, "PS2 KEYBOARD EVENTS", rgb(180, 203, 226), 1);
    text_number(222, 224, g_keyboard_events, rgb(180, 203, 226));
    text(48, 260, "PCI DISPLAY DEVICES", rgb(180, 203, 226), 1);
    text_number(210, 260, g_gpu_count, rgb(180, 203, 226));
    text(48, 288, "USB HOST CONTROLLERS", rgb(180, 203, 226), 1);
    text_number(222, 288, g_usb_host_count, rgb(180, 203, 226));
    text(48, 312, g_page_allocator_ready ? "FREE PHYSICAL PAGES" : "PAGE ALLOCATOR FAILED",
         rgb(180, 203, 226), 1);
    if (g_page_allocator_ready) {
        text_number(180, 312, g_free_pages, rgb(180, 203, 226));
    }
    if (g_gpu_found) {
        text(48, 344, "GPU VENDOR DEVICE", rgb(180, 203, 226), 1);
        text_hex(180, 344, g_gpu_vendor, 4, rgb(180, 203, 226));
        text_hex(216, 344, g_gpu_device, 4, rgb(180, 203, 226));
        text(48, 372, "GPU BAR0", rgb(180, 203, 226), 1);
        if (g_gpu_bar0_valid) {
            text_hex64(126, 372, g_gpu_bar0, rgb(180, 203, 226));
        } else {
            text(126, 372, "UNAVAILABLE", rgb(180, 203, 226), 1);
        }
        text(48, 400,
             g_gpu_sdma_copy_test_passed
                 ? "SDMA COPY+FILL TEST PASSED"
                 : (g_gpu_vm_ready
                        ? "VM RESTORED; SDMA TEST FAILED"
                        : (g_gpu_sdma_microcode_loaded
                               ? "SDMA UCODE LOADED; ENGINE HALTED"
                               : (g_cik_firmware_ready
                                      ? "CIK FIRMWARE READY; GPU NOT STARTED"
                                      : "CIK FIRMWARE UNAVAILABLE; GPU OFF"))),
             rgb(180, 203, 226), 1);
        if (g_gpu_grbm_status_valid) {
            text(48, 424, "GPU GRBM STATUS", rgb(180, 203, 226), 1);
            text_hex(180, 424, g_gpu_grbm_status, 8, rgb(180, 203, 226));
        } else {
            text(48, 424, "GPU MMIO REGISTER NOT READ",
                 rgb(180, 203, 226), 1);
        }
    }
    text(48, g_height - 28, "ESC TO RETURN HOME", rgb(245, 248, 255), 1);
}

void draw_settings() {
    draw_app_background("DISPLAY SETTINGS");
    text(48, 120, "GOP DISPLAY MODE", rgb(245, 248, 255), 2);
    text(48, 184, "WIDTH", rgb(180, 203, 226), 1);
    text_number(110, 184, g_width, rgb(180, 203, 226));
    text(180, 184, "HEIGHT", rgb(180, 203, 226), 1);
    text_number(255, 184, g_height, rgb(180, 203, 226));
    text(48, 224, "SOFTWARE FRAMEBUFFER RENDERING", rgb(180, 203, 226), 1);
    text(48, 252, "GOP MODE SELECTED BY FIRMWARE", rgb(180, 203, 226), 1);
    text(48, g_height - 54, "ESC TO RETURN HOME", rgb(245, 248, 255), 1);
}

void draw_terminal() {
    draw_app_background("FEATHER TERMINAL");
    text(48, 120, "COMMANDS HELP INFO CLEAR DIAG FLIGHT SETTINGS", rgb(245, 248, 255), 1);
    text(48, 172, "COMMAND", rgb(180, 203, 226), 1);
    text(150, 172, g_terminal_line, rgb(245, 248, 255), 1);
    text(48, 212, "OUTPUT", rgb(180, 203, 226), 1);
    text(48, 240, g_terminal_output, rgb(245, 248, 255), 1);
    text(48, g_height - 54, "ENTER RUNS COMMAND  ESC RETURNS HOME",
         rgb(245, 248, 255), 1);
}

void draw_about() {
    draw_app_background("ABOUT FEATHER OS");
    text(48, 120, "LIGHTWEIGHT AS A FEATHER", rgb(245, 248, 255), 2);
    text(48, 184, "UEFI X86 64 KERNEL BRING UP", rgb(180, 203, 226), 1);
    text(48, 212, "BUILT IN FLIGHT GAME TERMINAL DIAGNOSTICS SETTINGS",
         rgb(180, 203, 226), 1);
    text(48, g_height - 54, "ESC TO RETURN HOME", rgb(245, 248, 255), 1);
}

void draw_flight() {
    draw_app_background("FEATHER FLIGHT");
    const u32 ground_y = g_height - 110;
    rectangle(0, ground_y, g_width, 110, rgb(46, 118, 79));
    rectangle(g_width / 2, 220, 92, ground_y - 300, rgb(44, 148, 88));
    rectangle(g_width / 2, ground_y - 170, 92, 170, rgb(44, 148, 88));

    const u32 bird_offset = static_cast<u32>((g_flight_flaps % 6) * 24);
    const u32 bird_y = g_height / 2 > bird_offset
                           ? g_height / 2 - bird_offset
                           : 80;
    rectangle(g_width / 4, bird_y, 42, 32, rgb(255, 208, 74));
    rectangle(g_width / 4 + 30, bird_y + 10, 12, 8, rgb(255, 255, 255));
    text(48, 112, "SPACE TO FLAP", rgb(245, 248, 255), 2);
    text(48, 168, "FLAPS", rgb(180, 203, 226), 1);
    text_number(96, 168, g_flight_flaps, rgb(180, 203, 226));
    text(48, g_height - 54, "ESC TO RETURN HOME", rgb(245, 248, 255), 1);
}

void draw_screen(u64 usable_memory_mb) {
    switch (g_screen) {
    case Screen::Home:
        draw_dashboard(usable_memory_mb);
        break;
    case Screen::Flight:
        draw_flight();
        break;
    case Screen::Diagnostics:
        draw_diagnostics(usable_memory_mb);
        break;
    case Screen::Settings:
        draw_settings();
        break;
    case Screen::Terminal:
        draw_terminal();
        break;
    case Screen::About:
        draw_about();
        break;
    }
}

char keyboard_poll() {
    const u8 controller_status = in8(0x64);
    if ((controller_status & 0x01u) == 0) {
        return '\0';
    }
    if ((controller_status & 0x20u) != 0) {
        in8(0x60);
        return '\0';
    }

    const u8 scancode = in8(0x60);
    if ((scancode & 0x80u) != 0 || scancode == 0xe0 || scancode == 0xe1) {
        return '\0';
    }
    switch (scancode) {
    case 0x01: return '\x1b';
    case 0x02: return '1';
    case 0x03: return '2';
    case 0x04: return '3';
    case 0x05: return '4';
    case 0x06: return '5';
    case 0x07: return '6';
    case 0x08: return '7';
    case 0x09: return '8';
    case 0x0a: return '9';
    case 0x0e: return '\b';
    case 0x10: return 'q';
    case 0x11: return 'w';
    case 0x12: return 'e';
    case 0x13: return 'r';
    case 0x14: return 't';
    case 0x15: return 'y';
    case 0x16: return 'u';
    case 0x17: return 'i';
    case 0x18: return 'o';
    case 0x19: return 'p';
    case 0x1c: return '\n';
    case 0x1e: return 'a';
    case 0x1f: return 's';
    case 0x20: return 'd';
    case 0x21: return 'f';
    case 0x22: return 'g';
    case 0x23: return 'h';
    case 0x24: return 'j';
    case 0x25: return 'k';
    case 0x26: return 'l';
    case 0x2c: return 'z';
    case 0x2d: return 'x';
    case 0x2e: return 'c';
    case 0x2f: return 'v';
    case 0x30: return 'b';
    case 0x31: return 'n';
    case 0x32: return 'm';
    case 0x39: return ' ';
    case 0x0b: return '0';
    default: return '\0';
    }
}

bool terminal_line_equals(const char* command) {
    u32 index = 0;
    while (command[index] != '\0' && index < g_terminal_length &&
           g_terminal_line[index] == command[index]) {
        ++index;
    }
    return command[index] == '\0' && index == g_terminal_length;
}

void run_terminal_command() {
    if (terminal_line_equals("help")) {
        g_terminal_output = "HELP INFO CLEAR DIAG FLIGHT SETTINGS";
    } else if (terminal_line_equals("info")) {
        g_terminal_output = "FEATHER OS UEFI X86 64 KERNEL";
    } else if (terminal_line_equals("clear")) {
        g_terminal_output = "";
    } else if (terminal_line_equals("diag")) {
        g_screen = Screen::Diagnostics;
    } else if (terminal_line_equals("flight")) {
        g_screen = Screen::Flight;
    } else if (terminal_line_equals("settings")) {
        g_screen = Screen::Settings;
    } else {
        g_terminal_output = "UNKNOWN COMMAND";
    }
    g_terminal_length = 0;
    g_terminal_line[0] = '\0';
}

void output_ascii(TextOutput* output, const char* value) {
    if (output == nullptr || output->output_string == nullptr) {
        return;
    }
    u16 buffer[128];
    u32 length = 0;
    while (*value != '\0' && length + 1 < 128) {
        buffer[length++] = static_cast<u8>(*value++);
    }
    buffer[length] = 0;
    output->output_string(output, buffer);
}

bool read_cik_firmware_file(FileProtocol* root, const char* path,
                            FirmwareBlob* firmware) {
    if (root == nullptr || root->open == nullptr || firmware == nullptr) {
        return false;
    }

    u16 wide_path[64]{};
    usize path_length = 0;
    while (path[path_length] != '\0') {
        if (path_length + 1 >= sizeof(wide_path) / sizeof(wide_path[0])) {
            return false;
        }
        wide_path[path_length] = static_cast<u8>(path[path_length]);
        ++path_length;
    }

    FileProtocol* file = nullptr;
    const Status open_status = root->open(root, &file, wide_path, 1, 0);
    if ((open_status & kErrorBit) != 0 || file == nullptr) {
        return false;
    }
    if (file->read == nullptr || file->close == nullptr) {
        if (file->close != nullptr) {
            file->close(file);
        }
        return false;
    }

    usize file_size = sizeof(firmware->bytes);
    const Status read_status =
        file->read(file, &file_size, firmware->bytes);
    const Status close_status = file->close(file);
    if ((read_status & kErrorBit) != 0 ||
        (close_status & kErrorBit) != 0 ||
        file_size < sizeof(u32) || file_size >= sizeof(firmware->bytes) ||
        feather::amdgpu::read_u32_le(firmware->bytes) != file_size) {
        return false;
    }

    firmware->size = file_size;
    return true;
}

bool load_cik_firmware(Handle image_handle, BootServices* boot_services) {
    if (boot_services == nullptr || boot_services->handle_protocol == nullptr) {
        return false;
    }

    void* loaded_image_protocol = nullptr;
    Status status = boot_services->handle_protocol(
        image_handle, &kLoadedImageGuid, &loaded_image_protocol);
    if ((status & kErrorBit) != 0 || loaded_image_protocol == nullptr) {
        return false;
    }
    const LoadedImage* loaded_image =
        static_cast<const LoadedImage*>(loaded_image_protocol);
    if (loaded_image->device_handle == nullptr) {
        return false;
    }

    void* file_system_protocol = nullptr;
    status = boot_services->handle_protocol(
        loaded_image->device_handle, &kSimpleFileSystemGuid,
        &file_system_protocol);
    if ((status & kErrorBit) != 0 || file_system_protocol == nullptr) {
        return false;
    }
    auto* file_system =
        static_cast<SimpleFileSystem*>(file_system_protocol);
    if (file_system->open_volume == nullptr) {
        return false;
    }

    FileProtocol* root = nullptr;
    status = file_system->open_volume(file_system, &root);
    if ((status & kErrorBit) != 0 || root == nullptr || root->close == nullptr) {
        return false;
    }

    g_cik_firmware_loaded_count = 0;
    for (u32 index = 0; index < kCikFirmwareFileCount; ++index) {
        if (!read_cik_firmware_file(
                root, kCikFirmwarePaths[index],
                &g_cik_firmware[index])) {
            root->close(root);
            g_cik_firmware_loaded_count = 0;
            return false;
        }
        ++g_cik_firmware_loaded_count;
    }

    feather::amdgpu::SdmaFirmwareInfo sdma0_info{};
    feather::amdgpu::SdmaFirmwareInfo sdma1_info{};
    if (!feather::amdgpu::parse_sdma_firmware(
            g_cik_firmware[kCikSdma0FirmwareIndex].bytes,
            g_cik_firmware[kCikSdma0FirmwareIndex].size, &sdma0_info) ||
        !feather::amdgpu::parse_sdma_firmware(
            g_cik_firmware[kCikSdma1FirmwareIndex].bytes,
            g_cik_firmware[kCikSdma1FirmwareIndex].size, &sdma1_info)) {
        root->close(root);
        g_cik_firmware_loaded_count = 0;
        return false;
    }

    const Status close_status = root->close(root);
    if ((close_status & kErrorBit) != 0) {
        g_cik_firmware_loaded_count = 0;
        return false;
    }
    g_cik_firmware_ready =
        g_cik_firmware_loaded_count == kCikFirmwareFileCount;
    return g_cik_firmware_ready;
}

bool supported_gop_mode(const GraphicsInfo* info, usize info_size) {
    if (info == nullptr || info_size < sizeof(GraphicsInfo) ||
        info->horizontal_resolution < 640 ||
        info->vertical_resolution < 480 ||
        info->horizontal_resolution > 8192 ||
        info->vertical_resolution > 8192 ||
        info->pixels_per_scan_line < info->horizontal_resolution ||
        info->pixels_per_scan_line > 8192 ||
        (info->pixel_format != kRgbReserved8 &&
         info->pixel_format != kBgrReserved8 &&
         info->pixel_format != kPixelBitMask)) {
        return false;
    }
    return info->pixel_format != kPixelBitMask ||
           (info->pixel_information[0] != 0 &&
            info->pixel_information[1] != 0 &&
            info->pixel_information[2] != 0);
}

Status prefer_full_hd_mode(BootServices* boot_services, TextOutput* console) {
    if (g_graphics->mode == nullptr || g_graphics->mode->info == nullptr) {
        return 2;
    }
    if (g_graphics->query_mode == nullptr || g_graphics->set_mode == nullptr ||
        boot_services->free_pool == nullptr || g_graphics->mode->max_mode == 0) {
        output_ascii(console, "Feather OS UEFI64: GOP mode selection unavailable.\r\n");
        return kSuccess;
    }

    GraphicsMode* current = g_graphics->mode;
    u32 preferred_mode = current->mode;
    u64 current_area = 0;
    u64 preferred_area = 0;
    if (supported_gop_mode(current->info, current->size_of_info)) {
        current_area = static_cast<u64>(current->info->horizontal_resolution) *
                       current->info->vertical_resolution;
        if (current->info->horizontal_resolution <= 1920 &&
            current->info->vertical_resolution <= 1080) {
            preferred_area = current_area;
        }
    }

    for (u32 mode = 0; mode < current->max_mode; ++mode) {
        usize info_size = 0;
        GraphicsInfo* info = nullptr;
        const Status query_status =
            g_graphics->query_mode(g_graphics, mode, &info_size, &info);
        if ((query_status & kErrorBit) == 0 &&
            supported_gop_mode(info, info_size) &&
            info->horizontal_resolution >= 640 &&
            info->vertical_resolution >= 480 &&
            info->horizontal_resolution <= 1920 &&
            info->vertical_resolution <= 1080) {
            const u64 area =
                static_cast<u64>(info->horizontal_resolution) *
                info->vertical_resolution;
            if (area > preferred_area) {
                preferred_area = area;
                preferred_mode = mode;
            }
        }
        if (info != nullptr) {
            const Status free_status = boot_services->free_pool(info);
            if ((free_status & kErrorBit) != 0) {
                output_ascii(console, "Feather OS UEFI64: could not release GOP mode data.\r\n");
                return free_status;
            }
        }
    }

    if (preferred_mode != current->mode && preferred_area > current_area) {
        const Status set_status = g_graphics->set_mode(g_graphics, preferred_mode);
        if ((set_status & kErrorBit) != 0) {
            output_ascii(console, "Feather OS UEFI64: GOP mode switch failed; using current mode.\r\n");
        }
    }
    return kSuccess;
}

Status enter_kernel(Handle image_handle, SystemTable* system_table) {
    BootServices* boot_services = system_table->boot_services;
    if (boot_services->get_memory_map == nullptr ||
        boot_services->allocate_pool == nullptr ||
        boot_services->free_pool == nullptr ||
        boot_services->exit_boot_services == nullptr) {
        output_ascii(system_table->console_out,
                     "Feather OS UEFI64: required boot services unavailable.\r\n");
        return kInvalidParameter;
    }

    usize map_capacity = 0;
    usize map_key = 0;
    usize descriptor_size = 0;
    u32 descriptor_version = 0;
    Status status = boot_services->get_memory_map(
        &map_capacity, nullptr, &map_key, &descriptor_size, &descriptor_version);
    if (status != kBufferTooSmall ||
        map_capacity > ~static_cast<usize>(0) - kMemoryMapSlack) {
        output_ascii(system_table->console_out,
                     "Feather OS UEFI64: could not size the memory map.\r\n");
        return (status & kErrorBit) != 0 ? status : kInvalidParameter;
    }
    map_capacity += kMemoryMapSlack;

    void* map_buffer = nullptr;
    status = boot_services->allocate_pool(kLoaderData, map_capacity, &map_buffer);
    if ((status & kErrorBit) != 0 || map_buffer == nullptr) {
        output_ascii(system_table->console_out,
                     "Feather OS UEFI64: could not allocate memory map storage.\r\n");
        return (status & kErrorBit) != 0 ? status : kInvalidParameter;
    }

    for (u32 attempt = 0; attempt < kMemoryMapAttempts; ++attempt) {
        usize map_size = map_capacity;
        status = boot_services->get_memory_map(
            &map_size, map_buffer, &map_key, &descriptor_size, &descriptor_version);
        if (status == kBufferTooSmall) {
            const Status free_status = boot_services->free_pool(map_buffer);
            if ((free_status & kErrorBit) != 0 ||
                map_size > ~static_cast<usize>(0) - kMemoryMapSlack) {
                output_ascii(system_table->console_out,
                             "Feather OS UEFI64: could not resize memory map storage.\r\n");
                return (free_status & kErrorBit) != 0 ? free_status : kInvalidParameter;
            }
            map_capacity = map_size + kMemoryMapSlack;
            map_buffer = nullptr;
            status = boot_services->allocate_pool(kLoaderData, map_capacity, &map_buffer);
            if ((status & kErrorBit) != 0 || map_buffer == nullptr) {
                output_ascii(system_table->console_out,
                             "Feather OS UEFI64: could not allocate memory map storage.\r\n");
                return (status & kErrorBit) != 0 ? status : kInvalidParameter;
            }
            continue;
        }
        if ((status & kErrorBit) != 0 || descriptor_size < sizeof(MemoryDescriptor)) {
            boot_services->free_pool(map_buffer);
            output_ascii(system_table->console_out,
                         "Feather OS UEFI64: could not read the memory map.\r\n");
            return (status & kErrorBit) != 0 ? status : kInvalidParameter;
        }

        g_memory_map = map_buffer;
        g_memory_map_size = map_size;
        g_memory_descriptor_size = descriptor_size;
        status = boot_services->exit_boot_services(image_handle, map_key);
        if ((status & kErrorBit) == 0) {
            asm volatile("cli" : : : "memory");
            return kSuccess;
        }
        if (status != kInvalidParameter) {
            boot_services->free_pool(map_buffer);
            output_ascii(system_table->console_out,
                         "Feather OS UEFI64: ExitBootServices failed.\r\n");
            return status;
        }
    }

    boot_services->free_pool(map_buffer);
    output_ascii(system_table->console_out,
                 "Feather OS UEFI64: memory map changed during handoff.\r\n");
    return status;
}

u64 usable_memory_megabytes() {
    if (g_memory_map == nullptr ||
        g_memory_descriptor_size < sizeof(MemoryDescriptor) ||
        g_memory_map_size < g_memory_descriptor_size) {
        return 0;
    }

    u64 total_pages = 0;
    const u8* descriptor = static_cast<const u8*>(g_memory_map);
    for (usize offset = 0;
         offset <= g_memory_map_size - g_memory_descriptor_size;
         offset += g_memory_descriptor_size) {
        const MemoryDescriptor* entry =
            reinterpret_cast<const MemoryDescriptor*>(descriptor + offset);
        if (entry->type == 7) {
            total_pages += entry->number_of_pages;
        }
    }
    return total_pages / 256;
}

bool initialize_page_allocator() {
    if (g_memory_map == nullptr ||
        g_memory_descriptor_size < sizeof(MemoryDescriptor) ||
        g_memory_map_size < g_memory_descriptor_size) {
        return false;
    }

    const u8* descriptor = static_cast<const u8*>(g_memory_map);
    for (usize offset = 0;
         offset <= g_memory_map_size - g_memory_descriptor_size;
         offset += g_memory_descriptor_size) {
        const MemoryDescriptor* entry =
            reinterpret_cast<const MemoryDescriptor*>(descriptor + offset);
        if (entry->type != 7 || entry->number_of_pages == 0 ||
            entry->number_of_pages >
                (~static_cast<u64>(0) - entry->physical_start) / kPageSize) {
            continue;
        }

        u64 start = entry->physical_start;
        const u64 end = start + entry->number_of_pages * kPageSize;
        if (start < kMinimumPageAddress) {
            start = kMinimumPageAddress;
        }
        if (start > ~static_cast<u64>(0) - (kPageSize - 1)) {
            continue;
        }
        start = (start + kPageSize - 1) & ~(kPageSize - 1);
        if (start >= end) {
            continue;
        }
        if (g_page_range_count == kMaximumPageRanges) {
            return false;
        }

        g_page_ranges[g_page_range_count++] = {start, end};
        g_free_pages += (end - start) / kPageSize;
    }
    return g_page_range_count != 0;
}

[[maybe_unused]] u64 allocate_contiguous_pages(u64 page_count,
                                               u64 maximum_address) {
    if (!g_page_allocator_ready) {
        return 0;
    }

    return feather::memory::allocate_contiguous_pages(
        g_page_ranges, g_page_range_count, page_count, maximum_address,
        &g_free_pages);
}

bool range_below_identity_limit(u64 base, u64 length) {
    return base < feather::x86_64::kIdentityMapLimit &&
           length <= feather::x86_64::kIdentityMapLimit - base;
}

bool uncached_pat_available() {
    u32 eax = 1;
    u32 ebx;
    u32 ecx;
    u32 edx;
    asm volatile("cpuid"
                 : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    if ((edx & (1u << 16)) == 0) {
        return false;
    }

    u32 pat_low;
    u32 pat_high;
    asm volatile("rdmsr"
                 : "=a"(pat_low), "=d"(pat_high)
                 : "c"(0x277u));
    const u64 pat = (static_cast<u64>(pat_high) << 32) | pat_low;
    return ((pat >> 24) & 0xffu) == 0;
}

bool install_identity_page_tables() {
    u64 stack_pointer;
    u64 cr4;
    asm volatile("mov %%rsp, %0" : "=r"(stack_pointer));
    asm volatile("mov %%cr4, %0" : "=r"(cr4));
    const u64 memory_map_address =
        reinterpret_cast<u64>(g_memory_map);
    const u64 framebuffer_address =
        g_graphics->mode->framebuffer_base;
    const u64 framebuffer_bytes =
        static_cast<u64>(g_stride) * g_height * sizeof(u32);
    const u64 code_address =
        reinterpret_cast<u64>(&install_identity_page_tables);
    const u64 page_table_storage =
        g_identity_map.storage_address();
    const u64 firmware_address =
        reinterpret_cast<u64>(g_cik_firmware);

    if (!range_below_identity_limit(stack_pointer - 1, 1) ||
        (cr4 & (1ull << 5)) == 0 || (cr4 & (1ull << 12)) != 0 ||
        !range_below_identity_limit(memory_map_address, g_memory_map_size) ||
        !range_below_identity_limit(framebuffer_address, framebuffer_bytes) ||
        !range_below_identity_limit(code_address, 1) ||
        !range_below_identity_limit(page_table_storage,
                                    sizeof(g_identity_map)) ||
        !range_below_identity_limit(firmware_address,
                                    sizeof(g_cik_firmware)) ||
        !uncached_pat_available() || !g_identity_map.initialize()) {
        return false;
    }

    if (!g_identity_map.map_uncached_range(framebuffer_address,
                                          framebuffer_bytes)) {
        return false;
    }

    const u8* descriptor_bytes = static_cast<const u8*>(g_memory_map);
    for (usize offset = 0;
         offset <= g_memory_map_size - g_memory_descriptor_size;
         offset += g_memory_descriptor_size) {
        const MemoryDescriptor* entry =
            reinterpret_cast<const MemoryDescriptor*>(descriptor_bytes + offset);
        if ((entry->type != 11 && entry->type != 12) ||
            entry->number_of_pages == 0 ||
            entry->physical_start >=
                feather::x86_64::kIdentityMapLimit) {
            continue;
        }
        if (entry->number_of_pages >
            (~static_cast<u64>(0) - entry->physical_start) / kPageSize) {
            return false;
        }

        const u64 available =
            feather::x86_64::kIdentityMapLimit - entry->physical_start;
        const u64 descriptor_bytes_count =
            entry->number_of_pages * kPageSize;
        const u64 mapped_bytes =
            descriptor_bytes_count < available ? descriptor_bytes_count
                                               : available;
        if (!g_identity_map.map_uncached_range(entry->physical_start,
                                               mapped_bytes)) {
            return false;
        }
    }

    if (g_gpu_found && g_gpu_vendor == 0x1002u && g_gpu_bar0_valid &&
        range_below_identity_limit(g_gpu_bar0, kGpuMmioProbeBytes)) {
        if (!g_identity_map.map_uncached_range(g_gpu_bar0,
                                               kGpuMmioProbeBytes)) {
            return false;
        }
    }

    const u64 root = g_identity_map.root_address();
    if ((root & (kPageSize - 1)) != 0 ||
        !range_below_identity_limit(root, kPageSize)) {
        return false;
    }
    asm volatile("mov %0, %%cr3" : : "r"(root) : "memory");
    return true;
}

void probe_amd_grbm_status() {
    if (!g_page_tables_ready || !g_gpu_found ||
        g_gpu_vendor != 0x1002u || g_gpu_device != 0x9852u ||
        !g_gpu_bar0_valid ||
        !range_below_identity_limit(g_gpu_bar0 + kGrbmStatusRegisterOffset,
                                    sizeof(u32)) ||
        !g_identity_map.is_uncached(g_gpu_bar0 + kGrbmStatusRegisterOffset)) {
        return;
    }

    const volatile u32* status_register =
        reinterpret_cast<const volatile u32*>(
            g_gpu_bar0 + kGrbmStatusRegisterOffset);
    g_gpu_grbm_status = *status_register;
    g_gpu_grbm_status_valid = true;
}

bool upload_sdma_microcode_instance(volatile u32* registers,
                                    const FirmwareBlob& firmware,
                                    u32 ucode_address_register,
                                    u32 ucode_data_register,
                                    u32 control_register) {
    feather::amdgpu::SdmaFirmwareInfo info{};
    if (registers == nullptr ||
        !feather::amdgpu::parse_sdma_firmware(
            firmware.bytes, firmware.size, &info) ||
        ucode_address_register >= kGpuMmioRegisterCount ||
        ucode_data_register >= kGpuMmioRegisterCount ||
        control_register >= kGpuMmioRegisterCount) {
        return false;
    }

    registers[control_register] |= kSdmaControlHalt;
    asm volatile("mfence" : : : "memory");
    registers[ucode_address_register] = 0;
    const u32 word_count = info.payload_size / sizeof(u32);
    for (u32 word = 0; word < word_count; ++word) {
        const u32 value = feather::amdgpu::read_u32_le(
            firmware.bytes + info.payload_offset + word * sizeof(u32));
        registers[ucode_data_register] = value;
    }
    registers[ucode_address_register] = info.version;
    asm volatile("mfence" : : : "memory");
    return (registers[control_register] & kSdmaControlHalt) != 0;
}

bool load_amd_sdma_microcode() {
    if (!g_page_tables_ready || !g_gpu_grbm_status_valid ||
        !g_cik_firmware_ready || !g_gpu_found ||
        g_gpu_vendor != 0x1002u || g_gpu_device != 0x9852u ||
        !g_gpu_bar0_valid ||
        !range_below_identity_limit(g_gpu_bar0, kGpuMmioProbeBytes) ||
        !g_identity_map.is_uncached(
            g_gpu_bar0 + static_cast<u64>(kSdma0ControlRegister) * sizeof(u32)) ||
        !g_identity_map.is_uncached(
            g_gpu_bar0 + static_cast<u64>(kSdma1UcodeDataRegister) * sizeof(u32))) {
        return false;
    }

    auto* registers = reinterpret_cast<volatile u32*>(g_gpu_bar0);
    const bool sdma0_loaded = upload_sdma_microcode_instance(
        registers, g_cik_firmware[kCikSdma0FirmwareIndex],
        kSdma0UcodeAddressRegister, kSdma0UcodeDataRegister,
        kSdma0ControlRegister);
    const bool sdma1_loaded = upload_sdma_microcode_instance(
        registers, g_cik_firmware[kCikSdma1FirmwareIndex],
        kSdma1UcodeAddressRegister, kSdma1UcodeDataRegister,
        kSdma1ControlRegister);
    return sdma0_loaded && sdma1_loaded;
}

struct CikGpuVmState {
    u32 aperture_low;
    u32 aperture_high;
    u32 aperture_default;
    u32 agp_base;
    u32 agp_top;
    u32 agp_bottom;
    u32 l1_control;
    u32 l2_control;
    u32 l2_control3;
    u32 context_control;
    u32 context_control2;
    u32 context_fault_default;
    u32 context_page_table_base;
    u32 context_page_table_start;
    u32 context_page_table_end;
    u32 srbm_control;
    u32 sdma_virtual_address;
    u32 sdma_aperture_control;
};

CikGpuVmState save_cik_gpu_vm_state(volatile u32* registers) {
    CikGpuVmState state{
        registers[kMcVmSystemApertureLowRegister],
        registers[kMcVmSystemApertureHighRegister],
        registers[kMcVmSystemApertureDefaultRegister],
        registers[kMcVmAgpBaseRegister],
        registers[kMcVmAgpTopRegister],
        registers[kMcVmAgpBottomRegister],
        registers[kMcVmL1TlbControlRegister],
        registers[kVmL2ControlRegister],
        registers[kVmL2Control3Register],
        registers[kVmContext0ControlRegister],
        registers[kVmContext0Control2Register],
        registers[kVmContext0FaultDefaultRegister],
        registers[kVmContext0PageTableBaseRegister],
        registers[kVmContext0PageTableStartRegister],
        registers[kVmContext0PageTableEndRegister],
        registers[kSrbmGraphicsControlRegister],
        0,
        0,
    };

    registers[kSrbmGraphicsControlRegister] = 0;
    state.sdma_virtual_address = registers[kSdma0VirtualAddressRegister];
    state.sdma_aperture_control = registers[kSdma0ApertureControlRegister];
    registers[kSrbmGraphicsControlRegister] = state.srbm_control;
    return state;
}

void restore_cik_gpu_vm_state(volatile u32* registers,
                              const CikGpuVmState& state) {
    registers[kSrbmGraphicsControlRegister] = 0;
    registers[kVmContext0ControlRegister] = state.context_control & ~1u;
    registers[kVmContext0PageTableStartRegister] =
        state.context_page_table_start;
    registers[kVmContext0PageTableEndRegister] =
        state.context_page_table_end;
    registers[kVmContext0PageTableBaseRegister] =
        state.context_page_table_base;
    registers[kVmContext0FaultDefaultRegister] =
        state.context_fault_default;
    registers[kVmContext0Control2Register] = state.context_control2;
    registers[kMcVmSystemApertureLowRegister] = state.aperture_low;
    registers[kMcVmSystemApertureHighRegister] = state.aperture_high;
    registers[kMcVmSystemApertureDefaultRegister] = state.aperture_default;
    registers[kMcVmAgpBaseRegister] = state.agp_base;
    registers[kMcVmAgpTopRegister] = state.agp_top;
    registers[kMcVmAgpBottomRegister] = state.agp_bottom;
    registers[kMcVmL1TlbControlRegister] = state.l1_control;
    registers[kVmL2ControlRegister] = state.l2_control;
    registers[kVmL2Control3Register] = state.l2_control3;
    registers[kVmContext0ControlRegister] = state.context_control;
    registers[kVmInvalidateRequestRegister] = 1;
    const u32 invalidate_response =
        registers[kVmInvalidateResponseRegister];
    static_cast<void>(invalidate_response);
    registers[kSdma0VirtualAddressRegister] = state.sdma_virtual_address;
    registers[kSdma0ApertureControlRegister] = state.sdma_aperture_control;
    registers[kSrbmGraphicsControlRegister] = state.srbm_control;
    asm volatile("mfence" : : : "memory");
}

bool select_cik_gart_start(u64 vram_start, u64 vram_end, u64* gart_start) {
    constexpr u64 kGpuAddressLimit = 1ull << 32;
    if (gart_start == nullptr || vram_end < vram_start ||
        vram_end >= kGpuAddressLimit) {
        return false;
    }

    if (vram_start < kCikGartBytes) {
        return false;
    }
    *gart_start = 0;
    return true;
}

void halt_cik_sdma0(volatile u32* registers) {
    registers[kSdma0RingControlRegister] &= ~1u;
    registers[kSdma0IndirectBufferControlRegister] = 0;
    registers[kSdma0ControlRegister] |= kSdmaControlHalt;
    asm volatile("mfence" : : : "memory");
}

bool initialize_cik_vm(volatile u32* registers, u64 page_table_address,
                       u64 scratch_gpu_address, u64 gart_start,
                       u64 gart_end, u64 vram_start, u64 vram_end) {
    if (registers == nullptr ||
        !range_below_identity_limit(g_gpu_bar0, kGpuMmioProbeBytes) ||
        gart_end < gart_start || gart_end >= (1ull << 32) ||
        (gart_start & 0xffffffffu) != 0 ||
        (gart_end - gart_start + 1) != kCikGartBytes ||
        page_table_address >= (1ull << 32) ||
        (page_table_address & (kPageSize - 1)) != 0 ||
        scratch_gpu_address < gart_start || scratch_gpu_address > gart_end ||
        vram_end < vram_start) {
        return false;
    }

    const u64 aperture_low = vram_start >> 12;
    const u64 aperture_high = vram_end >> 12;
    if (aperture_high > 0xffffffffu) {
        return false;
    }

    registers[kMcVmSystemApertureLowRegister] =
        static_cast<u32>(aperture_low);
    registers[kMcVmSystemApertureHighRegister] =
        static_cast<u32>(aperture_high);
    registers[kMcVmSystemApertureDefaultRegister] =
        static_cast<u32>(scratch_gpu_address >> 12);
    registers[kMcVmAgpBaseRegister] = 0;
    registers[kMcVmAgpBottomRegister] = static_cast<u32>(gart_start >> 22);
    registers[kMcVmAgpTopRegister] = static_cast<u32>(gart_end >> 22);

    u32 l1 = registers[kMcVmL1TlbControlRegister];
    l1 = (l1 & ~(0x20u | 0x18u | 0x40u)) |
         0x1u | 0x2u | (3u << 3) | 0x40u;
    registers[kMcVmL1TlbControlRegister] = l1;

    u32 l2 = registers[kVmL2ControlRegister];
    l2 = (l2 & ~(0x38000u | 0x180000u)) |
         0x1u | 0x2u | 0x200u | 0x400u | 0x800u |
         (7u << 15) | (1u << 19);
    registers[kVmL2ControlRegister] = l2;
    registers[kVmL2Control2Register] = 0x3u;

    constexpr u32 kCikFragmentSize = 9;
    constexpr u32 kL2BankSelectMask = 0x3fu;
    constexpr u32 kL2BigKFragmentMask = 0xf8000u;
    constexpr u32 kL2BigKAssociativity = 1u << 20;
    u32 l2_control3 = registers[kVmL2Control3Register];
    l2_control3 &= ~(kL2BankSelectMask | kL2BigKFragmentMask);
    l2_control3 |= kCikFragmentSize |
                   (kCikFragmentSize << 15) | kL2BigKAssociativity;
    registers[kVmL2Control3Register] = l2_control3;

    registers[kVmContext0PageTableStartRegister] =
        static_cast<u32>(gart_start >> 12);
    registers[kVmContext0PageTableEndRegister] =
        static_cast<u32>(gart_end >> 12);
    registers[kVmContext0PageTableBaseRegister] =
        static_cast<u32>(page_table_address >> 12);
    registers[kVmContext0FaultDefaultRegister] =
        static_cast<u32>(scratch_gpu_address >> 12);
    registers[kVmContext0Control2Register] = 0;
    u32 context_control = registers[kVmContext0ControlRegister];
    context_control = (context_control & ~0x6u) | 0x11u;
    registers[kVmContext0ControlRegister] = context_control;
    asm volatile("mfence" : : : "memory");

    registers[kVmInvalidateRequestRegister] = 1;
    asm volatile("mfence" : : : "memory");
    const u32 invalidate_response =
        registers[kVmInvalidateResponseRegister];
    static_cast<void>(invalidate_response);
    asm volatile("mfence" : : : "memory");
    return true;
}

bool run_cik_sdma_copy_test() {
    if (!g_gpu_sdma_microcode_loaded || !g_page_allocator_ready ||
        !g_page_tables_ready || !g_gpu_grbm_status_valid ||
        !g_gpu_found || g_gpu_vendor != 0x1002u ||
        g_gpu_device != 0x9852u || !g_gpu_bar0_valid ||
        !range_below_identity_limit(g_gpu_bar0, kGpuMmioProbeBytes) ||
        !g_identity_map.is_uncached(g_gpu_bar0)) {
        return false;
    }

    constexpr u64 kPageTablePages =
        feather::amdgpu::kCikFlatPageCount * sizeof(u64) / kPageSize;
    constexpr u64 kGpuBufferPages = 5;
    const u64 page_table_address =
        allocate_contiguous_pages(kPageTablePages, 0xffffffffu);
    const u64 buffer_address =
        allocate_contiguous_pages(kGpuBufferPages, 0xffffffffu);
    if (page_table_address == 0 || buffer_address == 0 ||
        !range_below_identity_limit(page_table_address,
                                    kPageTablePages * kPageSize) ||
        !range_below_identity_limit(buffer_address,
                                    kGpuBufferPages * kPageSize)) {
        return false;
    }

    const u32 framebuffer_location =
        reinterpret_cast<volatile u32*>(g_gpu_bar0)
            [kMcVmFramebufferLocationRegister];
    const u64 vram_start =
        static_cast<u64>(framebuffer_location & 0xffffu) << 24;
    const u64 vram_end =
        (static_cast<u64>(framebuffer_location >> 16) << 24) | 0xffffffu;
    u64 gart_start = 0;
    if (vram_end < vram_start ||
        !select_cik_gart_start(vram_start, vram_end, &gart_start) ||
        gart_start > (1ull << 32) - kCikGartBytes) {
        return false;
    }
    const u64 gart_end = gart_start + kCikGartBytes - 1;
    const u64 buffer_gpu_start =
        gart_start + kCikGpuBufferVirtualOffset;
    const u64 ring_gpu_address = buffer_gpu_start;
    const u64 read_pointer_gpu_address = buffer_gpu_start + kPageSize;
    const u64 source_gpu_address = buffer_gpu_start + 2 * kPageSize;
    const u64 destination_gpu_address = buffer_gpu_start + 3 * kPageSize;
    const u64 scratch_gpu_address = buffer_gpu_start + 4 * kPageSize;

    auto* page_table = reinterpret_cast<u64*>(page_table_address);
    const usize page_table_bytes =
        static_cast<usize>(kPageTablePages * kPageSize);
    for (usize offset = 0; offset < page_table_bytes; offset += sizeof(u64)) {
        page_table[offset / sizeof(u64)] = 0;
    }

    for (u64 page = 0; page < kGpuBufferPages; ++page) {
        if (!feather::amdgpu::map_cik_system_page(
                page_table, feather::amdgpu::kCikFlatPageCount,
                buffer_gpu_start + page * kPageSize,
                buffer_address + page * kPageSize)) {
            return false;
        }
    }

    auto* buffers = reinterpret_cast<u32*>(buffer_address);
    for (u32 index = 0; index < kSdmaRingDwords; ++index) {
        buffers[index] = 0;
    }
    auto* source = reinterpret_cast<u32*>(buffer_address + 2 * kPageSize);
    auto* destination =
        reinterpret_cast<u32*>(buffer_address + 3 * kPageSize);
    auto* fence = reinterpret_cast<volatile u32*>(
        buffer_address + 4 * kPageSize);
    constexpr u32 kCopyPattern[kSdmaCopyBytes / sizeof(u32)] = {
        0x46544852u, 0x43494b31u, 0x13579bdfu, 0x2468ace0u};
    for (u32 index = 0; index < kSdmaCopyBytes / sizeof(u32); ++index) {
        source[index] = kCopyPattern[index];
        destination[index] = 0;
        destination[kSdmaCopyBytes / sizeof(u32) + index] = 0;
    }
    *fence = 0;

    auto* ring = reinterpret_cast<u32*>(buffer_address);
    if (!feather::amdgpu::encode_cik_sdma_copy(
            ring, kSdmaRingDwords, source_gpu_address,
            destination_gpu_address, kSdmaCopyBytes) ||
        !feather::amdgpu::encode_cik_sdma_fill(
            ring + feather::amdgpu::kCikSdmaCopyPacketDwords,
            kSdmaRingDwords - feather::amdgpu::kCikSdmaCopyPacketDwords,
            destination_gpu_address + kSdmaCopyBytes, kSdmaFillValue,
            kSdmaFillBytes) ||
        !feather::amdgpu::encode_cik_sdma_fence(
            ring + feather::amdgpu::kCikSdmaCopyPacketDwords +
                feather::amdgpu::kCikSdmaFillPacketDwords,
            kSdmaRingDwords -
                feather::amdgpu::kCikSdmaCopyPacketDwords -
                feather::amdgpu::kCikSdmaFillPacketDwords,
            scratch_gpu_address, kSdmaFenceValue)) {
        return false;
    }
    asm volatile("mfence" : : : "memory");

    auto* registers = reinterpret_cast<volatile u32*>(g_gpu_bar0);
    const CikGpuVmState original_state = save_cik_gpu_vm_state(registers);
    halt_cik_sdma0(registers);
    if (!initialize_cik_vm(registers, page_table_address,
                           scratch_gpu_address, gart_start, gart_end,
                           vram_start, vram_end)) {
        return false;
    }
    g_gpu_vm_ready = true;

    registers[kSrbmGraphicsControlRegister] = 0;
    registers[kSdma0VirtualAddressRegister] = 0;
    registers[kSdma0ApertureControlRegister] = 0;
    registers[kSdma0RingReadPointerRegister] = 0;
    registers[kSdma0RingWritePointerRegister] = 0;
    registers[kSdma0RingReadPointerAddressHighRegister] =
        static_cast<u32>(read_pointer_gpu_address >> 32);
    registers[kSdma0RingReadPointerAddressLowRegister] =
        static_cast<u32>(read_pointer_gpu_address & 0xfffffffcu);
    registers[kSdma0RingBaseRegister] =
        static_cast<u32>(ring_gpu_address >> 8);
    registers[kSdma0RingBaseHighRegister] =
        static_cast<u32>(ring_gpu_address >> 40);

    u32 ring_control = (kSdmaRingSizeField << 1) | 0x1000u;
    registers[kSdma0RingControlRegister] = ring_control;
    registers[kSdma0IndirectBufferControlRegister] = 1;
    registers[kSdma0RingControlRegister] = ring_control | 1u;
    u32 sdma_control = registers[kSdma0ControlRegister];
    registers[kSdma0ControlRegister] = sdma_control & ~kSdmaControlHalt;
    asm volatile("mfence" : : : "memory");
    registers[kSdma0RingWritePointerRegister] =
        (feather::amdgpu::kCikSdmaCopyPacketDwords +
         feather::amdgpu::kCikSdmaFillPacketDwords +
         feather::amdgpu::kCikSdmaFencePacketDwords) * sizeof(u32);

    bool fence_signaled = false;
    for (u32 wait = 0; wait < kGpuWaitIterations; ++wait) {
        if (*fence == kSdmaFenceValue) {
            fence_signaled = true;
            break;
        }
        asm volatile("pause");
    }
    asm volatile("mfence" : : : "memory");
    bool copy_matches = true;
    for (u32 index = 0; index < kSdmaCopyBytes / sizeof(u32); ++index) {
        if (destination[index] != kCopyPattern[index]) {
            copy_matches = false;
        }
    }
    for (u32 index = 0; index < kSdmaFillBytes / sizeof(u32); ++index) {
        if (destination[kSdmaCopyBytes / sizeof(u32) + index] !=
            kSdmaFillValue) {
            copy_matches = false;
        }
    }
    halt_cik_sdma0(registers);
    restore_cik_gpu_vm_state(registers, original_state);
    return fence_signaled && copy_matches;
}

} // namespace

extern "C" Status EFIAPI efi_main(Handle image_handle, SystemTable* system_table) {
    if (system_table == nullptr || system_table->boot_services == nullptr) {
        return 1;
    }

    void* protocol = nullptr;
    Status status = system_table->boot_services->locate_protocol(
        &kGraphicsOutputGuid, nullptr, &protocol);
    if ((status & kErrorBit) != 0 || protocol == nullptr) {
        output_ascii(system_table->console_out, "Feather OS UEFI64: GOP unavailable.\r\n");
        return status;
    }
    g_graphics = static_cast<GraphicsOutput*>(protocol);
    if (g_graphics->mode == nullptr || g_graphics->mode->info == nullptr) {
        output_ascii(system_table->console_out, "Feather OS UEFI64: unsupported GOP mode.\r\n");
        return 2;
    }

    status = prefer_full_hd_mode(system_table->boot_services, system_table->console_out);
    if ((status & kErrorBit) != 0) {
        return status;
    }
    GraphicsInfo* info = g_graphics->mode->info;
    if (!supported_gop_mode(info, g_graphics->mode->size_of_info)) {
        output_ascii(system_table->console_out, "Feather OS UEFI64: unsupported GOP mode.\r\n");
        return 2;
    }
    g_width = info->horizontal_resolution;
    g_height = info->vertical_resolution;
    g_stride = info->pixels_per_scan_line;
    g_pixel_format = info->pixel_format;
    g_red_mask = info->pixel_information[0];
    g_green_mask = info->pixel_information[1];
    g_blue_mask = info->pixel_information[2];
    g_pixels = reinterpret_cast<volatile u32*>(
        static_cast<usize>(g_graphics->mode->framebuffer_base));
    if (g_width < 640 || g_height < 480 || g_width > 8192 ||
        g_height > 8192 || g_stride < g_width || g_stride > 8192 ||
        g_graphics->mode->framebuffer_base == 0) {
        output_ascii(system_table->console_out, "Feather OS UEFI64: invalid GOP framebuffer.\r\n");
        return 3;
    }
    const u64 required_framebuffer_size =
        static_cast<u64>(g_stride) * g_height * sizeof(u32);
    if (g_graphics->mode->framebuffer_size < required_framebuffer_size ||
        (g_pixel_format == kPixelBitMask &&
         (g_red_mask == 0 || g_green_mask == 0 || g_blue_mask == 0))) {
        output_ascii(system_table->console_out, "Feather OS UEFI64: invalid GOP framebuffer.\r\n");
        return 3;
    }

    if (load_cik_firmware(image_handle, system_table->boot_services)) {
        output_ascii(system_table->console_out,
                     "Feather OS UEFI64: CIK firmware verified; waiting for PCI probe.\r\n");
    } else {
        output_ascii(system_table->console_out,
                     "Feather OS UEFI64: CIK firmware unavailable; GPU acceleration disabled.\r\n");
    }

    status = enter_kernel(image_handle, system_table);
    if ((status & kErrorBit) != 0) {
        return status;
    }

    probe_pci_devices();
    g_page_allocator_ready = initialize_page_allocator();
    g_page_tables_ready = install_identity_page_tables();
    probe_amd_grbm_status();
    g_gpu_sdma_microcode_loaded = load_amd_sdma_microcode();
    g_gpu_sdma_copy_test_passed = run_cik_sdma_copy_test();
    const u64 usable_memory_mb = usable_memory_megabytes();
    draw_screen(usable_memory_mb);
    for (;;) {
        const char key = keyboard_poll();
        if (key != '\0') {
            ++g_keyboard_events;
            bool redraw = false;
            if (g_screen == Screen::Home) {
                if (key == '1' || key == 'g') {
                    g_screen = Screen::Flight;
                    redraw = true;
                } else if (key == '2' || key == 'd') {
                    g_screen = Screen::Diagnostics;
                    redraw = true;
                } else if (key == '3' || key == 's') {
                    g_screen = Screen::Settings;
                    redraw = true;
                } else if (key == '4' || key == 't') {
                    g_screen = Screen::Terminal;
                    redraw = true;
                } else if (key == '5' || key == 'a') {
                    g_screen = Screen::About;
                    redraw = true;
                }
            } else if (g_screen == Screen::Terminal) {
                if (key == '\x1b') {
                    g_screen = Screen::Home;
                    redraw = true;
                } else if (key == '\n') {
                    run_terminal_command();
                    redraw = true;
                } else if (key == '\b') {
                    if (g_terminal_length > 0) {
                        g_terminal_line[--g_terminal_length] = '\0';
                        redraw = true;
                    }
                } else if ((key >= 'a' && key <= 'z') ||
                           (key >= '0' && key <= '9') || key == ' ') {
                    if (g_terminal_length + 1 < sizeof(g_terminal_line)) {
                        g_terminal_line[g_terminal_length++] = key;
                        g_terminal_line[g_terminal_length] = '\0';
                        redraw = true;
                    }
                }
            } else if (g_screen == Screen::Flight && key == ' ') {
                ++g_flight_flaps;
                redraw = true;
            } else if (key == '\x1b') {
                g_screen = Screen::Home;
                redraw = true;
            }
            if (redraw) {
                draw_screen(usable_memory_mb);
            }
        }
        asm volatile("pause");
    }
}
