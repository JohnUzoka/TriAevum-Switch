// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): its controller messages.
// Ported from SariaUI's message_patch.h and control_swap_text.h
// (tgacquin/oot3d-sariaui 40703bf5, GPL-2.0-or-later) for the EUR game.
//
// SariaUI rewrites the 78 messages that teach the touch screen (Tap the
// Items icon on the lower screen..., the I/II slot icons) into controller
// instructions, in English, French and Spanish. Here the catalogs
// (tools/oot3d/sariaui/messages/*.json, compiled by build_saria_messages.py
// into oot3d_saria_messages_data.h) are regenerated against message/eu/eu.qm
// (English slot 2, French 4, Spanish 6; a USA dump's text is copied there at
// import) and name this port's controls, which are not SariaUI's: labels
// such as the item buttons, the pause pages' buttons or the D-pad direction
// of View/Navi are read from the bindings when the message is looked up
// (SariaUI's control_swap_text.h kept a variant per binding swap; here the
// variable spans are rendered from the bindings in use).
//
// Only the changed spans are compiled in, each message with the FNV-1a 64
// and size of the text it edits: the player's own eu.qm supplies the rest.
// BuildTable appends a slot per (message, language) after the file and points
// that language's record at it; the file's other bytes stay. A language whose
// text differs anywhere from the audited text (another dump, a translation
// mod) is left as it is. Each slot holds the longest rendering, so the game's
// copy can be rendered again in place (oot3d_saria_text.h).

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame::SariaMessages {

enum class Label : std::uint8_t {
  Item1,    // uses item slot I (the game's ZR)
  Item2,    // uses item slot II (the game's ZL)
  Equip1,   // assigns to I on the Items page
  Equip2,   // assigns to II on the Items page
  PagePrev, // pause page towards Gear
  PageNext, // pause page towards Map
  Pause,    // opens the pause pages (the game's START)
  View,     // View / Navi
  Ocarina,
  Minimap,  // hides the minimap
  Count,
};
inline constexpr std::size_t kLabelCount = static_cast<std::size_t>(Label::Count);

enum class PieceKind : std::uint8_t {
  Text,    // Text's bytes
  Label,   // the label Name
  IfBound, // the next Then pieces when Name is bound, else the Else pieces after them
};
struct Piece {
  PieceKind Kind;
  Label Name;
  std::uint8_t Then, Else;
  std::string_view Text;
};
// Removes Remove bytes at Offset of the original text and inserts Insert.
struct Edit {
  std::uint32_t Offset, Remove;
  std::span<const Piece> Insert;
};
struct Message {
  std::uint32_t Id;
  std::uint64_t Fingerprint; // FNV-1a 64 of the original text
  std::uint32_t Size;        // its bytes
  std::span<const Edit> Edits;
};
struct Catalog {
  std::string_view Name;
  std::uint32_t Slot; // eu.qm language slot
  std::span<const Message> Messages;
};
// The compiled English, French and Spanish catalogs.
std::span<const Catalog> Catalogs() noexcept;

// A label as it reads in the message: a button name or an icon (7F 24 n);
// empty when nothing is bound.
inline constexpr std::size_t kLabelBytes = 4U;
struct LabelText {
  std::array<char, kLabelBytes> Bytes{};
  std::uint8_t Size = 0U;
  constexpr std::string_view View() const noexcept { return {Bytes.data(), Size}; }
  constexpr bool operator==(const LabelText &other) const noexcept { return View() == other.View(); }
};
constexpr LabelText TextLabel(std::string_view text) noexcept {
  LabelText label;
  if (text.size() > kLabelBytes) return label;
  for (std::size_t i = 0; i < text.size(); ++i) label.Bytes[i] = text[i];
  label.Size = static_cast<std::uint8_t>(text.size());
  return label;
}
// The message parts atlas's icon n (message/sprite.qsp sprite 100 + n).
constexpr LabelText IconLabel(std::uint8_t icon) noexcept {
  LabelText label;
  label.Bytes = {'\x7F', '\x24', static_cast<char>(icon), 0};
  label.Size = 3U;
  return label;
}
inline constexpr std::uint8_t kIconCirclePad = 0x00U;
inline constexpr std::uint8_t kIconDpadUp = 0x02U, kIconDpadRight = 0x03U, kIconDpadDown = 0x04U,
                              kIconDpadLeft = 0x05U;
using Labels = std::array<LabelText, kLabelCount>;
inline constexpr std::size_t Index(Label label) noexcept { return static_cast<std::size_t>(label); }

inline std::uint64_t Fingerprint(std::span<const std::uint8_t> bytes) noexcept {
  std::uint64_t hash = 14695981039346656037ULL;
  for (const auto byte : bytes) hash = (hash ^ byte) * 1099511628211ULL;
  return hash;
}

// The message with its edits into `out`, labels from `labels`; false if a
// label outside an IfBound is unbound (or the text is not the catalog's).
bool Render(std::span<const std::uint8_t> original, const Message &message, const Labels &labels,
            std::vector<std::uint8_t> &out);
// The longest rendering of the message (every label kLabelBytes long, the
// longer branch of each IfBound).
std::uint32_t MaxRenderedSize(const Message &message) noexcept;

// One message's text in one language, appended after the file.
struct Slot {
  std::uint32_t Id = 0U;
  std::uint32_t Record = 0U;   // its record's index in the table
  std::uint32_t Language = 0U; // eu.qm slot
  std::uint32_t Offset = 0U;   // of the slot in the file
  std::uint32_t Capacity = 0U;
  const Message *Edits = nullptr;
  std::uint32_t Original = 0U; // of the original text in Table::Originals
  std::uint32_t OriginalSize = 0U;
};
// The file's last 8 bytes: Signature words at Table::Signature.
inline constexpr std::uint32_t kSignature0 = 0x49524153U; // "SARI"
inline constexpr std::uint32_t kSignature1 = 0x54585441U; // "ATXT"
struct Table {
  std::vector<std::uint8_t> Bytes; // the patched eu.qm
  std::vector<Slot> Slots;         // sorted by Id
  std::vector<std::uint8_t> Originals;
  std::uint32_t Signature = 0U;
  std::vector<std::string> Applied; // catalog names
  std::vector<std::string> Skipped; // "french: 0x1036 differs"
};
// eu.qm with the catalogs whose every message matches, rendered with
// `labels`; nullopt when the file is not a QM table or no catalog applies
// (`error` says why).
std::optional<Table> BuildTable(std::span<const std::uint8_t> qm, std::span<const Catalog> catalogs,
                                const Labels &labels, std::string *error);

} // namespace Oot3dNativeGame::SariaMessages
