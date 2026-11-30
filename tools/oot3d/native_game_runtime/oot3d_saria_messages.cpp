// SPDX-License-Identifier: GPL-2.0-or-later
#include "oot3d_saria_messages.h"

#include "oot3d_saria_messages_data.h"

#include <algorithm>
#include <cstdio>
#include <unordered_map>

namespace Oot3dNativeGame::SariaMessages {
namespace {

std::uint32_t Read32(std::span<const std::uint8_t> bytes, std::size_t at) {
  return static_cast<std::uint32_t>(bytes[at]) | (static_cast<std::uint32_t>(bytes[at + 1]) << 8U) |
         (static_cast<std::uint32_t>(bytes[at + 2]) << 16U) | (static_cast<std::uint32_t>(bytes[at + 3]) << 24U);
}
void Write32(std::vector<std::uint8_t> &bytes, std::size_t at, std::uint32_t value) {
  for (unsigned i = 0; i < 4U; ++i) bytes[at + i] = static_cast<std::uint8_t>(value >> (8U * i));
}
std::uint32_t Align4(std::uint32_t value) { return (value + 3U) & ~3U; }

bool RenderPieces(std::span<const Piece> pieces, const Labels &labels, std::vector<std::uint8_t> &out) {
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    const Piece &piece = pieces[i];
    switch (piece.Kind) {
    case PieceKind::Text:
      out.insert(out.end(), piece.Text.begin(), piece.Text.end());
      break;
    case PieceKind::Label: {
      const auto text = labels[Index(piece.Name)].View();
      if (text.empty()) return false;
      out.insert(out.end(), text.begin(), text.end());
      break;
    }
    case PieceKind::IfBound: {
      if (pieces.size() - i - 1U < static_cast<std::size_t>(piece.Then) + piece.Else) return false;
      const bool bound = labels[Index(piece.Name)].Size != 0U;
      const auto branch = pieces.subspan(i + 1U + (bound ? 0U : piece.Then), bound ? piece.Then : piece.Else);
      if (!RenderPieces(branch, labels, out)) return false;
      i += static_cast<std::size_t>(piece.Then) + piece.Else;
      break;
    }
    }
  }
  return true;
}

std::uint32_t MaxPieces(std::span<const Piece> pieces) noexcept {
  std::uint32_t size = 0U;
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    const Piece &piece = pieces[i];
    switch (piece.Kind) {
    case PieceKind::Text:
      size += static_cast<std::uint32_t>(piece.Text.size());
      break;
    case PieceKind::Label:
      size += kLabelBytes;
      break;
    case PieceKind::IfBound: {
      const std::size_t then = std::min<std::size_t>(piece.Then, pieces.size() - i - 1U);
      const std::size_t other = std::min<std::size_t>(piece.Else, pieces.size() - i - 1U - then);
      size += std::max(MaxPieces(pieces.subspan(i + 1U, then)), MaxPieces(pieces.subspan(i + 1U + then, other)));
      i += then + other;
      break;
    }
    }
  }
  return size;
}

} // namespace

std::span<const Catalog> Catalogs() noexcept { return kCatalogs; }

bool Render(std::span<const std::uint8_t> original, const Message &message, const Labels &labels,
            std::vector<std::uint8_t> &out) {
  out.clear();
  if (original.size() != message.Size) return false;
  std::size_t cursor = 0U;
  for (const Edit &edit : message.Edits) {
    if (edit.Offset < cursor || edit.Offset > original.size() || edit.Remove > original.size() - edit.Offset)
      return false;
    out.insert(out.end(), original.begin() + static_cast<std::ptrdiff_t>(cursor),
               original.begin() + static_cast<std::ptrdiff_t>(edit.Offset));
    if (!RenderPieces(edit.Insert, labels, out)) return false;
    cursor = static_cast<std::size_t>(edit.Offset) + edit.Remove;
  }
  out.insert(out.end(), original.begin() + static_cast<std::ptrdiff_t>(cursor), original.end());
  return true;
}

std::uint32_t MaxRenderedSize(const Message &message) noexcept {
  std::uint32_t size = message.Size;
  for (const Edit &edit : message.Edits) size = size - std::min(size, edit.Remove) + MaxPieces(edit.Insert);
  return size;
}

std::optional<Table> BuildTable(std::span<const std::uint8_t> qm, std::span<const Catalog> catalogs,
                                const Labels &labels, std::string *error) {
  const auto fail = [&](std::string message) -> std::optional<Table> {
    if (error != nullptr) *error = std::move(message);
    return std::nullopt;
  };
  if (qm.size() < 16U || qm.size() > 16U * 1024U * 1024U || Read32(qm, 0) != 0x4D51U || Read32(qm, 4) != 4U)
    return fail("not a QM message table");
  const std::uint32_t count = Read32(qm, 8);
  if (count == 0U || count > (qm.size() - 16U) / 96U) return fail("invalid QM record count");
  const std::size_t tableEnd = 16U + static_cast<std::size_t>(count) * 96U;
  std::unordered_map<std::uint32_t, std::uint32_t> records;
  for (std::uint32_t i = 0; i < count; ++i) records.emplace(Read32(qm, 16U + i * 96U), i);

  Table table;
  table.Bytes.assign(qm.begin(), qm.end());
  table.Bytes.resize(Align4(static_cast<std::uint32_t>(table.Bytes.size())), 0U);
  std::vector<std::uint8_t> rendered;
  for (const Catalog &catalog : catalogs) {
    // Every message of the catalog must be the audited text, or none changes.
    std::string differs;
    for (const Message &message : catalog.Messages) {
      const auto record = records.find(message.Id);
      if (record == records.end()) {
        differs = "no message";
      } else {
        const std::size_t field = 16U + record->second * 96U + 16U + catalog.Slot * 8U;
        const std::uint32_t offset = Read32(qm, field), size = Read32(qm, field + 4U);
        if (size != message.Size || offset < tableEnd || offset > qm.size() || size > qm.size() - offset ||
            Fingerprint(qm.subspan(offset, size)) != message.Fingerprint)
          differs = "differs";
      }
      if (!differs.empty()) {
        char id[8];
        std::snprintf(id, sizeof(id), "%04X", message.Id);
        table.Skipped.push_back(std::string(catalog.Name) + ": 0x" + id + " " + differs);
        break;
      }
    }
    if (!differs.empty()) continue;
    for (const Message &message : catalog.Messages) {
      const std::uint32_t record = records.at(message.Id);
      const std::size_t field = 16U + record * 96U + 16U + catalog.Slot * 8U;
      const std::uint32_t offset = Read32(qm, field);
      const auto original = qm.subspan(offset, message.Size);
      Slot slot;
      slot.Id = message.Id;
      slot.Record = record;
      slot.Language = catalog.Slot;
      slot.Offset = static_cast<std::uint32_t>(table.Bytes.size());
      slot.Capacity = Align4(std::max(MaxRenderedSize(message), message.Size));
      slot.Edits = &message;
      slot.Original = static_cast<std::uint32_t>(table.Originals.size());
      slot.OriginalSize = message.Size;
      table.Originals.insert(table.Originals.end(), original.begin(), original.end());
      // Unbound labels: the game's text, until they are bound.
      if (!Render(original, message, labels, rendered)) rendered.assign(original.begin(), original.end());
      table.Bytes.resize(table.Bytes.size() + slot.Capacity, 0U);
      std::copy(rendered.begin(), rendered.end(), table.Bytes.begin() + slot.Offset);
      Write32(table.Bytes, field, slot.Offset);
      Write32(table.Bytes, field + 4U, static_cast<std::uint32_t>(rendered.size()));
      table.Slots.push_back(slot);
    }
    table.Applied.emplace_back(catalog.Name);
  }
  if (table.Applied.empty())
    return fail(table.Skipped.empty() ? "no catalog" : "no catalog matches (" + table.Skipped.front() + ")");
  table.Signature = static_cast<std::uint32_t>(table.Bytes.size());
  table.Bytes.resize(table.Bytes.size() + 8U);
  Write32(table.Bytes, table.Signature, kSignature0);
  Write32(table.Bytes, table.Signature + 4U, kSignature1);
  std::stable_sort(table.Slots.begin(), table.Slots.end(),
                   [](const Slot &a, const Slot &b) { return a.Id < b.Id; });
  return table;
}

} // namespace Oot3dNativeGame::SariaMessages
