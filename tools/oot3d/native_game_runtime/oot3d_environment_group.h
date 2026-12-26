#pragma once
#include "fast/oot3d/ui_i18n.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace Oot3dNativeGame {
enum class SceneEnvironmentGroup : uint8_t { Indoor, TimeFlows, TimeAtEntry, FixedTime };
inline constexpr std::array<const char*, 4> kEnvironmentGroupIds{
    "indoor", "outdoor-time-flows", "outdoor-time-at-entry", "outdoor-fixed-time"};
inline constexpr std::array<const char*, 4> kEnvironmentGroupLabels{
    "Indoor", "Outdoor, time flows", "Outdoor, time at entry", "Outdoor, fixed time"};
inline const char* EnvironmentGroupId(SceneEnvironmentGroup group) { return kEnvironmentGroupIds.at(size_t(group)); }
inline const char* EnvironmentGroupLabel(SceneEnvironmentGroup group) {
  switch (group) {
  case SceneEnvironmentGroup::Indoor: return Fast::Oot3d::UiI18n::Tr("Indoor");
  case SceneEnvironmentGroup::TimeFlows: return Fast::Oot3d::UiI18n::Tr("Outdoor, time flows");
  case SceneEnvironmentGroup::TimeAtEntry: return Fast::Oot3d::UiI18n::Tr("Outdoor, time at entry");
  case SceneEnvironmentGroup::FixedTime: return Fast::Oot3d::UiI18n::Tr("Outdoor, fixed time");
  }
  return Fast::Oot3d::UiI18n::Tr("Indoor");
}
inline std::optional<SceneEnvironmentGroup> ParseEnvironmentGroup(std::string_view id) {
  for (size_t i = 0; i < kEnvironmentGroupIds.size(); ++i)
    if (id == kEnvironmentGroupIds[i]) return SceneEnvironmentGroup(i);
  return {};
}
// DefaultScene and DefaultGroup: the release's read-only profiles
// (resources/environments), each after the user's file of the same level.
enum class SceneEnvironmentSource : uint8_t { Scene, Group, Base, Day, DefaultScene, DefaultGroup };
inline const char* EnvironmentSourceLabel(SceneEnvironmentSource source) {
  using Fast::Oot3d::UiI18n::Tr;
  switch (source) {
  case SceneEnvironmentSource::Scene: return Tr("Scene's own");
  case SceneEnvironmentSource::Group: return Tr("Group standard");
  case SceneEnvironmentSource::Base: return Tr("Base");
  case SceneEnvironmentSource::Day: return Tr("Day result");
  case SceneEnvironmentSource::DefaultScene: return Tr("TriAevum default (scene)");
  case SceneEnvironmentSource::DefaultGroup: return Tr("TriAevum default (group)");
  }
  return Tr("Base");
}
} // namespace Oot3dNativeGame
