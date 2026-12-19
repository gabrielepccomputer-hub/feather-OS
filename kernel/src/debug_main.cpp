#include <feather/debug_pci.hpp>

using feather_debug::u8;
using feather_debug::u16;
using feather_debug::u32;
using u64 = unsigned long long;

namespace {

constexpr u32 kMultibootV1Magic = 0x2badb002;
constexpr u32 kMultibootFramebufferFlag = 1u << 12;
constexpr u32 kVgaColumns = 80;
constexpr u32 kVgaRows = 25;
constexpr u32 kVgaCells = kVgaColumns * kVgaRows;
constexpr u8 kVgaAttribute = 0x0f;
volatile u16* const kVgaMemory = reinterpret_cast<volatile u16*>(0xb8000);

struct __attribute__((packed)) MultibootInfo {
    u32 flags;
    u32 lower_memory_kib;
    u32 upper_memory_kib;
    u32 boot_device;
    u32 command_line;
    u32 modules_count;
    u32 modules_address;
    u32 symbols[4];
    u32 memory_map_length;
    u32 memory_map_address;
    u32 drives_length;
    u32 drives_address;
    u32 config_table;
    u32 boot_loader_name;
    u32 apm_table;
    u32 vbe_control_info;
    u32 vbe_mode_info;
    u16 vbe_mode;
    u16 vbe_interface_segment;
    u16 vbe_interface_offset;
    u16 vbe_interface_length;
    u64 framebuffer_address;
    u32 framebuffer_pitch;
    u32 framebuffer_width;
    u32 framebuffer_height;
    u8 framebuffer_bpp;
    u8 framebuffer_type;
    u8 red_field_position;
    u8 red_mask_size;
    u8 green_field_position;
    u8 green_mask_size;
    u8 blue_field_position;
    u8 blue_mask_size;
};

static_assert(__builtin_offsetof(MultibootInfo, framebuffer_address) == 88);
static_assert(__builtin_offsetof(MultibootInfo, framebuffer_bpp) == 108);
static_assert(__builtin_offsetof(MultibootInfo, red_field_position) == 110);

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

constexpr u8 kPalette[16][3] = {
    {0, 0, 0},       {0, 0, 170},     {0, 170, 0},     {0, 170, 170},
    {170, 0, 0},     {170, 0, 170},   {170, 85, 0},    {170, 170, 170},
    {85, 85, 85},    {85, 85, 255},   {85, 255, 85},   {85, 255, 255},
    {255, 85, 85},   {255, 85, 255},  {255, 255, 85},  {255, 255, 255},
};
constexpr u8 kGlyphQuestion[7] = {14, 17, 1, 2, 4, 0, 4};
constexpr u8 kGlyphColon[7] = {0, 4, 4, 0, 4, 4, 0};
constexpr u8 kGlyphSemicolon[7] = {0, 4, 4, 0, 4, 4, 8};
constexpr u8 kGlyphPeriod[7] = {0, 0, 0, 0, 0, 6, 6};
constexpr u8 kGlyphComma[7] = {0, 0, 0, 0, 0, 6, 4};
constexpr u8 kGlyphDash[7] = {0, 0, 0, 31, 0, 0, 0};
constexpr u8 kGlyphUnderscore[7] = {0, 0, 0, 0, 0, 0, 31};
constexpr u8 kGlyphEquals[7] = {0, 31, 0, 31, 0, 0, 0};
constexpr u8 kGlyphSlash[7] = {1, 2, 2, 4, 8, 8, 16};
constexpr u8 kGlyphLeftParen[7] = {2, 4, 8, 8, 8, 4, 2};
constexpr u8 kGlyphRightParen[7] = {8, 4, 2, 2, 2, 4, 8};
constexpr u8 kGlyphGreater[7] = {16, 8, 4, 2, 4, 8, 16};
constexpr u8 kGlyphLess[7] = {1, 2, 4, 8, 4, 2, 1};
constexpr u8 kGlyphApostrophe[7] = {4, 4, 2, 0, 0, 0, 0};
constexpr u8 kGlyphExclamation[7] = {4, 4, 4, 4, 4, 0, 4};
constexpr u8 kGlyphPlus[7] = {0, 4, 4, 31, 4, 4, 0};

u32 g_multiboot_magic;
const MultibootInfo* g_multiboot_info;
u32 g_pci_count;
u32 g_amd_count;
u32 g_virtualbox_count;
u32 g_audio_count;
u32 g_vga_cursor;
u32 g_console_columns = kVgaColumns;
u32 g_console_rows = kVgaRows;
u32 g_framebuffer_pitch;
u32 g_framebuffer_width;
u32 g_framebuffer_height;
u8 g_framebuffer_bpp;
u8 g_red_field_position;
u8 g_red_mask_size;
u8 g_green_field_position;
u8 g_green_mask_size;
u8 g_blue_field_position;
u8 g_blue_mask_size;
bool g_graphics_mode;
volatile u8* g_framebuffer;
bool g_mouse_available;
u32 g_mouse_x;
u32 g_mouse_y;
u8 g_mouse_buttons;
u8 g_mouse_packet[3];
u8 g_mouse_packet_position;
bool g_cursor_drawn;
u8 g_cursor_background[12 * 12 * 4];

constexpr char kArrowCursor[12][13] = {
    "B...........",
    "BB..........",
    "BWB.........",
    "BWWB........",
    "BWWWB.......",
    "BWWWWB......",
    "BWWWWWB.....",
    "BWWWWWWB....",
    "BWWWWWWWB...",
    "BWWWWBBBBB..",
    "BWWB..B.....",
    "BB....B.....",
};

constexpr char kBirdSprite[12][13] = {
    "....BBBB....",
    "...BYYYYB...",
    "..BYYYYYYB..",
    ".BYYYYYYYYB.",
    "BYYYYYYYYYOB",
    "BYYYYWYYYYOB",
    "BYYYYYYYYYOB",
    ".BYYYYYYYB..",
    "..BYYYYYB...",
    "...BYYYB....",
    "....BBB.....",
    "....B.......",
};

inline void out8(u16 port, u8 value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

inline u8 in8(u16 port) {
    u8 value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

u32 scale_component(u8 value, u8 position, u8 size) {
    if (size == 0 || size > 8 || position + size > 32) {
        return 0;
    }
    return (static_cast<u32>(value) >> (8 - size)) << position;
}

u32 framebuffer_pixel(u8 red, u8 green, u8 blue) {
    return scale_component(red, g_red_field_position, g_red_mask_size) |
           scale_component(green, g_green_field_position, g_green_mask_size) |
           scale_component(blue, g_blue_field_position, g_blue_mask_size);
}

bool initialize_framebuffer(const MultibootInfo* info) {
    if (info == nullptr || (info->flags & kMultibootFramebufferFlag) == 0 ||
        (info->framebuffer_address >> 32) != 0 || info->framebuffer_type != 1 ||
        (info->framebuffer_bpp != 16 && info->framebuffer_bpp != 24 &&
         info->framebuffer_bpp != 32) ||
        info->framebuffer_width < 640 ||
        info->framebuffer_width > 4096 || info->framebuffer_height < 200 ||
        info->framebuffer_height > 2160 ||
        info->framebuffer_pitch <
            info->framebuffer_width * (info->framebuffer_bpp / 8)) {
        return false;
    }

    g_framebuffer = reinterpret_cast<volatile u8*>(
        static_cast<u32>(info->framebuffer_address));
    g_framebuffer_pitch = info->framebuffer_pitch;
    g_framebuffer_width = info->framebuffer_width;
    g_framebuffer_height = info->framebuffer_height;
    g_framebuffer_bpp = info->framebuffer_bpp;
    const bool valid_rgb_fields =
        info->red_mask_size > 0 && info->red_mask_size <= 8 &&
        info->green_mask_size > 0 && info->green_mask_size <= 8 &&
        info->blue_mask_size > 0 && info->blue_mask_size <= 8 &&
        info->red_field_position + info->red_mask_size <= info->framebuffer_bpp &&
        info->green_field_position + info->green_mask_size <= info->framebuffer_bpp &&
        info->blue_field_position + info->blue_mask_size <= info->framebuffer_bpp;
    if (valid_rgb_fields) {
        g_red_field_position = info->red_field_position;
        g_red_mask_size = info->red_mask_size;
        g_green_field_position = info->green_field_position;
        g_green_mask_size = info->green_mask_size;
        g_blue_field_position = info->blue_field_position;
        g_blue_mask_size = info->blue_mask_size;
    } else {
        g_red_field_position = info->framebuffer_bpp == 16 ? 11 : 16;
        g_red_mask_size = info->framebuffer_bpp == 16 ? 5 : 8;
        g_green_field_position = info->framebuffer_bpp == 16 ? 5 : 8;
        g_green_mask_size = info->framebuffer_bpp == 16 ? 6 : 8;
        g_blue_field_position = 0;
        g_blue_mask_size = info->framebuffer_bpp == 16 ? 5 : 8;
    }
    g_console_columns = g_framebuffer_width / 8;
    g_console_rows = g_framebuffer_height / 8;
    g_graphics_mode = g_console_columns > 0 && g_console_rows > 0;
    return g_graphics_mode;
}

void draw_pixel(u32 x, u32 y, u32 color) {
    if (x < g_framebuffer_width && y < g_framebuffer_height) {
        volatile u8* pixel =
            g_framebuffer + y * g_framebuffer_pitch + x * (g_framebuffer_bpp / 8);
        pixel[0] = static_cast<u8>(color);
        pixel[1] = static_cast<u8>(color >> 8);
        if (g_framebuffer_bpp >= 24) {
            pixel[2] = static_cast<u8>(color >> 16);
        }
        if (g_framebuffer_bpp == 32) {
            pixel[3] = static_cast<u8>(color >> 24);
        }
    }
}

void fill_rectangle(u32 x, u32 y, u32 width, u32 height, u32 color) {
    for (u32 row = 0; row < height && y + row < g_framebuffer_height; ++row) {
        for (u32 column = 0; column < width && x + column < g_framebuffer_width;
             ++column) {
            draw_pixel(x + column, y + row, color);
        }
    }
}

u32 bird_color(char pixel) {
    switch (pixel) {
    case 'B': return framebuffer_pixel(50, 35, 25);
    case 'Y': return framebuffer_pixel(255, 210, 45);
    case 'O': return framebuffer_pixel(255, 125, 25);
    case 'W': return framebuffer_pixel(255, 255, 255);
    default: return 0;
    }
}

void draw_bird_sprite(u32 x, u32 y, u32 scale) {
    for (u32 row = 0; row < 12; ++row) {
        for (u32 column = 0; column < 12; ++column) {
            const char pixel = kBirdSprite[row][column];
            if (pixel != '.') {
                fill_rectangle(x + column * scale, y + row * scale, scale, scale,
                               bird_color(pixel));
            }
        }
    }
}

void draw_mouse_cursor_sprite() {
    for (u32 row = 0; row < 12; ++row) {
        for (u32 column = 0; column < 12; ++column) {
            u32 color;
            switch (kArrowCursor[row][column]) {
            case 'B': color = framebuffer_pixel(20, 24, 32); break;
            case 'W': color = framebuffer_pixel(255, 255, 255); break;
            default: continue;
            }
            draw_pixel(g_mouse_x + column, g_mouse_y + row, color);
        }
    }
}

void hide_mouse_cursor() {
    if (!g_cursor_drawn || g_framebuffer == nullptr) {
        return;
    }
    const u32 bytes_per_pixel = g_framebuffer_bpp / 8;
    for (u32 row = 0; row < 12; ++row) {
        for (u32 column = 0; column < 12; ++column) {
            const u32 x = g_mouse_x + column;
            const u32 y = g_mouse_y + row;
            if (x >= g_framebuffer_width || y >= g_framebuffer_height) {
                continue;
            }
            volatile u8* pixel =
                g_framebuffer + y * g_framebuffer_pitch + x * bytes_per_pixel;
            const u32 saved_offset = (row * 12 + column) * bytes_per_pixel;
            for (u32 channel = 0; channel < bytes_per_pixel; ++channel) {
                pixel[channel] = g_cursor_background[saved_offset + channel];
            }
        }
    }
    g_cursor_drawn = false;
}

void show_mouse_cursor() {
    if (!g_mouse_available || !g_graphics_mode || g_cursor_drawn) {
        return;
    }
    const u32 bytes_per_pixel = g_framebuffer_bpp / 8;
    for (u32 row = 0; row < 12; ++row) {
        for (u32 column = 0; column < 12; ++column) {
            const u32 x = g_mouse_x + column;
            const u32 y = g_mouse_y + row;
            if (x >= g_framebuffer_width || y >= g_framebuffer_height) {
                continue;
            }
            volatile u8* pixel =
                g_framebuffer + y * g_framebuffer_pitch + x * bytes_per_pixel;
            const u32 saved_offset = (row * 12 + column) * bytes_per_pixel;
            for (u32 channel = 0; channel < bytes_per_pixel; ++channel) {
                g_cursor_background[saved_offset + channel] = pixel[channel];
            }
        }
    }
    draw_mouse_cursor_sprite();
    g_cursor_drawn = true;
}

const u8* glyph_for(char ch) {
    if (ch >= 'a' && ch <= 'z') {
        ch = static_cast<char>(ch - 'a' + 'A');
    }
    if (ch >= 'A' && ch <= 'Z') {
        return kFont[ch - 'A'];
    }
    if (ch >= '0' && ch <= '9') {
        return kFont[26 + ch - '0'];
    }
    switch (ch) {
    case ':': return kGlyphColon;
    case ';': return kGlyphSemicolon;
    case '.': return kGlyphPeriod;
    case ',': return kGlyphComma;
    case '-': return kGlyphDash;
    case '_': return kGlyphUnderscore;
    case '=': return kGlyphEquals;
    case '/': return kGlyphSlash;
    case '(': return kGlyphLeftParen;
    case ')': return kGlyphRightParen;
    case '>': return kGlyphGreater;
    case '<': return kGlyphLess;
    case '\'': return kGlyphApostrophe;
    case '!': return kGlyphExclamation;
    case '+': return kGlyphPlus;
    case ' ': return nullptr;
    default: return kGlyphQuestion;
    }
}

void draw_text_cell(u32 cell, char ch, u8 attribute) {
    const u32 x = (cell % g_console_columns) * 8;
    const u32 y = (cell / g_console_columns) * 8;
    const u8 foreground = static_cast<u8>(attribute & 0x0f);
    const u8 background = static_cast<u8>((attribute >> 4) & 0x0f);
    const u32 foreground_pixel =
        framebuffer_pixel(kPalette[foreground][0], kPalette[foreground][1],
                          kPalette[foreground][2]);
    const u32 background_pixel =
        framebuffer_pixel(kPalette[background][0], kPalette[background][1],
                          kPalette[background][2]);
    const u8* glyph = glyph_for(ch);

    for (u32 row = 0; row < 8; ++row) {
        const u8 bits = glyph != nullptr && row < 7 ? glyph[row] : 0;
        for (u32 column = 0; column < 8; ++column) {
            const bool set = column > 0 && column < 6 &&
                             (bits & (1u << (5 - column))) != 0;
            draw_pixel(x + column, y + row, set ? foreground_pixel : background_pixel);
        }
    }
}

void draw_ui_text(u32 column, u32 row, const char* text, u8 foreground,
                  u8 background) {
    const u8 attribute = static_cast<u8>((background << 4) | foreground);
    while (*text != '\0' && column < g_console_columns && row < g_console_rows) {
        draw_text_cell(row * g_console_columns + column, *text++, attribute);
        ++column;
    }
}

void draw_ui_number(u32 column, u32 row, u32 value, u8 foreground,
                    u8 background) {
    char digits[10];
    u32 count = 0;
    do {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0);

    while (count > 0 && column < g_console_columns && row < g_console_rows) {
        const u8 attribute = static_cast<u8>((background << 4) | foreground);
        draw_text_cell(row * g_console_columns + column++, digits[--count], attribute);
    }
}

void draw_panel(u32 x, u32 y, u32 width, u32 height, u8 color,
                const char* title) {
    fill_rectangle(x, y, width, height,
                   framebuffer_pixel(kPalette[color][0], kPalette[color][1],
                                     kPalette[color][2]));
    draw_ui_text(x / 8 + 2, y / 8 + 2, title, 15, color);
}

void clear_framebuffer() {
    fill_rectangle(0, 0, g_framebuffer_width, g_framebuffer_height,
                   framebuffer_pixel(0, 0, 0));
}

void update_vga_cursor() {
    if (g_graphics_mode) {
        return;
    }
    out8(0x3d4, 0x0f);
    out8(0x3d5, static_cast<u8>(g_vga_cursor & 0xff));
    out8(0x3d4, 0x0e);
    out8(0x3d5, static_cast<u8>((g_vga_cursor >> 8) & 0xff));
}

void screen_clear() {
    if (g_graphics_mode) {
        clear_framebuffer();
        g_vga_cursor = 0;
        return;
    }
    for (u32 cell = 0; cell < kVgaCells; ++cell) {
        kVgaMemory[cell] = static_cast<u16>(' ') |
                           (static_cast<u16>(kVgaAttribute) << 8);
    }
    g_vga_cursor = 0;
    update_vga_cursor();
}

void console_put_colored(char ch, u8 attribute) {
    const u32 columns = g_console_columns;
    const u32 rows = g_console_rows;
    if (ch == '\r') {
        g_vga_cursor -= g_vga_cursor % columns;
    } else if (ch == '\n') {
        g_vga_cursor += columns - g_vga_cursor % columns;
    } else if (ch == '\b') {
        if (g_vga_cursor > 0) {
            --g_vga_cursor;
        }
        if (g_graphics_mode) {
            draw_text_cell(g_vga_cursor, ' ', kVgaAttribute);
        } else {
            kVgaMemory[g_vga_cursor] = static_cast<u16>(' ') |
                                       (static_cast<u16>(kVgaAttribute) << 8);
        }
    } else {
        if (g_graphics_mode) {
            draw_text_cell(g_vga_cursor, ch, attribute);
        } else {
            kVgaMemory[g_vga_cursor] = static_cast<u16>(static_cast<u8>(ch)) |
                                       (static_cast<u16>(attribute) << 8);
        }
        ++g_vga_cursor;
    }

    const u32 cells = columns * rows;
    while (g_vga_cursor >= cells) {
        if (g_graphics_mode) {
            for (u32 row = 0; row + 8 < g_framebuffer_height; ++row) {
                for (u32 byte = 0; byte < g_framebuffer_pitch; ++byte) {
                    g_framebuffer[row * g_framebuffer_pitch + byte] =
                        g_framebuffer[(row + 8) * g_framebuffer_pitch + byte];
                }
            }
            fill_rectangle(0, g_framebuffer_height - 8, g_framebuffer_width, 8,
                           framebuffer_pixel(0, 0, 0));
        } else {
            for (u32 cell = 0; cell < kVgaCells - kVgaColumns; ++cell) {
                kVgaMemory[cell] = kVgaMemory[cell + kVgaColumns];
            }
            for (u32 cell = kVgaCells - kVgaColumns; cell < kVgaCells; ++cell) {
                kVgaMemory[cell] = static_cast<u16>(' ') |
                                   (static_cast<u16>(kVgaAttribute) << 8);
            }
        }
        g_vga_cursor -= columns;
    }
    update_vga_cursor();
}

void console_put_char(char ch) {
    console_put_colored(ch, kVgaAttribute);
}

void console_write(const char* text) {
    while (*text != '\0') {
        console_put_char(*text++);
    }
}

char hex_digit(u8 value) {
    return value < 10 ? static_cast<char>('0' + value)
                      : static_cast<char>('A' + value - 10);
}

void console_hex8(u8 value) {
    const char digits[] = {hex_digit(value >> 4), hex_digit(value & 0x0f), '\0'};
    console_write(digits);
}

void console_hex16(u16 value) {
    console_hex8(static_cast<u8>(value >> 8));
    console_hex8(static_cast<u8>(value));
}

void console_hex32(u32 value) {
    console_hex16(static_cast<u16>(value >> 16));
    console_hex16(static_cast<u16>(value));
}

void console_decimal(u32 value) {
    char digits[10];
    u32 count = 0;
    do {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0);
    while (count > 0) {
        const char digit[] = {digits[--count], '\0'};
        console_write(digit);
    }
}

bool equals(const char* left, const char* right) {
    while (*left != '\0' && *left == *right) {
        ++left;
        ++right;
    }
    return *left == *right;
}

void print_info() {
    console_write("Feather OS debug kernel (Multiboot v1, 32-bit protected mode)\r\n");
    console_write("Slogan: Leggero come una piuma.\r\n");
    console_write("Multiboot magic: 0x");
    console_hex32(g_multiboot_magic);
    if (g_graphics_mode) {
        console_write("\r\nDisplay: RGB framebuffer ");
        console_decimal(g_framebuffer_width);
        console_write("x");
        console_decimal(g_framebuffer_height);
        console_write("x");
        console_decimal(g_framebuffer_bpp);
        console_write("\r\n");
    } else {
        console_write("\r\nDisplay: VGA text mode\r\n");
    }
    console_write("Keyboard: PS/2\r\n");
}

void print_memory() {
    if (g_multiboot_info == nullptr || (g_multiboot_info->flags & 1u) == 0) {
        console_write("Multiboot did not provide basic memory information.\r\n");
        return;
    }

    const u32 total_mib = 1 + g_multiboot_info->upper_memory_kib / 1024;
    console_write("Lower memory: ");
    console_decimal(g_multiboot_info->lower_memory_kib);
    console_write(" KiB\r\nUpper memory: ");
    console_decimal(g_multiboot_info->upper_memory_kib);
    console_write(" KiB\r\nApprox. total: ");
    console_decimal(total_mib);
    console_write(" MiB\r\n");
}

void report_pci_device(const feather_debug::PciDevice& device) {
    ++g_pci_count;
    const bool amd_display = device.vendor_id == 0x1002 && device.class_code == 0x03;
    const bool virtualbox = device.vendor_id == 0x80ee;
    const bool audio_controller = device.class_code == 0x04;
    if (!amd_display && !virtualbox && !audio_controller) {
        return;
    }

    if (amd_display) {
        ++g_amd_count;
        console_write(device.device_id == 0x9852 ? "AMD Radeon R2 display device "
                                                 : "AMD display device ");
    } else if (audio_controller) {
        ++g_audio_count;
        console_write("PCI audio controller ");
    } else {
        ++g_virtualbox_count;
        console_write(device.class_code == 0x03 ? "VirtualBox display device "
                                                : "VirtualBox device ");
    }
    console_write("vendor=0x");
    console_hex16(device.vendor_id);
    console_write(" device=0x");
    console_hex16(device.device_id);
    console_write(" bus=0x");
    console_hex8(device.bus);
    console_write(" slot=0x");
    console_hex8(device.slot);
    console_write("\r\n");
}

void scan_pci() {
    g_pci_count = 0;
    g_amd_count = 0;
    g_virtualbox_count = 0;
    g_audio_count = 0;
    console_write("Scanning PCI configuration space...\r\n");
    feather_debug::enumerate_pci(report_pci_device);
    console_write("PCI functions found: ");
    console_decimal(g_pci_count);
    console_write("; AMD display: ");
    console_decimal(g_amd_count);
    console_write("; VirtualBox: ");
    console_decimal(g_virtualbox_count);
    console_write("; audio controllers: ");
    console_decimal(g_audio_count);
    console_write("\r\n");
}

void halt_cpu() {
    console_write("CPU halted. Reset or power off the VM to continue.\r\n");
    for (;;) {
        asm volatile("cli; hlt");
    }
}

void reboot_vm() {
    console_write("Requesting a VM reset...\r\n");
    for (u32 attempt = 0; attempt < 100000; ++attempt) {
        if ((in8(0x64) & 0x02u) == 0) {
            out8(0x64, 0xfe);
            break;
        }
    }
    console_write("Reset was not accepted; halt the VM manually.\r\n");
    halt_cpu();
}

char key_to_ascii(u8 scancode) {
    switch (scancode) {
    case 0x02: return '1';
    case 0x03: return '2';
    case 0x04: return '3';
    case 0x05: return '4';
    case 0x06: return '5';
    case 0x07: return '6';
    case 0x08: return '7';
    case 0x09: return '8';
    case 0x0a: return '9';
    case 0x0b: return '0';
    case 0x01: return 0x1b;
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
    default: return '\0';
    }
}

bool keyboard_try_read_char(char& result) {
    const u8 status = in8(0x64);
    if ((status & 0x01u) == 0 || (status & 0x20u) != 0) {
        return false;
    }

    const u8 scancode = in8(0x60);
    const bool pressed = (scancode & 0x80u) == 0;
    const u8 key = scancode & 0x7fu;
    if (!pressed || key == 0x2a || key == 0x36) {
        return false;
    }
    if (key == 0x1c) {
        result = '\n';
        return true;
    }
    if (key == 0x0e) {
        result = '\b';
        return true;
    }
    result = key_to_ascii(key);
    return result != '\0';
}

char keyboard_read_char() {
    char result;
    while (!keyboard_try_read_char(result)) {
        if ((in8(0x64) & 0x21u) == 0x21u) {
            in8(0x60);
        }
    }
    return result;
}

bool wait_ps2_input_clear() {
    for (u32 attempt = 0; attempt < 100000; ++attempt) {
        if ((in8(0x64) & 0x02u) == 0) {
            return true;
        }
    }
    return false;
}

bool read_mouse_response(u8& response) {
    for (u32 attempt = 0; attempt < 100000; ++attempt) {
        const u8 status = in8(0x64);
        if ((status & 0x21u) == 0x21u) {
            response = in8(0x60);
            return true;
        }
    }
    return false;
}

bool send_mouse_command(u8 command) {
    if (!wait_ps2_input_clear()) {
        return false;
    }
    out8(0x64, 0xd4);
    if (!wait_ps2_input_clear()) {
        return false;
    }
    out8(0x60, command);
    u8 response = 0;
    return read_mouse_response(response) && response == 0xfa;
}

bool initialize_mouse() {
    if (!wait_ps2_input_clear()) {
        return false;
    }
    out8(0x64, 0xa8);
    if (!send_mouse_command(0xf4)) {
        return false;
    }
    g_mouse_x = g_framebuffer_width / 2;
    g_mouse_y = g_framebuffer_height / 2;
    g_mouse_buttons = 0;
    g_mouse_packet_position = 0;
    g_mouse_available = true;
    return true;
}

bool poll_mouse(u8 status) {
    if (!g_mouse_available || (status & 0x21u) != 0x21u) {
        return false;
    }

    const u8 value = in8(0x60);
    if (g_mouse_packet_position == 0 && (value & 0x08u) == 0) {
        return false;
    }
    g_mouse_packet[g_mouse_packet_position++] = value;
    if (g_mouse_packet_position < 3) {
        return false;
    }
    g_mouse_packet_position = 0;

    const u8 flags = g_mouse_packet[0];
    if ((flags & 0xc0u) != 0) {
        return false;
    }
    const int delta_x = static_cast<signed char>(g_mouse_packet[1]);
    const int delta_y = static_cast<signed char>(g_mouse_packet[2]);
    int next_x = static_cast<int>(g_mouse_x) + delta_x;
    int next_y = static_cast<int>(g_mouse_y) - delta_y;
    if (next_x < 0) {
        next_x = 0;
    } else if (next_x >= static_cast<int>(g_framebuffer_width)) {
        next_x = static_cast<int>(g_framebuffer_width) - 1;
    }
    if (next_y < 0) {
        next_y = 0;
    } else if (next_y >= static_cast<int>(g_framebuffer_height)) {
        next_y = static_cast<int>(g_framebuffer_height) - 1;
    }
    g_mouse_x = static_cast<u32>(next_x);
    g_mouse_y = static_cast<u32>(next_y);
    g_mouse_buttons = flags & 0x07u;
    return true;
}

void test_display() {
    if (g_graphics_mode) {
        screen_clear();
        console_write("FEATHER OS - GRAPHICS TEST\r\n");
        console_write("RGB framebuffer: ");
        console_decimal(g_framebuffer_width);
        console_write("x");
        console_decimal(g_framebuffer_height);
        console_write("x");
        console_decimal(g_framebuffer_bpp);
        console_write("\r\n");
        console_write("Check the 16 color swatches and RGB gradients.\r\n");

        const u32 margin = 20;
        const u32 swatch_width = (g_framebuffer_width - margin * 2) / 8;
        const u32 swatch_height = 44;
        for (u32 color = 0; color < 16; ++color) {
            const u32 x = margin + (color % 8) * swatch_width;
            const u32 y = 112 + (color / 8) * (swatch_height + 8);
            fill_rectangle(x, y, swatch_width - 4, swatch_height,
                           framebuffer_pixel(kPalette[color][0], kPalette[color][1],
                                             kPalette[color][2]));
        }

        const u32 gradient_margin = 20;
        const u32 gradient_width = g_framebuffer_width - gradient_margin * 2;
        for (u32 x = 0; x < gradient_width; ++x) {
            const u8 level = static_cast<u8>((x * 255) / (gradient_width - 1));
            const u32 screen_x = gradient_margin + x;
            fill_rectangle(screen_x, 224, 1, 20, framebuffer_pixel(level, 0, 0));
            fill_rectangle(screen_x, 252, 1, 20, framebuffer_pixel(0, level, 0));
            fill_rectangle(screen_x, 280, 1, 20, framebuffer_pixel(0, 0, level));
        }

        console_write("Press any key to return to diagnostics.\r\n");
        keyboard_read_char();
        screen_clear();
        console_write("Graphics framebuffer test completed.\r\n");
        return;
    }

    console_write("Display test: framebuffer unavailable; VGA text mode only.\r\n");
    for (u8 color = 0; color < 16; ++color) {
        const u8 attribute = static_cast<u8>((color << 4) | 0x0f);
        for (u8 block = 0; block < 4; ++block) {
            console_put_colored(' ', attribute);
        }
    }
    console_write("\r\n");
}

void test_pc_speaker() {
    constexpr u32 kPitFrequency = 1193180;
    constexpr u16 kToneHz = 880;
    const u16 divisor = static_cast<u16>(kPitFrequency / kToneHz);
    out8(0x43, 0xb6);
    out8(0x42, static_cast<u8>(divisor & 0xff));
    out8(0x42, static_cast<u8>(divisor >> 8));

    const u8 speaker_state = in8(0x61);
    out8(0x61, static_cast<u8>(speaker_state | 0x03));
    for (u32 delay = 0; delay < 12000000; ++delay) {
        asm volatile("pause");
    }
    out8(0x61, static_cast<u8>(speaker_state & ~0x03u));
}

void draw_diagnostic_dashboard() {
    if (!g_graphics_mode) {
        return;
    }

    screen_clear();
    fill_rectangle(0, 0, g_framebuffer_width, 56,
                   framebuffer_pixel(20, 45, 100));
    draw_ui_text(2, 2, "FEATHER OS - HARDWARE DIAGNOSTICS", 15, 1);
    draw_ui_text(2, 4, "Framebuffer, speaker, memory and PCI checks", 15, 1);

    const u32 panel_width = (g_framebuffer_width - 48) / 2;
    const u32 panel_height = 136;
    const u32 left = 16;
    const u32 right = g_framebuffer_width / 2 + 8;
    const u32 top = 72;
    const u32 bottom = 224;

    draw_panel(left, top, panel_width, panel_height, 1, "VIDEO / DISPLAY");
    draw_ui_text(left / 8 + 2, top / 8 + 5, "RGB framebuffer: OK", 15, 1);
    draw_ui_text(left / 8 + 2, top / 8 + 7, "Mode:", 15, 1);
    draw_ui_number(left / 8 + 8, top / 8 + 7, g_framebuffer_width, 15, 1);
    draw_ui_text(left / 8 + 13, top / 8 + 7, "x", 15, 1);
    draw_ui_number(left / 8 + 14, top / 8 + 7, g_framebuffer_height, 15, 1);
    draw_ui_text(left / 8 + 2, top / 8 + 9, "RGB swatches and gradients", 15, 1);

    draw_panel(right, top, panel_width, panel_height, 4, "AUDIO");
    draw_ui_text(right / 8 + 2, top / 8 + 5, "PC speaker beep: SENT", 15, 4);
    draw_ui_text(right / 8 + 2, top / 8 + 7,
                 g_audio_count == 0 ? "PCI audio controller: none"
                                    : "PCI audio controller: found",
                 15, 4);
    draw_ui_text(right / 8 + 2, top / 8 + 9, "AC97/HDA driver: unavailable", 15, 4);

    draw_panel(left, bottom, panel_width, panel_height, 2, "MEMORY");
    draw_ui_text(left / 8 + 2, bottom / 8 + 5, "Upper memory:", 15, 2);
    if (g_multiboot_info != nullptr && (g_multiboot_info->flags & 1u) != 0) {
        draw_ui_number(left / 8 + 16, bottom / 8 + 5,
                       g_multiboot_info->upper_memory_kib, 15, 2);
        draw_ui_text(left / 8 + 22, bottom / 8 + 5, "KiB", 15, 2);
        draw_ui_text(left / 8 + 2, bottom / 8 + 7,
                     "Basic memory data: available", 15, 2);
    } else {
        draw_ui_text(left / 8 + 2, bottom / 8 + 7,
                     "Basic memory data: unavailable", 15, 2);
    }

    draw_panel(right, bottom, panel_width, panel_height, 5, "PCI DEVICES");
    draw_ui_text(right / 8 + 2, bottom / 8 + 5, "Functions:", 15, 5);
    draw_ui_number(right / 8 + 13, bottom / 8 + 5, g_pci_count, 15, 5);
    draw_ui_text(right / 8 + 2, bottom / 8 + 7, "AMD displays:", 15, 5);
    draw_ui_number(right / 8 + 16, bottom / 8 + 7, g_amd_count, 15, 5);
    draw_ui_text(right / 8 + 2, bottom / 8 + 9, "VirtualBox:", 15, 5);
    draw_ui_number(right / 8 + 13, bottom / 8 + 9, g_virtualbox_count, 15, 5);

    draw_ui_text(2, 48, "Press any key to return to the command prompt.", 15, 0);
}

void run_diagnostics() {
    screen_clear();
    console_write("Feather Hardware Diagnostics\r\n");
    console_write("============================\r\n");
    print_info();
    print_memory();
    test_display();
    console_write("Keyboard test: press any key to continue.\r\n");
    keyboard_read_char();
    console_write("Keyboard input received.\r\n");
    console_write("PC speaker test: a short beep should sound.\r\n");
    test_pc_speaker();
    console_write("PCI scan:\r\n");
    scan_pci();
    draw_diagnostic_dashboard();
    if (g_graphics_mode) {
        keyboard_read_char();
        screen_clear();
    }
    console_write("Diagnostic finished. Type 'help' for commands.\r\n");
}

bool run_command(const char* command) {
    if (equals(command, "help")) {
        console_write("Commands: help, info, mem, pci, start diag, desktop, clear, halt, reboot\r\n");
    } else if (equals(command, "info")) {
        print_info();
    } else if (equals(command, "mem")) {
        print_memory();
    } else if (equals(command, "pci")) {
        scan_pci();
    } else if (equals(command, "diag") || equals(command, "test") ||
               equals(command, "start diag")) {
        run_diagnostics();
    } else if (equals(command, "clear")) {
        screen_clear();
    } else if (equals(command, "halt")) {
        halt_cpu();
    } else if (equals(command, "reboot")) {
        reboot_vm();
    } else if (equals(command, "desktop") || equals(command, "exit")) {
        return false;
    } else if (command[0] != '\0') {
        console_write("Unknown command. Type 'help'.\r\n");
    }
    return true;
}

void command_loop() {
    screen_clear();
    console_write("Feather OS terminal. Type 'help' or 'desktop'.\r\n");
    char command[64];

    for (;;) {
        console_write("feather> ");
        u32 length = 0;
        for (;;) {
            const char ch = keyboard_read_char();
            if (ch == '\n') {
                console_write("\r\n");
                break;
            }
            if (ch == '\b') {
                if (length > 0) {
                    --length;
                    console_write("\b");
                }
                continue;
            }
            if (ch >= 0x20 && ch <= 0x7e && length < sizeof(command) - 1) {
                command[length++] = ch;
                const char echo[] = {ch, '\0'};
                console_write(echo);
            }
        }
        command[length] = '\0';
        if (!run_command(command)) {
            return;
        }
    }
}

void draw_desktop_icon(u32 x, u32 y, u8 color, const char* title,
                       const char* shortcut) {
    constexpr u32 icon_width = 128;
    constexpr u32 icon_height = 116;
    fill_rectangle(x, y, icon_width, icon_height,
                   framebuffer_pixel(20, 34, 58));
    fill_rectangle(x + 12, y + 12, 36, 36,
                   framebuffer_pixel(kPalette[color][0], kPalette[color][1],
                                     kPalette[color][2]));
    fill_rectangle(x + 20, y + 20, 20, 20, framebuffer_pixel(255, 255, 255));
    draw_ui_text(x / 8 + 2, y / 8 + 7, title, 15, 1);
    draw_ui_text(x / 8 + 2, y / 8 + 9, shortcut, 11, 1);
}

void draw_game_scene(int bird_y, u32 pipe_x, u32 gap_center, u32 score,
                     bool game_over) {
    const u32 width = g_framebuffer_width;
    const u32 height = g_framebuffer_height;
    const u32 ground_y = height - 48;
    constexpr u32 pipe_width = 72;
    const u32 gap_half = height / 8;
    const u32 gap_top = gap_center - gap_half;
    const u32 gap_bottom = gap_center + gap_half;

    fill_rectangle(0, 0, width, ground_y, framebuffer_pixel(95, 190, 235));
    fill_rectangle(width / 8, height / 5, 64, 12,
                   framebuffer_pixel(215, 240, 250));
    fill_rectangle(width / 2, height / 7, 80, 12,
                   framebuffer_pixel(215, 240, 250));
    fill_rectangle((width * 3) / 4, height / 3, 54, 12,
                   framebuffer_pixel(215, 240, 250));

    fill_rectangle(pipe_x, 0, pipe_width, gap_top,
                   framebuffer_pixel(70, 180, 70));
    fill_rectangle(pipe_x >= 8 ? pipe_x - 8 : 0,
                   gap_top > 20 ? gap_top - 20 : 0,
                   pipe_width + 16, 20, framebuffer_pixel(45, 145, 55));
    fill_rectangle(pipe_x, gap_bottom, pipe_width, ground_y - gap_bottom,
                   framebuffer_pixel(70, 180, 70));
    fill_rectangle(pipe_x >= 8 ? pipe_x - 8 : 0, gap_bottom, pipe_width + 16, 20,
                   framebuffer_pixel(45, 145, 55));

    fill_rectangle(0, ground_y, width, 8, framebuffer_pixel(120, 195, 70));
    fill_rectangle(0, ground_y + 8, width, height - ground_y - 8,
                   framebuffer_pixel(205, 170, 105));

    const u32 bird_x = width / 4;
    draw_bird_sprite(bird_x, bird_y < 0 ? 0 : static_cast<u32>(bird_y), 3);
    draw_ui_text(2, 2, "FEATHER FLIGHT", 15, 1);
    draw_ui_text(2, 4, "SPACE OR CLICK TO FLAP; ESC TO EXIT", 15, 1);
    draw_ui_text(width / 16, 7, "SCORE", 15, 1);
    draw_ui_number(width / 16 + 7, 7, score, 15, 1);

    if (game_over) {
        const u32 panel_x = (width - 360) / 2;
        const u32 panel_y = (height - 96) / 2;
        fill_rectangle(panel_x, panel_y, 360, 96,
                       framebuffer_pixel(24, 36, 58));
        draw_ui_text(panel_x / 8 + 3, panel_y / 8 + 2, "GAME OVER", 15, 1);
        draw_ui_text(panel_x / 8 + 3, panel_y / 8 + 5,
                     "SPACE OR CLICK TO RESTART", 15, 1);
        draw_ui_text(panel_x / 8 + 3, panel_y / 8 + 7,
                     "ESC TO RETURN TO DESKTOP", 11, 1);
    }
}

void run_bird_game() {
    const u32 width = g_framebuffer_width;
    const u32 height = g_framebuffer_height;
    constexpr u32 pipe_width = 72;
    const u32 gap_half = height / 8;
    const u32 ground_y = height - 48;
    const u32 gap_min = gap_half + 24;
    const u32 gap_max = ground_y - gap_half - 24;
    u32 random_state = 0x4f534645;
    u32 pipe_x = width;
    u32 gap_center = height / 2;
    u32 score = 0;
    int bird_y = static_cast<int>(height / 2);
    int velocity = 0;
    bool passed_pipe = false;
    bool game_over = false;
    u32 polls = 0;
    constexpr u32 polls_per_frame = 15000;

    for (;;) {
        const u8 status = in8(0x64);
        bool flap = false;
        if ((status & 0x21u) == 0x21u) {
            hide_mouse_cursor();
            const u8 previous_buttons = g_mouse_buttons;
            const bool packet_complete = poll_mouse(status);
            show_mouse_cursor();
            flap = packet_complete && (g_mouse_buttons & 1u) != 0 &&
                   (previous_buttons & 1u) == 0;
        }

        char key = '\0';
        if (keyboard_try_read_char(key)) {
            if (key == 0x1b) {
                hide_mouse_cursor();
                return;
            }
            if (key == ' ') {
                flap = true;
            }
        }

        if (flap && game_over) {
            bird_y = static_cast<int>(height / 2);
            velocity = 0;
            pipe_x = width;
            gap_center = height / 2;
            score = 0;
            passed_pipe = false;
            game_over = false;
        } else if (flap) {
            velocity = -8;
        }

        if (++polls >= polls_per_frame) {
            polls = 0;
            if (!game_over) {
                velocity = velocity < 8 ? velocity + 1 : 8;
                bird_y += velocity;
                pipe_x = pipe_x >= 5 ? pipe_x - 5 : 0;

                const int bird_x = static_cast<int>(width / 4);
                constexpr int bird_size = 36;
                const int gap_top = static_cast<int>(gap_center - gap_half);
                const int gap_bottom = static_cast<int>(gap_center + gap_half);
                const bool hit_pipe =
                    bird_x + bird_size > static_cast<int>(pipe_x) &&
                    bird_x < static_cast<int>(pipe_x + pipe_width) &&
                    (bird_y < gap_top || bird_y + bird_size > gap_bottom);
                if (bird_y < 0 || bird_y + bird_size >= static_cast<int>(ground_y) ||
                    hit_pipe) {
                    game_over = true;
                }

                if (!passed_pipe && pipe_x + pipe_width <
                                        static_cast<u32>(bird_x)) {
                    ++score;
                    passed_pipe = true;
                }
                if (pipe_x == 0) {
                    pipe_x = width;
                    random_state = random_state * 1664525u + 1013904223u;
                    gap_center = gap_min + random_state % (gap_max - gap_min);
                    passed_pipe = false;
                }
            }
            hide_mouse_cursor();
            draw_game_scene(bird_y, pipe_x, gap_center, score, game_over);
            show_mouse_cursor();
        }
        asm volatile("pause");
    }
}

void draw_desktop() {
    hide_mouse_cursor();
    screen_clear();
    if (!g_graphics_mode) {
        console_write("Feather OS desktop (text fallback)\r\n");
        console_write("D diagnostics | T terminal | A about | R reboot\r\n");
        console_write("Press a shortcut key.\r\n");
        return;
    }

    for (u32 y = 0; y < g_framebuffer_height; ++y) {
        const u8 blue = static_cast<u8>(44 + (y * 64) / g_framebuffer_height);
        fill_rectangle(0, y, g_framebuffer_width, 1,
                       framebuffer_pixel(12, 34, blue));
    }
    fill_rectangle(0, 0, g_framebuffer_width, 32,
                   framebuffer_pixel(18, 27, 44));
    fill_rectangle(0, g_framebuffer_height - 40, g_framebuffer_width, 40,
                   framebuffer_pixel(18, 27, 44));
    draw_ui_text(2, 1, "FEATHER OS", 15, 1);
    draw_ui_text(16, 1, "Leggero come una piuma", 11, 1);
    draw_ui_text(2, g_console_rows - 4, "[S] Start", 15, 1);
    draw_ui_text(17, g_console_rows - 4, "[D] Diagnostics", 15, 1);
    draw_ui_text(38, g_console_rows - 4, "[T] Terminal", 15, 1);
    draw_ui_text(59, g_console_rows - 4, "[A] About", 15, 1);

    const u32 y = 104;
    draw_desktop_icon(24, y, 2, "Diagnostics", "[D]");
    draw_desktop_icon(176, y, 3, "Terminal", "[T]");
    draw_desktop_icon(328, y, 5, "About", "[A]");
    draw_desktop_icon(480, y, 4, "Restart", "[R]");
    draw_desktop_icon(632, y, 6, "Flight", "[G]");
    draw_ui_text(2, 5, "Welcome to Feather OS", 15, 0);
    draw_ui_text(2, 7, "Choose an app with its keyboard shortcut.", 15, 0);
    draw_ui_text(2, 9, "G starts Feather Flight", 11, 0);
    show_mouse_cursor();
}

void show_start_menu() {
    if (!g_graphics_mode) {
        console_write("Start: D diagnostics, T terminal, A about, Esc close.\r\n");
        return;
    }
    const u32 x = 16;
    const u32 y = g_framebuffer_height - 224;
    fill_rectangle(x, y, 240, 200, framebuffer_pixel(24, 36, 58));
    draw_ui_text(x / 8 + 2, y / 8 + 2, "FEATHER START", 15, 1);
    draw_ui_text(x / 8 + 2, y / 8 + 5, "D  Hardware diagnostics", 15, 1);
    draw_ui_text(x / 8 + 2, y / 8 + 7, "T  Terminal", 15, 1);
    draw_ui_text(x / 8 + 2, y / 8 + 9, "A  About Feather OS", 15, 1);
    draw_ui_text(x / 8 + 2, y / 8 + 11, "R  Restart VM", 15, 1);
    draw_ui_text(x / 8 + 2, y / 8 + 13, "G  Feather Flight", 15, 1);
    draw_ui_text(x / 8 + 2, y / 8 + 15, "Esc  Close menu", 11, 1);
    show_mouse_cursor();
}

char wait_start_menu_choice() {
    const u32 menu_x = 16;
    const u32 menu_y = g_framebuffer_height - 224;
    for (;;) {
        const u8 status = in8(0x64);
        char choice = '\0';
        if ((status & 0x21u) == 0x21u) {
            hide_mouse_cursor();
            const u8 previous_buttons = g_mouse_buttons;
            const bool packet_complete = poll_mouse(status);
            const bool left_click = packet_complete &&
                                    (g_mouse_buttons & 1u) != 0 &&
                                    (previous_buttons & 1u) == 0;
            if (left_click && g_mouse_x >= menu_x &&
                g_mouse_x < menu_x + 240 &&
                g_mouse_y >= menu_y + 32 && g_mouse_y < menu_y + 128) {
                const u32 row = (g_mouse_y - menu_y - 32) / 16;
                constexpr char choices[] = {'d', 't', 'a', 'r', 'g', 0};
                choice = choices[row < 5 ? row : 5];
                if (choice == '\0') {
                    choice = 0x1b;
                }
            }
            show_mouse_cursor();
        }
        if (choice != '\0') {
            return choice;
        }
        if (keyboard_try_read_char(choice)) {
            return choice;
        }
        asm volatile("pause");
    }
}

void show_about() {
    if (!g_graphics_mode) {
        console_write("Feather OS - Leggero come una piuma.\r\n");
        console_write("Experimental C++ kernel desktop.\r\n");
        console_write("Press any key to return.\r\n");
        keyboard_read_char();
        return;
    }

    const u32 width = 400;
    const u32 height = 152;
    const u32 x = (g_framebuffer_width - width) / 2;
    const u32 y = (g_framebuffer_height - height) / 2;
    fill_rectangle(x, y, width, height, framebuffer_pixel(30, 45, 70));
    fill_rectangle(x, y, width, 24, framebuffer_pixel(20, 45, 100));
    draw_ui_text(x / 8 + 2, y / 8 + 1, "ABOUT FEATHER OS", 15, 1);
    draw_ui_text(x / 8 + 2, y / 8 + 5, "Leggero come una piuma.", 15, 1);
    draw_ui_text(x / 8 + 2, y / 8 + 7, "Experimental 32-bit C++ kernel desktop.", 15, 1);
    draw_ui_text(x / 8 + 2, y / 8 + 9, "No app loader or GPU driver yet.", 15, 1);
    draw_ui_text(x / 8 + 2, y / 8 + 12, "Press any key to close.", 11, 1);
    keyboard_read_char();
}

[[noreturn]] void desktop_loop() {
    draw_desktop();
    for (;;) {
        const u8 status = in8(0x64);
        char key = '\0';
        if ((status & 0x21u) == 0x21u) {
            hide_mouse_cursor();
            const u8 previous_buttons = g_mouse_buttons;
            const bool packet_complete = poll_mouse(status);
            const bool left_click = packet_complete &&
                                    (g_mouse_buttons & 1u) != 0 &&
                                    (previous_buttons & 1u) == 0;
            if (left_click && g_mouse_y >= 104 && g_mouse_y < 220) {
                if (g_mouse_x >= 24 && g_mouse_x < 152) {
                    key = 'd';
                } else if (g_mouse_x >= 176 && g_mouse_x < 304) {
                    key = 't';
                } else if (g_mouse_x >= 328 && g_mouse_x < 456) {
                    key = 'a';
                } else if (g_mouse_x >= 480 && g_mouse_x < 608) {
                    key = 'r';
                } else if (g_mouse_x >= 632 && g_mouse_x < 760) {
                    key = 'g';
                }
            } else if (left_click &&
                       g_mouse_y >= g_framebuffer_height - 40 &&
                       g_mouse_x < 112) {
                key = 's';
            }
            show_mouse_cursor();
        }

        if (key == '\0' && !keyboard_try_read_char(key)) {
            asm volatile("pause");
            continue;
        }
        hide_mouse_cursor();
        if (key == 'd') {
            run_diagnostics();
            draw_desktop();
        } else if (key == 't') {
            command_loop();
            draw_desktop();
        } else if (key == 'a') {
            show_about();
            draw_desktop();
        } else if (key == 'g') {
            run_bird_game();
            draw_desktop();
        } else if (key == 's') {
            show_start_menu();
            const char choice = wait_start_menu_choice();
            if (choice == 'd') {
                run_diagnostics();
            } else if (choice == 't') {
                command_loop();
            } else if (choice == 'a') {
                show_about();
            } else if (choice == 'g') {
                run_bird_game();
            } else if (choice == 'r') {
                reboot_vm();
            }
            draw_desktop();
        } else if (key == 'r') {
            reboot_vm();
        }
    }
}

} // namespace

extern "C" [[noreturn]] void debug_kernel_main(u32 magic, u32 info_address) {
    g_multiboot_magic = magic;
    if (magic != kMultibootV1Magic) {
        screen_clear();
        console_write("ERROR: invalid Multiboot v1 boot magic: 0x");
        console_hex32(magic);
        console_write("\r\n");
        halt_cpu();
    }

    g_multiboot_info = reinterpret_cast<const MultibootInfo*>(info_address);
    if (!initialize_framebuffer(g_multiboot_info)) {
        g_graphics_mode = false;
        g_framebuffer = nullptr;
        g_console_columns = kVgaColumns;
        g_console_rows = kVgaRows;
    } else {
        initialize_mouse();
    }

    screen_clear();
    desktop_loop();
}
