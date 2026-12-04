#include "application/character/CharacterProfile.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <utility>

namespace arcane::application::character {
namespace {
using namespace Qt::StringLiterals;
const auto kLevitation = u"levitation_mastered"_s;
}

bool Profile::knowsLevitation() const { return abilities.contains(kLevitation); }

ProfileReader::ProfileReader(std::shared_ptr<database::DBConnection> connection)
    : connection_(std::move(connection)), characters_(connection_), stories_(connection_) {}

std::optional<Profile> ProfileReader::load(std::uint64_t characterId,
    const std::optional<world::FirstTermState>& term) const
{
    if (!connection_ || !characterId) return std::nullopt;
    const auto record = characters_.getCharacterById(characterId);
    if (!record) return std::nullopt;
    const auto chapters = connection_->query(
        "SELECT chapter_id, state_json, flags FROM character_story_states "
        "WHERE character_id = ? AND status = 'completed'", {std::to_string(characterId)});
    if (!chapters) return std::nullopt;

    Profile profile;
    profile.name = QString::fromStdString(record->nickname);
    profile.house = QString::fromStdString(record->house);
    profile.gender = QString::fromStdString(record->gender);
    profile.bloodStatus = QString::fromStdString(record->bloodStatus);
    profile.hairColor = QString::fromStdString(record->hairColor);
    profile.eyeColor = QString::fromStdString(record->eyeColor);
    profile.wand = stories_.getWand(characterId);
    profile.term = term;
    for (const auto& row : chapters->rows) {
        const auto chapter = QString::fromStdString(row.at("chapter_id"));
        profile.completedChapters.insert(chapter);
        if (chapter != u"first_charms_lesson"_s) continue;
        const auto saved = QJsonDocument::fromJson(QByteArray::fromStdString(row.at("state_json")));
        const auto flags = saved.object().value(u"flags"_s);
        const bool known = flags.isArray() ? flags.toArray().contains(QJsonValue(kLevitation))
            : (saved.isObject() || row.at("state_json").empty()) && flags.isUndefined()
                && QString::fromStdString(row.at("flags")).split(u';').contains(kLevitation);
        if (known) profile.abilities.insert(kLevitation);
    }
    return profile;
}

bool isLibraryLedgerAction(world::TermAction action)
{
    return action == world::TermAction::CatchLibraryLedger || action == world::TermAction::AskAboutLibraryLedger;
}

std::optional<world::TermAction> libraryLedgerCommand(const QString& text)
{
    const auto command = text.trimmed().toCaseFolded();
    if (command == u"用漂浮咒托住借阅册"_s || command == u"托住借阅册"_s || command == u"cast levitation on the ledger"_s)
        return world::TermAction::CatchLibraryLedger;
    if (command == u"请同学帮忙接住借阅册"_s || command == u"请同学接住借阅册"_s || command == u"ask for help with the ledger"_s)
        return world::TermAction::AskAboutLibraryLedger;
    return std::nullopt;
}

LedgerDecision checkLibraryLedger(const world::FirstTermState& term, const QString& scene,
                                 bool knowsLevitation, world::TermAction action)
{
    if (!isLibraryLedgerAction(action) || scene != u"library"_s) return LedgerDecision::NotHere;
    if (term.accidentPending || term.forestChoice || term.critical) return LedgerDecision::Busy;
    if (term.libraryLedger != world::LibraryLedgerOutcome::Unresolved) return LedgerDecision::AlreadyResolved;
    if (action == world::TermAction::CatchLibraryLedger && !knowsLevitation) return LedgerDecision::NeedsLevitation;
    return LedgerDecision::Allowed;
}

std::optional<world::FirstTermState> resolveLibraryLedger(const world::FirstTermState& term,
    const QString& scene, bool knowsLevitation, world::TermAction action)
{
    if (checkLibraryLedger(term, scene, knowsLevitation, action) != LedgerDecision::Allowed) return std::nullopt;
    auto next = term;
    next.libraryLedger = action == world::TermAction::CatchLibraryLedger
        ? world::LibraryLedgerOutcome::Levitation : world::LibraryLedgerOutcome::Help;
    return next;
}

} // namespace arcane::application::character
