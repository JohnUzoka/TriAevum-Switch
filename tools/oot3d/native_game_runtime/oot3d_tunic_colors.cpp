#include "oot3d_tunic_colors.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <system_error>

namespace Oot3dNativeGame {
namespace {

constexpr std::array<std::array<int, 2>, 8> kModifiers{{
    {2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183},
}};

// The cloth: a texel whose three tunics differ by at least kClothFull in a
// channel is all cloth, under kClothNone none of it (the edges blend).
constexpr int kClothNone = 16;
constexpr int kClothFull = 48;

constexpr int Expand4(std::uint32_t value) noexcept { return static_cast<int>(value << 4U | value); }
constexpr int Expand5(std::uint32_t value) noexcept { return static_cast<int>(value << 3U | value >> 2U); }
constexpr int Clamp8(int value) noexcept { return std::clamp(value, 0, 255); }
constexpr int SignExtend3(std::uint32_t value) noexcept { return (value & 4U) != 0U ? static_cast<int>(value) - 8 : static_cast<int>(value); }

// The texels of each half of a block (texel 4 * x + y): side by side, or
// one over the other when flipped.
constexpr std::array<std::array<std::array<std::uint8_t, 8>, 2>, 2> MakeHalves() noexcept {
  std::array<std::array<std::array<std::uint8_t, 8>, 2>, 2> halves{};
  for (std::size_t flip = 0; flip < 2U; ++flip) {
    std::array<std::size_t, 2> count{};
    for (std::uint8_t x = 0; x < 4U; ++x)
      for (std::uint8_t y = 0; y < 4U; ++y) {
        const std::size_t half = (flip != 0U ? y : x) >= 2U ? 1U : 0U;
        halves[flip][half][count[half]++] = static_cast<std::uint8_t>(4U * x + y);
      }
  }
  return halves;
}
constexpr auto kHalves = MakeHalves();

struct HalfFit {
  std::uint64_t Error = std::numeric_limits<std::uint64_t>::max();
  std::uint32_t Table = 0U;
  std::array<std::uint8_t, 8> Selectors{}; // 0 +small, 1 +large, 2 -small, 3 -large
};

HalfFit FitHalf(const Etc1Texels &texels, const std::array<std::uint8_t, 8> &half, const std::array<int, 3> &base) {
  HalfFit best;
  for (std::uint32_t table = 0; table < kModifiers.size(); ++table) {
    HalfFit fit;
    fit.Table = table;
    fit.Error = 0U;
    const std::array<int, 4> modifiers{kModifiers[table][0], kModifiers[table][1], -kModifiers[table][0],
                                       -kModifiers[table][1]};
    for (std::size_t index = 0; index < half.size(); ++index) {
      const Etc1Texel &texel = texels[half[index]];
      std::uint64_t texelBest = std::numeric_limits<std::uint64_t>::max();
      for (std::uint8_t selector = 0; selector < modifiers.size(); ++selector) {
        std::uint64_t error = 0U;
        for (std::size_t channel = 0; channel < 3U; ++channel) {
          const int difference = Clamp8(base[channel] + modifiers[selector]) - texel[channel];
          error += static_cast<std::uint64_t>(difference * difference);
        }
        if (error < texelBest) {
          texelBest = error;
          fit.Selectors[index] = selector;
        }
      }
      fit.Error += texelBest;
      if (fit.Error >= best.Error) break;
    }
    if (fit.Error < best.Error) best = fit;
  }
  return best;
}

std::uint64_t ReadBlock(std::span<const std::uint8_t> bytes, std::size_t at) noexcept {
  std::uint64_t block = 0U;
  for (std::size_t i = 0; i < 8U; ++i) block |= std::uint64_t{bytes[at + i]} << (8U * i);
  return block;
}

void WriteBlock(std::span<std::uint8_t> bytes, std::size_t at, std::uint64_t block) noexcept {
  for (std::size_t i = 0; i < 8U; ++i) bytes[at + i] = static_cast<std::uint8_t>(block >> (8U * i));
}

std::string Trim(std::string_view text) {
  const auto begin = text.find_first_not_of(" \t\r\n");
  if (begin == std::string_view::npos) return {};
  const auto end = text.find_last_not_of(" \t\r\n");
  return std::string(text.substr(begin, end - begin + 1U));
}

std::optional<std::uint32_t> ParseRgb(std::string_view text) {
  if (!text.empty() && text.front() == '#') text.remove_prefix(1U);
  if (text.size() != 6U) return std::nullopt;
  std::uint32_t value = 0U;
  for (const char c : text) {
    value <<= 4U;
    if (c >= '0' && c <= '9')
      value |= static_cast<std::uint32_t>(c - '0');
    else if (c >= 'a' && c <= 'f')
      value |= static_cast<std::uint32_t>(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F')
      value |= static_cast<std::uint32_t>(c - 'A' + 10);
    else
      return std::nullopt;
  }
  return value;
}

} // namespace

TunicColors ParseTunicColors(std::string_view text, const TunicColors &unset) {
  TunicColors colors = unset;
  std::istringstream lines{std::string(text)};
  for (std::string line; std::getline(lines, line);) {
    const auto equals = line.find('=');
    if (equals == std::string::npos) continue;
    const std::string key = Trim(std::string_view(line).substr(0, equals));
    const std::string value = Trim(std::string_view(line).substr(equals + 1U));
    for (std::size_t tunic = 0; tunic < kTunicCount; ++tunic) {
      if (key != kTunicConfigKeys[tunic]) continue;
      const auto rgb = ParseRgb(value);
      colors[tunic] = rgb ? MakeTunicColor(*rgb) : value == "default" ? kTunicDefault : unset[tunic];
    }
  }
  return colors;
}

std::string FormatTunicColors(const TunicColors &colors) {
  std::string text;
  for (std::size_t tunic = 0; tunic < kTunicCount; ++tunic) {
    text += kTunicConfigKeys[tunic];
    text += '=';
    if (TunicColorCustom(colors[tunic])) {
      char hex[8];
      std::snprintf(hex, sizeof(hex), "%06X", static_cast<unsigned>(TunicColorRgb(colors[tunic])));
      text += hex;
    } else {
      text += "default";
    }
    text += '\n';
  }
  return text;
}

TunicColors ReadTunicColors(const std::filesystem::path &config, TunicPlayer player) {
  std::ifstream file(config / TunicColorsConfigName(player));
  if (!file) return TunicColorDefaults(player);
  std::ostringstream text;
  text << file.rdbuf();
  return ParseTunicColors(text.str(), TunicColorDefaults(player));
}

bool SaveTunicColors(const std::filesystem::path &config, TunicPlayer player, const TunicColors &colors) {
  const std::filesystem::path path = config / TunicColorsConfigName(player);
  std::error_code error;
  if (colors == TunicColorDefaults(player)) {
    std::filesystem::remove(path, error);
    return !error;
  }
  std::filesystem::create_directories(config, error);
  std::ofstream file(path, std::ios::trunc);
  file << FormatTunicColors(colors);
  return static_cast<bool>(file);
}

void LoadTunicColorsConfig(const std::filesystem::path &config) {
  for (const TunicPlayer player : {TunicPlayer::One, TunicPlayer::Two}) {
    const TunicColors colors = ReadTunicColors(config, player);
    for (std::size_t tunic = 0; tunic < kTunicCount; ++tunic)
      TunicColorSettings(player)[tunic].store(colors[tunic], std::memory_order_relaxed);
  }
}

bool StoreTunicColor(const std::filesystem::path &config, TunicPlayer player, std::size_t tunic, TunicColor color) {
  TunicColorSettings(player)[tunic].store(color, std::memory_order_relaxed);
  return SaveTunicColors(config, player, LoadTunicColorSettings(player));
}

Etc1Texels DecodeEtc1Block(std::uint64_t block) noexcept {
  Etc1Texels texels{};
  const bool flip = (block >> 32U & 1U) != 0U;
  const bool differential = (block >> 33U & 1U) != 0U;
  const std::array<std::uint32_t, 2> tables{static_cast<std::uint32_t>(block >> 37U & 7U),
                                            static_cast<std::uint32_t>(block >> 34U & 7U)};
  std::array<std::array<int, 3>, 2> bases{};
  for (std::size_t channel = 0; channel < 3U; ++channel) {
    const std::uint32_t shift = 59U - 8U * static_cast<std::uint32_t>(channel);
    if (differential) {
      const auto first = static_cast<int>(block >> shift & 0x1FU);
      const int second = first + SignExtend3(static_cast<std::uint32_t>(block >> (shift - 3U) & 7U));
      bases[0][channel] = Expand5(static_cast<std::uint32_t>(first));
      bases[1][channel] = Expand5(static_cast<std::uint32_t>(second) & 0x1FU);
    } else {
      bases[0][channel] = Expand4(static_cast<std::uint32_t>(block >> (shift + 1U) & 0xFU));
      bases[1][channel] = Expand4(static_cast<std::uint32_t>(block >> (shift - 3U) & 0xFU));
    }
  }
  for (std::size_t half = 0; half < 2U; ++half)
    for (const std::uint8_t texel : kHalves[flip ? 1U : 0U][half]) {
      int modifier = kModifiers[tables[half]][block >> texel & 1U];
      if ((block >> (16U + texel) & 1U) != 0U) modifier = -modifier;
      for (std::size_t channel = 0; channel < 3U; ++channel)
        texels[texel][channel] = static_cast<std::uint8_t>(Clamp8(bases[half][channel] + modifier));
    }
  return texels;
}

std::uint64_t EncodeEtc1Block(const Etc1Texels &texels) noexcept {
  std::uint64_t best = 0U;
  std::uint64_t bestError = std::numeric_limits<std::uint64_t>::max();
  for (std::uint32_t flip = 0; flip < 2U; ++flip) {
    std::array<std::array<double, 3>, 2> means{};
    for (std::size_t half = 0; half < 2U; ++half)
      for (const std::uint8_t texel : kHalves[flip][half])
        for (std::size_t channel = 0; channel < 3U; ++channel) means[half][channel] += texels[texel][channel] / 8.0;
    for (std::uint32_t differential = 0; differential < 2U; ++differential) {
      std::array<std::array<int, 3>, 2> quantized{}, bases{};
      bool fits = true;
      for (std::size_t half = 0; half < 2U; ++half)
        for (std::size_t channel = 0; channel < 3U; ++channel) {
          const double mean = means[half][channel];
          quantized[half][channel] = differential != 0U ? static_cast<int>(std::lround(mean * 31.0 / 255.0))
                                                        : static_cast<int>(std::lround(mean / 17.0));
        }
      for (std::size_t channel = 0; channel < 3U && differential != 0U; ++channel) {
        const int delta = quantized[1][channel] - quantized[0][channel];
        fits = fits && delta >= -4 && delta <= 3;
      }
      if (!fits) continue;
      for (std::size_t half = 0; half < 2U; ++half)
        for (std::size_t channel = 0; channel < 3U; ++channel)
          bases[half][channel] = differential != 0U ? Expand5(static_cast<std::uint32_t>(quantized[half][channel]))
                                                    : Expand4(static_cast<std::uint32_t>(quantized[half][channel]));
      const HalfFit first = FitHalf(texels, kHalves[flip][0], bases[0]);
      if (first.Error >= bestError) continue;
      const HalfFit second = FitHalf(texels, kHalves[flip][1], bases[1]);
      if (first.Error + second.Error >= bestError) continue;
      bestError = first.Error + second.Error;
      std::uint64_t block = std::uint64_t{first.Table} << 37U | std::uint64_t{second.Table} << 34U |
                            std::uint64_t{differential} << 33U | std::uint64_t{flip} << 32U;
      for (std::size_t channel = 0; channel < 3U; ++channel) {
        const std::uint32_t shift = 59U - 8U * static_cast<std::uint32_t>(channel);
        if (differential != 0U) {
          block |= static_cast<std::uint64_t>(quantized[0][channel]) << shift;
          block |= static_cast<std::uint64_t>((quantized[1][channel] - quantized[0][channel]) & 7) << (shift - 3U);
        } else {
          block |= static_cast<std::uint64_t>(quantized[0][channel]) << (shift + 1U);
          block |= static_cast<std::uint64_t>(quantized[1][channel]) << (shift - 3U);
        }
      }
      for (std::size_t half = 0; half < 2U; ++half) {
        const HalfFit &fit = half == 0U ? first : second;
        for (std::size_t index = 0; index < 8U; ++index) {
          const std::uint8_t texel = kHalves[flip][half][index];
          block |= std::uint64_t{fit.Selectors[index] & 1U} << texel;
          block |= std::uint64_t{fit.Selectors[index] >> 1U} << (16U + texel);
        }
      }
      best = block;
    }
  }
  return best;
}

namespace {

using ClothWeights = std::array<double, 16>;

// `source` with each block's cloth (`weights(at, texels)`: how much of each
// texel is cloth, 0..1) taken to `rgb`: shaded by its brightness (the
// largest channel) over the mean brightness of the texels all cloth, blended
// in by its weight; blocks without cloth are kept bit for bit.
template <typename Weights>
std::vector<std::uint8_t> Recolor(std::span<const std::uint8_t> source, bool alpha, std::uint32_t rgb, Weights weights) {
  const std::size_t stride = alpha ? 16U : 8U, colorAt = alpha ? 8U : 0U;
  double brightness = 0.0;
  std::size_t clothTexels = 0U;
  for (std::size_t at = 0; at < source.size(); at += stride) {
    const Etc1Texels texels = DecodeEtc1Block(ReadBlock(source, at + colorAt));
    const ClothWeights cloth = weights(at, texels);
    for (std::size_t texel = 0; texel < 16U; ++texel) {
      if (cloth[texel] < 1.0) continue;
      brightness += std::max({texels[texel][0], texels[texel][1], texels[texel][2]});
      ++clothTexels;
    }
  }
  std::vector<std::uint8_t> output(source.begin(), source.end());
  if (clothTexels == 0U || brightness <= 0.0) return output;
  const double mean = brightness / static_cast<double>(clothTexels);
  const std::array<double, 3> target{static_cast<double>(rgb >> 16U & 0xFFU), static_cast<double>(rgb >> 8U & 0xFFU),
                                     static_cast<double>(rgb & 0xFFU)};
  for (std::size_t at = 0; at < source.size(); at += stride) {
    Etc1Texels texels = DecodeEtc1Block(ReadBlock(source, at + colorAt));
    const ClothWeights cloth = weights(at, texels);
    bool changed = false;
    for (std::size_t texel = 0; texel < 16U; ++texel) {
      if (cloth[texel] <= 0.0) continue;
      changed = true;
      Etc1Texel &value = texels[texel];
      const double shade = std::max({value[0], value[1], value[2]}) / mean;
      for (std::size_t channel = 0; channel < 3U; ++channel) {
        const double recoloured = std::min(target[channel] * shade, 255.0);
        value[channel] =
            static_cast<std::uint8_t>(std::lround(value[channel] + (recoloured - value[channel]) * cloth[texel]));
      }
    }
    if (changed) WriteBlock(output, at + colorAt, EncodeEtc1Block(texels));
  }
  return output;
}

double ClothWeight(int measure) noexcept {
  return std::clamp(static_cast<double>(measure - kClothNone) / (kClothFull - kClothNone), 0.0, 1.0);
}

} // namespace

std::vector<std::uint8_t> RecolorTunicTexture(const std::array<std::span<const std::uint8_t>, kTunicCount> &textures,
                                              bool alpha, std::size_t tunic, std::uint32_t rgb) {
  const std::size_t stride = alpha ? 16U : 8U, colorAt = alpha ? 8U : 0U;
  const std::size_t size = textures[0].size();
  if (tunic >= kTunicCount || size == 0U || size % stride != 0U ||
      std::any_of(textures.begin(), textures.end(), [size](auto texture) { return texture.size() != size; }))
    return {};
  // The cloth: the largest channel difference between the three tunics.
  return Recolor(textures[tunic], alpha, rgb, [&](std::size_t at, const Etc1Texels &) {
    std::array<Etc1Texels, kTunicCount> blocks{};
    for (std::size_t index = 0; index < kTunicCount; ++index)
      blocks[index] = DecodeEtc1Block(ReadBlock(textures[index], at + colorAt));
    ClothWeights cloth{};
    for (std::size_t texel = 0; texel < 16U; ++texel) {
      int difference = 0;
      for (std::size_t a = 0; a < kTunicCount; ++a)
        for (std::size_t b = a + 1U; b < kTunicCount; ++b)
          for (std::size_t channel = 0; channel < 3U; ++channel)
            difference = std::max(difference, std::abs(blocks[a][texel][channel] - blocks[b][texel][channel]));
      cloth[texel] = ClothWeight(difference);
    }
    return cloth;
  });
}

std::vector<std::uint8_t> RecolorGreenCloth(std::span<const std::uint8_t> texture, bool alpha, std::uint32_t rgb) {
  if (texture.empty() || texture.size() % (alpha ? 16U : 8U) != 0U) return {};
  // The cloth: how much greener than red and blue.
  return Recolor(texture, alpha, rgb, [](std::size_t, const Etc1Texels &texels) {
    ClothWeights cloth{};
    for (std::size_t texel = 0; texel < 16U; ++texel)
      cloth[texel] = ClothWeight(texels[texel][1] - std::max(texels[texel][0], texels[texel][2]));
    return cloth;
  });
}

} // namespace Oot3dNativeGame
