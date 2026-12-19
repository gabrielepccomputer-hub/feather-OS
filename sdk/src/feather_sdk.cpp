#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr std::array<char, 4> kMagic{'A', 'L', 'C', 'P'};
constexpr std::uint16_t kVersion = 1;
constexpr std::uint64_t kMaxPackageSize = 512ULL * 1024 * 1024;

void write_u16(std::ostream& out, std::uint16_t value) {
    const char bytes[] = {
        static_cast<char>(value & 0xff),
        static_cast<char>((value >> 8) & 0xff),
    };
    out.write(bytes, sizeof(bytes));
}

void write_u32(std::ostream& out, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        out.put(static_cast<char>((value >> shift) & 0xff));
    }
}

void write_u64(std::ostream& out, std::uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8) {
        out.put(static_cast<char>((value >> shift) & 0xff));
    }
}

std::uint16_t read_u16(std::istream& in) {
    const int low = in.get();
    const int high = in.get();
    if (low == EOF || high == EOF) {
        throw std::runtime_error("pacchetto troncato");
    }
    return static_cast<std::uint16_t>(low | (high << 8));
}

std::uint32_t read_u32(std::istream& in) {
    std::uint32_t value = 0;
    for (unsigned shift = 0; shift < 32; shift += 8) {
        const int byte = in.get();
        if (byte == EOF) {
            throw std::runtime_error("pacchetto troncato");
        }
        value |= static_cast<std::uint32_t>(byte) << shift;
    }
    return value;
}

std::uint64_t read_u64(std::istream& in) {
    std::uint64_t value = 0;
    for (unsigned shift = 0; shift < 64; shift += 8) {
        const int byte = in.get();
        if (byte == EOF) {
            throw std::runtime_error("pacchetto troncato");
        }
        value |= static_cast<std::uint64_t>(byte) << shift;
    }
    return value;
}

struct Entry {
    std::string name;
    std::vector<char> data;
};

std::vector<char> read_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) {
        throw std::runtime_error("impossibile aprire il file: " + path.string());
    }
    const auto end = input.tellg();
    if (end < 0 || static_cast<std::uint64_t>(end) > kMaxPackageSize) {
        throw std::runtime_error("file troppo grande o dimensione non valida: " + path.string());
    }
    std::vector<char> data(static_cast<std::size_t>(end));
    input.seekg(0);
    if (!data.empty() && !input.read(data.data(), static_cast<std::streamsize>(data.size()))) {
        throw std::runtime_error("errore durante la lettura: " + path.string());
    }
    return data;
}

void write_text(const fs::path& path, std::string_view content) {
    std::ofstream output(path, std::ios::binary);
    if (!output || !(output << content)) {
        throw std::runtime_error("impossibile creare il file: " + path.string());
    }
}

bool valid_project_name(std::string_view name) {
    if (name.empty() || !((name.front() >= 'A' && name.front() <= 'Z') ||
                          (name.front() >= 'a' && name.front() <= 'z'))) {
        return false;
    }
    return std::all_of(name.begin(), name.end(), [](char ch) {
        return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
               (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
    });
}

void create_project(const fs::path& directory, const std::string& name) {
    if (!valid_project_name(name)) {
        throw std::runtime_error("nome non valido: usa lettere, numeri, trattini e underscore");
    }
    if (fs::exists(directory) && !fs::is_empty(directory)) {
        throw std::runtime_error("la directory esiste e non è vuota: " + directory.string());
    }

    fs::create_directories(directory / "src");
    write_text(directory / "manifest.alcp",
               "name=" + name + "\n"
               "version=0.1.0\n"
               "entry=app\n");
    write_text(directory / "CMakeLists.txt",
               "cmake_minimum_required(VERSION 3.20)\n"
               "project(" + name + " LANGUAGES CXX)\n"
               "if(NOT DEFINED FEATHER_SDK_ROOT)\n"
               "    message(FATAL_ERROR \"Set FEATHER_SDK_ROOT to the Feather OS checkout\")\n"
               "endif()\n"
               "add_executable(" + name + " src/main.cpp)\n"
               "target_compile_features(" + name + " PRIVATE cxx_std_20)\n"
               "target_include_directories(" + name + " PRIVATE \"${FEATHER_SDK_ROOT}/sdk/include\")\n");
    write_text(directory / "src" / "main.cpp",
               "#include <feather/app.hpp>\n\n"
               "int main() {\n"
               "    feather::print(\"Hello from Feather SDK!\");\n"
               "    return 0;\n"
               "}\n");
    std::cout << "Creato progetto C++ in " << directory << '\n';
}

void pack_app(const fs::path& project, const fs::path& binary, const fs::path& output_path) {
    if (!fs::is_directory(project)) {
        throw std::runtime_error("directory progetto non trovata: " + project.string());
    }
    const fs::path manifest = project / "manifest.alcp";
    if (!fs::is_regular_file(manifest)) {
        throw std::runtime_error("manifest.alcp non trovato in " + project.string());
    }
    const fs::path normalized_output = fs::absolute(output_path).lexically_normal();
    if (normalized_output == fs::absolute(manifest).lexically_normal() ||
        normalized_output == fs::absolute(binary).lexically_normal()) {
        throw std::runtime_error("il pacchetto di output non può sovrascrivere un file di input");
    }

    std::vector<Entry> entries;
    entries.push_back({"manifest.alcp", read_file(manifest)});
    entries.push_back({"app", read_file(binary)});
    std::sort(entries.begin(), entries.end(), [](const Entry& left, const Entry& right) {
        return left.name < right.name;
    });

    std::uint64_t package_size = 10;
    for (const Entry& entry : entries) {
        if (entry.name.size() > std::numeric_limits<std::uint16_t>::max() ||
            entry.data.size() > kMaxPackageSize - package_size) {
            throw std::runtime_error("pacchetto oltre il limite consentito");
        }
        package_size += 2 + 8 + entry.name.size() + entry.data.size();
    }
    if (package_size > kMaxPackageSize) {
        throw std::runtime_error("pacchetto oltre il limite di 512 MiB");
    }

    std::ofstream output(output_path, std::ios::binary | std::ios::trunc);
    if (!output) {
        throw std::runtime_error("impossibile creare il pacchetto: " + output_path.string());
    }
    output.write(kMagic.data(), kMagic.size());
    write_u16(output, kVersion);
    write_u32(output, static_cast<std::uint32_t>(entries.size()));
    for (const Entry& entry : entries) {
        write_u16(output, static_cast<std::uint16_t>(entry.name.size()));
        write_u64(output, static_cast<std::uint64_t>(entry.data.size()));
        output.write(entry.name.data(), static_cast<std::streamsize>(entry.name.size()));
        output.write(entry.data.data(), static_cast<std::streamsize>(entry.data.size()));
    }
    if (!output) {
        throw std::runtime_error("errore durante la scrittura del pacchetto");
    }
    std::cout << "Creato pacchetto " << output_path << '\n';
}

void inspect_package(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("impossibile aprire il pacchetto: " + path.string());
    }
    std::array<char, 4> magic{};
    if (!input.read(magic.data(), magic.size()) || magic != kMagic) {
        throw std::runtime_error("file non riconosciuto come pacchetto ALCP");
    }
    const std::uint16_t version = read_u16(input);
    if (version != kVersion) {
        throw std::runtime_error("versione ALCP non supportata: " + std::to_string(version));
    }
    const std::uint32_t count = read_u32(input);
    if (count > 1024) {
        throw std::runtime_error("numero di elementi ALCP non valido");
    }

    std::cout << "ALCP v" << version << " (" << count << " elementi)\n";
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint16_t name_size = read_u16(input);
        const std::uint64_t data_size = read_u64(input);
        if (name_size == 0 || data_size > kMaxPackageSize) {
            throw std::runtime_error("elemento ALCP non valido");
        }
        std::string name(name_size, '\0');
        if (!input.read(name.data(), name.size())) {
            throw std::runtime_error("pacchetto troncato nel nome elemento");
        }
        input.seekg(static_cast<std::streamoff>(data_size), std::ios::cur);
        if (!input) {
            throw std::runtime_error("pacchetto troncato nei dati elemento");
        }
        std::cout << "  " << name << " (" << data_size << " byte)\n";
    }
    if (input.peek() != EOF) {
        throw std::runtime_error("dati extra dopo gli elementi ALCP");
    }
}

void print_usage() {
    std::cerr << "Uso:\n"
              << "  feather-sdk new <directory> <nome-progetto>\n"
              << "  feather-sdk pack <directory-progetto> <binario> <output.alcp>\n"
              << "  feather-sdk inspect <pacchetto.alcp>\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 4 && std::string_view(argv[1]) == "new") {
            create_project(argv[2], argv[3]);
            return 0;
        }
        if (argc == 5 && std::string_view(argv[1]) == "pack") {
            pack_app(argv[2], argv[3], argv[4]);
            return 0;
        }
        if (argc == 3 && std::string_view(argv[1]) == "inspect") {
            inspect_package(argv[2]);
            return 0;
        }
        print_usage();
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "Errore: " << error.what() << '\n';
        return 1;
    }
}
