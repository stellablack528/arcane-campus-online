#pragma once

#include "application/world/FirstTermEngine.hpp"

#include <cstdint>

namespace storyforge { struct StoryPackage; }

namespace arcane::application::world {

class TaleStateTermStory final : public TermStory {
public:
    explicit TaleStateTermStory(const storyforge::StoryPackage* era = nullptr) : era_(era) {}

    bool hasClassroomAccident(const FirstTermState& state) const override;
    TermOutcome resolveAccident(const FirstTermState& state, TermAction action) const override;
    std::optional<TermOutcome> resolveForest(const FirstTermState& state, TermAction action) const override;
    std::string explore(FirstTermState& next, const std::string& location) const override;
    std::string onNewDay(const FirstTermState& next) const override;
    [[nodiscard]] std::string activateAvailableEvents(FirstTermState& next, std::uint32_t entropy) const;

private:
    const storyforge::StoryPackage* era_;
};

} // namespace arcane::application::world
