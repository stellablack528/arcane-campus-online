#pragma once

#include "CharacterDAO.hpp"
#include "StoryDAO.hpp"
#include "application/world/FirstTermEngine.hpp"

#include <QSet>
#include <QString>

namespace arcane::application::character {

struct Profile {
    QString name;
    QString house;
    QString gender;
    QString bloodStatus;
    QString hairColor;
    QString eyeColor;
    std::optional<database::CharacterWandRecord> wand;
    QSet<QString> completedChapters;
    QSet<QString> abilities;
    std::optional<world::FirstTermState> term;

    [[nodiscard]] bool knowsLevitation() const;
};

// Read model only: identity, wand and learned facts stay with their original stores.
class ProfileReader final {
public:
    explicit ProfileReader(std::shared_ptr<database::DBConnection> connection);
    [[nodiscard]] std::optional<Profile> load(std::uint64_t characterId,
        const std::optional<world::FirstTermState>& term) const;

private:
    std::shared_ptr<database::DBConnection> connection_;
    database::CharacterDAO characters_;
    database::StoryDAO stories_;
};

enum class LedgerDecision { Allowed, NotHere, Busy, AlreadyResolved, NeedsLevitation };

[[nodiscard]] bool isLibraryLedgerAction(world::TermAction action);
[[nodiscard]] std::optional<world::TermAction> libraryLedgerCommand(const QString& text);
[[nodiscard]] LedgerDecision checkLibraryLedger(const world::FirstTermState& term, const QString& scene,
                                                bool knowsLevitation, world::TermAction action);
[[nodiscard]] std::optional<world::FirstTermState> resolveLibraryLedger(const world::FirstTermState& term,
    const QString& scene, bool knowsLevitation, world::TermAction action);

} // namespace arcane::application::character
