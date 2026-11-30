// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface: the file select's art from the player's RomFS, read
// once at start (as SariaUI's pause_prompt_assets.cpp does; nothing
// bundled): menu/<language>/common_bg01.ctxb (512x256 ETC1, the backdrop)
// and actor/zelda_keep.zar's tex/acto_huyuchu1.ctxb (the motes). The RomFS
// is the process manifest's view (a EUR dump's IVFC image or a converted
// USA view; both have the menu folders).

#include "oot3d_saria_file_particles.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame::SariaFilesAssets {

using U32 = std::uint32_t;

// The files at `paths` ("dir/sub/name"), empty for those not found; nothing
// on an unreadable or malformed image.
inline std::vector<std::vector<std::uint8_t>> ReadRomFsFiles(const std::filesystem::path &image, std::uint64_t offset,
                                                             std::uint64_t size, std::span<const std::string_view> paths) {
  std::vector<std::vector<std::uint8_t>> out(paths.size());
  std::error_code error;
  const auto fileSize = std::filesystem::file_size(image, error);
  if (error || offset > fileSize) return out;
  if (size == 0U || size > fileSize - offset) size = fileSize - offset;
  std::ifstream stream(image, std::ios::binary);
  const auto read = [&](std::uint64_t at, std::uint64_t count, std::vector<std::uint8_t> &bytes) {
    if (at > size || count > size - at || count > 64ULL * 1024ULL * 1024ULL) return false;
    bytes.resize(static_cast<std::size_t>(count));
    stream.seekg(static_cast<std::streamoff>(offset + at));
    return static_cast<bool>(stream.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size())));
  };
  const auto u32 = [](const std::vector<std::uint8_t> &b, std::size_t p) -> std::optional<U32> {
    if (p > b.size() || b.size() - p < 4U) return std::nullopt;
    return U32(b[p]) | U32(b[p + 1U]) << 8 | U32(b[p + 2U]) << 16 | U32(b[p + 3U]) << 24;
  };
  const auto name = [](const std::vector<std::uint8_t> &b, std::size_t p, std::size_t n) {
    std::string result;
    if (n % 2U != 0U || p > b.size() || n > b.size() - p) return result;
    for (std::size_t i = 0; i < n; i += 2U) {
      if (b[p + i + 1U] != 0U || b[p + i] > 127U) return std::string{};
      result += char(b[p + i]);
    }
    return result;
  };
  std::vector<std::uint8_t> magic, header, dirs, files;
  if (!read(0, 4, magic)) return out;
  const std::uint64_t base = u32(magic, 0) == 0x43465649U ? 0x1000U : 0U;
  if (!read(base, 40, header) || u32(header, 0) != 40U) return out;
  if (!read(base + *u32(header, 12), *u32(header, 16), dirs) || !read(base + *u32(header, 28), *u32(header, 32), files))
    return out;
  const std::uint64_t data = base + *u32(header, 36);
  // Directory offset -> (parent, name).
  std::map<U32, std::pair<U32, std::string>> directory;
  for (std::size_t p = 0; p + 24U <= dirs.size();) {
    const U32 n = *u32(dirs, p + 20U);
    directory.emplace(static_cast<U32>(p), std::make_pair(*u32(dirs, p), name(dirs, p + 24U, n)));
    p += (24U + n + 3U) & ~std::size_t(3);
  }
  const auto pathOf = [&](U32 dir) {
    std::string path;
    for (unsigned depth = 0; dir != 0U && depth < 16U; ++depth) {
      const auto it = directory.find(dir);
      if (it == directory.end()) return std::string{};
      path = it->second.second + "/" + path;
      dir = it->second.first;
    }
    return path;
  };
  for (std::size_t p = 0; p + 32U <= files.size();) {
    const U32 n = *u32(files, p + 28U);
    const std::string full = pathOf(*u32(files, p)) + name(files, p + 32U, n);
    const std::uint64_t payload = *u32(files, p + 8U) | std::uint64_t(*u32(files, p + 12U)) << 32;
    const std::uint64_t length = *u32(files, p + 16U) | std::uint64_t(*u32(files, p + 20U)) << 32;
    for (std::size_t i = 0; i < paths.size(); ++i)
      if (out[i].empty() && full == paths[i] && !read(data + payload, length, out[i])) out[i].clear();
    p += (32U + n + 3U) & ~std::size_t(3);
  }
  return out;
}

// common_bg01's ETC1 payload as the texture's words (file_background_assets.h).
inline std::vector<U32> BackgroundPixels(std::span<const std::uint8_t> source) {
  using SariaFileParticles::Le32;
  constexpr U32 bytes = 512U * 256U / 2U;
  if (source.size() != 72U + bytes || Le32(source, 0) != 0x62787463U || Le32(source, 4) != source.size() ||
      Le32(source, 8) != 1U || Le32(source, 20) != 72U || Le32(source, 44) != (512U | (256U << 16)) ||
      Le32(source, 48) != 0x675AU)
    return {};
  std::vector<U32> out(bytes / 4U);
  for (std::size_t i = 0; i < out.size(); ++i) out[i] = Le32(source, 72U + 4U * i);
  return out;
}

struct Assets {
  std::vector<U32> Background, Particles;
};
// The EU English folder first, then the US one (the art has no text).
inline Assets Load(const std::filesystem::path &image, std::uint64_t offset, std::uint64_t size) {
  static constexpr std::array<std::string_view, 3> kPaths{
      "menu/02_EU_ENGLISH/common_bg01.ctxb", "menu/01_US_ENGLISH/common_bg01.ctxb", "actor/zelda_keep.zar"};
  const auto files = ReadRomFsFiles(image, offset, size, kPaths);
  Assets assets;
  assets.Background = BackgroundPixels(files[0]);
  if (assets.Background.empty()) assets.Background = BackgroundPixels(files[1]);
  if (auto particles = SariaFileParticles::MakePixels(files[2])) assets.Particles = std::move(*particles);
  return assets;
}

} // namespace Oot3dNativeGame::SariaFilesAssets
