// Writes the GLSL 4.3 text of the six parametric (uber) fragment programs
// the deko3d backend falls back to (unlit, lit with lookup tables, lit
// without, each with a float or an integer texture 0), as frag_<key>.glsl,
// the same names the game records for shaders missing from
// shadercache/deko3d.pack. Then tools/oot3d/deko3d_shader_pack.py --glsl <dir>
// compiles them into the pack, so the always-available programs are there
// from the first launch.
//
//   oot3d_deko3d_parametric_glsl_dump <dir> [all_shaders.json]
//   oot3d_deko3d_parametric_glsl_dump --verify <pack> <dir> ...
#include "fast/backends/gfx_deko3d_shader_pack.h"
#include "fast/renderer3ds/pica_gl_shader_dialect.h"
#include "oot3d_native_pica_fragment_shader_gen.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace {
using namespace Fast::Deko3d;

// The PC inventory contains canonical sources as well as variants for other
// backends. Use exactly the same translation and key as ResolvePicaStage.
void DumpInventory(const std::filesystem::path& directory, const char* path) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error(std::string("Cannot open ") + path);
    const auto inventory = nlohmann::json::parse(file);
    size_t vertices = 0, fragments = 0;
    for (const auto& record : inventory.at("shaders")) {
        const auto stage = record.at("stage").get<std::string>();
        if (stage != "vertex" && stage != "fragment") continue;
        const auto& source = record.at("source").get_ref<const std::string&>();
        // The fullscreen scanout pair is already embedded in the NRO.
        if (source.find("pica_") == std::string::npos) continue;
        std::string text, error;
        if (!Fast::Renderer3ds::TranslatePicaShaderToOpenGl43(source, text, &error))
            throw std::runtime_error(error);
        const bool vertex = stage == "vertex";
        const auto key = ShaderTextKey(vertex ? ShaderStage::Vertex : ShaderStage::Fragment, text);
        char name[64];
        std::snprintf(name, sizeof(name), "%s_%016llx.glsl", vertex ? "vert" : "frag",
                      static_cast<unsigned long long>(key));
        std::ofstream out(directory / name, std::ios::binary);
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out << text;
        out.close();
        if (vertex) ++vertices;
        else ++fragments;
    }
    std::printf("PC inventory: %zu vertex, %zu fragment sources\n", vertices, fragments);
    if (!vertices || !fragments) throw std::runtime_error("Incomplete PICA inventory");
}

void Verify(const char* path, int count, char** directories) {
    std::ifstream file(path, std::ios::binary);
    ShaderPackIndex index;
    std::string error;
    if (!index.Parse({std::istreambuf_iterator<char>(file), {}}, &error))
        throw std::runtime_error(error);
    for (int i = 0; i < count; ++i) {
        size_t checked = 0;
        for (const auto& entry : std::filesystem::directory_iterator(directories[i])) {
            const auto name = entry.path().filename().string();
            if (!name.ends_with(".glsl") || !(name.starts_with("vert_") || name.starts_with("frag_"))) continue;
            std::ifstream input(entry.path(), std::ios::binary);
            const std::string text(std::istreambuf_iterator<char>(input), {});
            const auto stage = name.starts_with("vert_") ? ShaderStage::Vertex : ShaderStage::Fragment;
            ShaderStage actual{};
            const auto code = index.Find(ShaderTextKey(stage, text), &actual);
            const auto scratch = DkshPerWarpScratchBytes(code);
            if (text.empty() || actual != stage || !scratch || *scratch > kPerWarpScratchBytes)
                throw std::runtime_error("Missing or unusable shader " + name);
            ++checked;
        }
        if (!checked) throw std::runtime_error(std::string("No shaders in ") + directories[i]);
        std::printf("Verified %zu sources from %s in %zu packed stages\n", checked, directories[i], index.Count());
    }
}
} // namespace

int main(int argc, char** argv) try {
    if (argc >= 4 && std::string_view(argv[1]) == "--verify") {
        Verify(argv[2], argc - 3, argv + 3);
        return 0;
    }
    if (argc != 2 && argc != 3) {
        std::fprintf(stderr, "usage: %s <directory> [all_shaders.json] | --verify <pack> <directory> ...\n", argv[0]);
        return 2;
    }
    const std::filesystem::path directory(argv[1]);
    std::filesystem::create_directories(directory);
    if (argc == 3) DumpInventory(directory, argv[2]);
    struct Base {
        bool Lighting;
        bool IntegerTexture0;
        bool LightingLuts;
    };
    constexpr Base kBases[] = {{false, false, true}, {true, false, true},  {false, true, true},
                               {true, true, true},   {true, false, false}, {true, true, false}};
    int written = 0;
    for (const Base& base : kBases) {
        Oot3dNativeGame::Oot3dPicaGeneratedFragmentShader generated;
        std::string error;
        const unsigned index = static_cast<unsigned>(&base - kBases);
        if (!Oot3dNativeGame::GenerateOot3dPicaParametricBaseFragmentShader(base.Lighting, base.IntegerTexture0,
                                                                              generated, &error, base.LightingLuts)) {
            std::fprintf(stderr, "base %u: no parametric program (%s)\n", index, error.c_str());
            continue;
        }
        std::string translated;
        if (!Fast::Renderer3ds::TranslatePicaShaderToOpenGl43(generated.Source, translated, &error)) {
            std::fprintf(stderr, "base %u: GL 4.3 translation failed (%s)\n", index, error.c_str());
            return 1;
        }
        const uint64_t key = Fast::Deko3d::ShaderTextKey(Fast::Deko3d::ShaderStage::Fragment, translated);
        char name[64];
        std::snprintf(name, sizeof(name), "frag_%016llx.glsl", static_cast<unsigned long long>(key));
        if (!(std::ofstream(directory / name, std::ios::binary | std::ios::trunc) << translated << std::flush))
            throw std::runtime_error(std::string("Cannot write ") + name);
        std::printf("base %u (light=%u, luts=%u, integer texture0=%u): %s, %zu bytes\n", index,
                    base.Lighting ? 1U : 0U, base.Lighting && base.LightingLuts ? 1U : 0U,
                    base.IntegerTexture0 ? 1U : 0U, name, translated.size());
        ++written;
    }
    return written == static_cast<int>(std::size(kBases)) ? 0 : 1;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
