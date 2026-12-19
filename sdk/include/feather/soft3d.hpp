#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <vector>

namespace feather::soft3d {

struct Color {
    std::uint8_t red;
    std::uint8_t green;
    std::uint8_t blue;
};

struct Vec3 {
    float x;
    float y;
    float z;
};

struct Vertex {
    Vec3 position;
    Color color;
};

class Surface {
public:
    Surface(std::uint32_t width, std::uint32_t height)
        : width_(width), height_(height), pixels_(pixel_count(width, height)),
          depth_(pixels_.size(), std::numeric_limits<float>::infinity()) {
        clear({0, 0, 0});
    }

    std::uint32_t width() const noexcept { return width_; }
    std::uint32_t height() const noexcept { return height_; }

    const std::vector<std::uint32_t>& pixels() const noexcept { return pixels_; }

    void clear(Color color) {
        std::fill(pixels_.begin(), pixels_.end(), pack(color));
        std::fill(depth_.begin(), depth_.end(), std::numeric_limits<float>::infinity());
    }

    bool draw_triangle(const Vertex& a, const Vertex& b, const Vertex& c,
                       float focal_length) {
        if (!std::isfinite(focal_length) || focal_length <= 0.0f ||
            !valid_vertex(a) || !valid_vertex(b) || !valid_vertex(c) ||
            a.position.z <= kNearPlane || b.position.z <= kNearPlane ||
            c.position.z <= kNearPlane) {
            return false;
        }

        const ScreenVertex p0 = project(a);
        const ScreenVertex p1 = project(b);
        const ScreenVertex p2 = project(c);
        const float area = edge(p0, p1, p2.x, p2.y);
        if (!std::isfinite(area) || std::abs(area) < 0.0001f) {
            return false;
        }

        const float min_x = std::min({p0.x, p1.x, p2.x});
        const float max_x = std::max({p0.x, p1.x, p2.x});
        const float min_y = std::min({p0.y, p1.y, p2.y});
        const float max_y = std::max({p0.y, p1.y, p2.y});
        if (max_x < 0.0f || max_y < 0.0f ||
            min_x >= static_cast<float>(width_) ||
            min_y >= static_cast<float>(height_)) {
            return false;
        }

        const int x0 = static_cast<int>(std::max(0.0f, std::floor(min_x)));
        const int y0 = static_cast<int>(std::max(0.0f, std::floor(min_y)));
        const int x1 = static_cast<int>(std::min(
            static_cast<float>(width_ - 1), std::ceil(max_x)));
        const int y1 = static_cast<int>(std::min(
            static_cast<float>(height_ - 1), std::ceil(max_y)));
        const float inverse_area = 1.0f / area;

        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const float sample_x = static_cast<float>(x) + 0.5f;
                const float sample_y = static_cast<float>(y) + 0.5f;
                const float w0 = edge(p1, p2, sample_x, sample_y) * inverse_area;
                const float w1 = edge(p2, p0, sample_x, sample_y) * inverse_area;
                const float w2 = edge(p0, p1, sample_x, sample_y) * inverse_area;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) {
                    continue;
                }

                const float inverse_z =
                    w0 * p0.inverse_z + w1 * p1.inverse_z + w2 * p2.inverse_z;
                const float z = 1.0f / inverse_z;
                const std::size_t index =
                    static_cast<std::size_t>(y) * width_ + static_cast<std::size_t>(x);
                if (z >= depth_[index]) {
                    continue;
                }

                const float red =
                    (w0 * p0.red_over_z + w1 * p1.red_over_z + w2 * p2.red_over_z) /
                    inverse_z;
                const float green =
                    (w0 * p0.green_over_z + w1 * p1.green_over_z + w2 * p2.green_over_z) /
                    inverse_z;
                const float blue =
                    (w0 * p0.blue_over_z + w1 * p1.blue_over_z + w2 * p2.blue_over_z) /
                    inverse_z;
                pixels_[index] = pack({
                    static_cast<std::uint8_t>(std::clamp(red, 0.0f, 255.0f)),
                    static_cast<std::uint8_t>(std::clamp(green, 0.0f, 255.0f)),
                    static_cast<std::uint8_t>(std::clamp(blue, 0.0f, 255.0f)),
                });
                depth_[index] = z;
            }
        }
        return true;
    }

    void write_ppm(std::ostream& output) const {
        output << "P6\n" << width_ << ' ' << height_ << "\n255\n";
        for (const std::uint32_t pixel : pixels_) {
            const char rgb[] = {
                static_cast<char>((pixel >> 16) & 0xff),
                static_cast<char>((pixel >> 8) & 0xff),
                static_cast<char>(pixel & 0xff),
            };
            output.write(rgb, sizeof(rgb));
        }
        if (!output) {
            throw std::runtime_error("errore durante la scrittura dell'immagine PPM");
        }
    }

private:
    struct ScreenVertex {
        float x;
        float y;
        float inverse_z;
        float red_over_z;
        float green_over_z;
        float blue_over_z;
    };

    static constexpr float kNearPlane = 0.01f;
    static constexpr std::size_t kMaxPixels = 4 * 1024 * 1024;

    static std::size_t pixel_count(std::uint32_t width, std::uint32_t height) {
        if (width == 0 || height == 0) {
            throw std::invalid_argument("la superficie deve avere dimensioni positive");
        }
        if (static_cast<std::size_t>(width) > kMaxPixels / height) {
            throw std::length_error("la superficie supera il limite di 4 megapixel");
        }
        return static_cast<std::size_t>(width) * height;
    }

    static std::uint32_t pack(Color color) {
        return 0xff000000u | (static_cast<std::uint32_t>(color.red) << 16) |
               (static_cast<std::uint32_t>(color.green) << 8) | color.blue;
    }

    static bool valid_vertex(const Vertex& vertex) {
        return std::isfinite(vertex.position.x) && std::isfinite(vertex.position.y) &&
               std::isfinite(vertex.position.z);
    }

    ScreenVertex project(const Vertex& vertex) const {
        const float inverse_z = 1.0f / vertex.position.z;
        const float half_width = static_cast<float>(width_) * 0.5f;
        const float half_height = static_cast<float>(height_) * 0.5f;
        return {
            half_width + vertex.position.x * inverse_z * half_width,
            half_height - vertex.position.y * inverse_z * half_width,
            inverse_z,
            static_cast<float>(vertex.color.red) * inverse_z,
            static_cast<float>(vertex.color.green) * inverse_z,
            static_cast<float>(vertex.color.blue) * inverse_z,
        };
    }

    static float edge(const ScreenVertex& a, const ScreenVertex& b, float x, float y) {
        return (x - a.x) * (b.y - a.y) - (y - a.y) * (b.x - a.x);
    }

    std::uint32_t width_;
    std::uint32_t height_;
    std::vector<std::uint32_t> pixels_;
    std::vector<float> depth_;
};

} // namespace feather::soft3d
