#include <feather/soft3d.hpp>

#include <cassert>
#include <cstdint>
#include <sstream>
#include <stdexcept>

using feather::soft3d::Color;
using feather::soft3d::Surface;
using feather::soft3d::Vertex;

int main() {
    Surface surface(32, 32);
    surface.clear({0, 0, 0});

    const Vertex near_a{{-1.0f, -1.0f, 2.0f}, {0, 255, 0}};
    const Vertex near_b{{1.0f, -1.0f, 2.0f}, {0, 255, 0}};
    const Vertex near_c{{0.0f, 1.0f, 2.0f}, {0, 255, 0}};
    assert(surface.draw_triangle(near_a, near_b, near_c, 16.0f));

    const Vertex far_a{{-1.0f, -1.0f, 4.0f}, {255, 0, 0}};
    const Vertex far_b{{1.0f, -1.0f, 4.0f}, {255, 0, 0}};
    const Vertex far_c{{0.0f, 1.0f, 4.0f}, {255, 0, 0}};
    assert(surface.draw_triangle(far_a, far_b, far_c, 16.0f));
    assert(surface.pixels()[16 * surface.width() + 16] == 0xff00ff00u);

    const Vertex behind{{0.0f, 0.5f, -1.0f}, {255, 255, 255}};
    assert(!surface.draw_triangle(near_a, near_b, behind, 16.0f));

    std::ostringstream image;
    surface.write_ppm(image);
    assert(image.str().starts_with("P6\n32 32\n255\n"));

    bool rejected_large_surface = false;
    try {
        Surface too_large(4097, 1024);
    } catch (const std::length_error&) {
        rejected_large_surface = true;
    }
    assert(rejected_large_surface);

    bool rejected_empty_surface = false;
    try {
        Surface empty(0, 32);
    } catch (const std::invalid_argument&) {
        rejected_empty_surface = true;
    }
    assert(rejected_empty_surface);
}
