// Tunic colours (oot3d_tunic_colors.h): the config file, the ETC1 block codec
// and the recolouring of a tunic palette on synthetic textures (three tunics
// of one cloth and a belt the same in all three).
#include "oot3d_tunic_colors.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace {
using namespace Oot3dNativeGame;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}

std::uint64_t BlockAt(const std::vector<std::uint8_t> &bytes, std::size_t at) {
  std::uint64_t block = 0U;
  for (std::size_t i = 0; i < 8U; ++i) block |= std::uint64_t{bytes[at + i]} << (8U * i);
  return block;
}

void PutBlock(std::vector<std::uint8_t> &bytes, std::uint64_t block) {
  for (std::size_t i = 0; i < 8U; ++i) bytes.push_back(static_cast<std::uint8_t>(block >> (8U * i)));
}

double SquaredError(const Etc1Texels &a, const Etc1Texels &b) {
  double error = 0.0;
  for (std::size_t texel = 0; texel < 16U; ++texel)
    for (std::size_t channel = 0; channel < 3U; ++channel) {
      const double difference = static_cast<double>(a[texel][channel]) - b[texel][channel];
      error += difference * difference;
    }
  return error / 48.0;
}

void TestConfig() {
  const TunicColors parsed = ParseTunicColors(" kokiri = #953080\r\ngoron=default\nzora=ff00FF\nnoise\n");
  Require(parsed[0] == MakeTunicColor(0x953080U) && parsed[1] == kTunicDefault && parsed[2] == MakeTunicColor(0xFF00FFU),
          "the file's colours");
  Require(ParseTunicColors("kokiri=12345\ngoron=GGGGGG\nzora=\n") == TunicColors{}, "bad colours are the game's");
  Require(ParseTunicColors(FormatTunicColors(parsed)) == parsed, "format then parse");
  Require(FormatTunicColors(parsed) == "kokiri=953080\ngoron=default\nzora=FF00FF\n", "the file's lines");
  Require(TunicColorCustom(MakeTunicColor(0U)) && !TunicColorCustom(kTunicDefault), "black is a colour");

  const auto folder = std::filesystem::temp_directory_path() / "oot3d_tunic_colors_tests";
  std::filesystem::remove_all(folder);
  Require(ReadTunicColors(folder) == TunicColors{}, "no file: the game's colours");
  Require(SaveTunicColors(folder, parsed) && ReadTunicColors(folder) == parsed, "saved and read back");
  Require(SaveTunicColors(folder, {}) && !std::filesystem::exists(folder / kTunicColorsConfigName),
          "the game's colours remove the file");
  std::filesystem::remove_all(folder);

  const TunicColors colors{MakeTunicColor(1U), MakeTunicColor(2U), MakeTunicColor(3U)};
  Require(PoseTunicColor(colors, 2, 0U) == colors[2] && PoseTunicColor(colors, 1, 0U) == colors[1],
          "the worn tunic's colour");
  Require(PoseTunicColor(colors, 2, 1U) == colors[0] && PoseTunicColor(colors, 7, 0U) == colors[0] &&
              PoseTunicColor(colors, -1, 0U) == colors[0],
          "a child or an unknown tunic: the Kokiri colour");
  for (const TunicPreset &preset : kTunicPresets) Require(preset.Rgb <= 0xFFFFFFU, "a preset's colour");
}

void TestCodec() {
  // A flat colour, a gradient and a two-colour split encode closely.
  Etc1Texels flat{}, gradient{}, split{};
  for (std::size_t texel = 0; texel < 16U; ++texel) {
    flat[texel] = {120, 40, 200};
    gradient[texel] = {static_cast<std::uint8_t>(30 + texel * 8), static_cast<std::uint8_t>(90 + texel * 4),
                       static_cast<std::uint8_t>(20 + texel)};
    split[texel] = texel < 8U ? Etc1Texel{200, 30, 30} : Etc1Texel{30, 30, 200};
  }
  Require(SquaredError(DecodeEtc1Block(EncodeEtc1Block(flat)), flat) < 16.0, "a flat block");
  Require(SquaredError(DecodeEtc1Block(EncodeEtc1Block(gradient)), gradient) < 64.0, "a gradient block");
  Require(SquaredError(DecodeEtc1Block(EncodeEtc1Block(split)), split) < 64.0, "a split block");
  // Decoding a block the encoder made, then encoding it again, keeps it.
  const Etc1Texels once = DecodeEtc1Block(EncodeEtc1Block(gradient));
  Require(SquaredError(DecodeEtc1Block(EncodeEtc1Block(once)), once) < 4.0, "an encoded block encodes again");
  // The decoder's layout: a flipped individual block, base 0xF/0x0 red, table 0.
  const std::uint64_t block = std::uint64_t{0xF} << 60U | std::uint64_t{1} << 32U;
  const Etc1Texels decoded = DecodeEtc1Block(block);
  Require(decoded[0] == Etc1Texel{255, 2, 2} && decoded[1] == Etc1Texel{255, 2, 2} &&
              decoded[2] == Etc1Texel{2, 2, 2} && decoded[3] == Etc1Texel{2, 2, 2},
          "flipped halves split along y (texel 4x + y)");
}

// Three tunics of 64 blocks: 48 of cloth, shaded per texel in each tunic's
// hue, then 16 of belt, the same in all three. `alpha`: ETC1A4 blocks with
// their alpha words.
std::array<std::vector<std::uint8_t>, kTunicCount> Tunics(bool alpha) {
  std::array<std::vector<std::uint8_t>, kTunicCount> tunics;
  for (std::size_t block = 0; block < 64U; ++block)
    for (std::size_t tunic = 0; tunic < kTunicCount; ++tunic) {
      Etc1Texels texels{};
      for (std::size_t texel = 0; texel < 16U; ++texel) {
        const int shade = static_cast<int>((block * 7U + texel * 3U) % 41U) - 20;
        const auto c = [](int value) { return static_cast<std::uint8_t>(std::clamp(value, 0, 255)); };
        if (block >= 48U)
          texels[texel] = {120, 60, 30};
        else if (tunic == 0U)
          texels[texel] = {c(10), c(105 + shade), c(15)};
        else if (tunic == 1U)
          texels[texel] = {c(112 + shade), c(3), c(5)};
        else
          texels[texel] = {c(5), c(26), c(110 + shade)};
      }
      if (alpha) PutBlock(tunics[tunic], 0x0123456789ABCDEFULL + block);
      PutBlock(tunics[tunic], EncodeEtc1Block(texels));
    }
  return tunics;
}

void TestRecolor(bool alpha) {
  const auto tunics = Tunics(alpha);
  const std::size_t stride = alpha ? 16U : 8U, colorAt = alpha ? 8U : 0U;
  for (std::size_t tunic = 0; tunic < kTunicCount; ++tunic) {
    const std::uint32_t rgb = tunic == 0U ? 0x953080U : tunic == 1U ? 0xE0D860U : 0x303030U;
    const auto recoloured = RecolorTunicTexture({tunics[0], tunics[1], tunics[2]}, alpha, tunic, rgb);
    Require(recoloured.size() == tunics[tunic].size(), "the recoloured texture's size");
    std::array<double, 3> sum{};
    for (std::size_t block = 0; block < 64U; ++block) {
      const std::size_t at = block * stride;
      if (alpha)
        Require(BlockAt(recoloured, at) == BlockAt(tunics[tunic], at), "an ETC1A4 block's alpha changed");
      if (block >= 48U) {
        Require(BlockAt(recoloured, at + colorAt) == BlockAt(tunics[tunic], at + colorAt), "the belt changed");
        continue;
      }
      for (const Etc1Texel &texel : DecodeEtc1Block(BlockAt(recoloured, at + colorAt)))
        for (std::size_t channel = 0; channel < 3U; ++channel) sum[channel] += texel[channel];
    }
    const std::array<double, 3> target{static_cast<double>(rgb >> 16U), static_cast<double>(rgb >> 8U & 0xFFU),
                                       static_cast<double>(rgb & 0xFFU)};
    for (std::size_t channel = 0; channel < 3U; ++channel)
      Require(std::fabs(sum[channel] / (48.0 * 16.0) - target[channel]) < 12.0, "the cloth's mean is the colour");
  }
  // Textures of other sizes, or not whole blocks, are refused.
  std::vector<std::uint8_t> shorter(tunics[1].begin(), tunics[1].end() - static_cast<std::ptrdiff_t>(stride));
  Require(RecolorTunicTexture({tunics[0], shorter, tunics[2]}, alpha, 0U, 0x953080U).empty(), "sizes differ");
  std::vector<std::uint8_t> odd(tunics[0].begin(), tunics[0].begin() + 12);
  Require(RecolorTunicTexture({odd, odd, odd}, alpha, 0U, 0x953080U).empty(), "not whole blocks");
  Require(RecolorTunicTexture({tunics[0], tunics[1], tunics[2]}, alpha, 3U, 0x953080U).empty(), "no fourth tunic");
  // Three equal textures have no cloth: returned as they are.
  Require(RecolorTunicTexture({tunics[0], tunics[0], tunics[0]}, alpha, 0U, 0x953080U) == tunics[0],
          "no cloth, no change");
}

// Child Link's textures: green cloth recoloured, skin and belt kept.
void TestGreenCloth() {
  std::vector<std::uint8_t> texture;
  for (std::size_t block = 0; block < 64U; ++block) {
    Etc1Texels texels{};
    for (std::size_t texel = 0; texel < 16U; ++texel) {
      const auto shade = static_cast<std::uint8_t>(90 + (block * 5U + texel * 3U) % 31U);
      texels[texel] = block < 32U   ? Etc1Texel{12, shade, 18}
                      : block < 48U ? Etc1Texel{230, 180, 140}
                                    : Etc1Texel{120, 60, 30};
    }
    PutBlock(texture, EncodeEtc1Block(texels));
  }
  const auto recoloured = RecolorGreenCloth(texture, false, 0x953080U);
  Require(recoloured.size() == texture.size(), "the child texture's size");
  std::array<double, 3> sum{};
  for (std::size_t block = 0; block < 64U; ++block) {
    if (block >= 32U) {
      Require(BlockAt(recoloured, block * 8U) == BlockAt(texture, block * 8U), "skin or belt changed");
      continue;
    }
    for (const Etc1Texel &texel : DecodeEtc1Block(BlockAt(recoloured, block * 8U)))
      for (std::size_t channel = 0; channel < 3U; ++channel) sum[channel] += texel[channel];
  }
  const std::array<double, 3> target{0x95, 0x30, 0x80};
  for (std::size_t channel = 0; channel < 3U; ++channel)
    Require(std::fabs(sum[channel] / (32.0 * 16.0) - target[channel]) < 12.0, "the child cloth's mean is the colour");
  Require(RecolorGreenCloth(std::span<const std::uint8_t>(texture.data(), 12U), false, 0x953080U).empty(),
          "not whole blocks");
}

} // namespace

int main() {
  TestConfig();
  TestCodec();
  TestRecolor(false);
  TestRecolor(true);
  TestGreenCloth();
  std::cout << "oot3d_tunic_colors_tests: ok\n";
  return 0;
}
