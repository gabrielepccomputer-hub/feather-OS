#include <feather/soft3d.hpp>

#include <fstream>
#include <iostream>

int main() {
    feather::soft3d::Surface surface(640, 480);
    surface.clear({12, 18, 30});
    surface.draw_triangle(
        {{-0.8f, -0.6f, 2.0f}, {255, 70, 60}},
        {{0.8f, -0.6f, 2.0f}, {60, 220, 100}},
        {{0.0f, 0.8f, 2.0f}, {70, 130, 255}},
        1.0f);

    std::ofstream image("feather-3d.ppm", std::ios::binary);
    if (!image) {
        std::cerr << "Impossibile creare feather-3d.ppm\n";
        return 1;
    }
    surface.write_ppm(image);
    std::cout << "Render CPU salvato in feather-3d.ppm\n";
}
