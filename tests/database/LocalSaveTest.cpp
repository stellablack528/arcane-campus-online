#include "CharacterDAO.hpp"
#include "InventoryDAO.hpp"
#include "LocalSaveBootstrap.hpp"
#include "LocationDAO.hpp"
#include "StoryDAO.hpp"
#include "UserDAO.hpp"
#include "application/diagon_alley/DiagonAlleyCatalog.hpp"
#include "application/character/CharacterProfile.hpp"
#include "application/world/FirstTermStore.hpp"
#include "application/service/SessionService.hpp"
#include "application/story/StoryContentLoader.hpp"
#include "application/story/StoryRuntimeService.hpp"
#include "application/story/adapters/DiagonAlleyChapterAdapter.hpp"
#include "application/story/persistence/StoryPersistenceService.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>

#include <iostream>

namespace database = arcane::database;
namespace story = arcane::application::story;
namespace player = arcane::application::character;
namespace world = arcane::application::world;

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    QDir().mkpath(QStringLiteral("test-results"));
    QTemporaryDir folder(
        QDir::current().filePath(QStringLiteral("test-results/local-save-XXXXXX")));
    if (!folder.isValid())
        return 1;
    const auto path =
        std::filesystem::path((folder.path() + QStringLiteral("/campus.sqlite")).toStdWString());
    story::StoryContentLoader loader;
    const auto loaded = loader.loadFile(QStringLiteral(":/story/chapters/turning_pages.json"));
    if (!loaded.chapter)
        return 12;
    const auto chapter = *loaded.chapter;
    arcane::application::diagon_alley::DiagonAlleyCatalog catalog;
    if (!catalog.load())
        return 17;
    const auto alleyChapter = story::adapters::DiagonAlleyChapterAdapter{}.build(catalog);
    std::uint64_t characterId = 0;
    std::string error;
    {
        auto connection = database::LocalSaveBootstrap::open(path, &error);
        if (!connection) {
            std::cerr << "local save " << path.string() << ": " << error << '\n';
            return 2;
        }
        const auto courtyard =
            connection->query("SELECT room_id FROM rooms WHERE room_name = 'Courtyard'");
        const auto wandItem = connection->query("SELECT item_id FROM items WHERE item_id = 1");
        if (!courtyard || courtyard->rows.empty() || !wandItem || wandItem->rows.empty())
            return 3;

        auto users = std::make_shared<database::UserDAO>(connection);
        auto characters = std::make_shared<database::CharacterDAO>(connection);
        auto inventory = std::make_shared<database::InventoryDAO>(connection);
        arcane::application::service::SessionService enrollment(users, characters, inventory);
        arcane::application::dto::EnrollmentRequestDTO request;
        request.username = "local_first_year";
        request.nickname = "Local First Year";
        request.house = "Ravenclaw";
        request.gender = "other";
        request.bloodStatus = "halfblood";
        if (!enrollment.registerStudent(request).success)
            return 4;
        const auto createdUser = users->getUserByName(request.username);
        if (!createdUser)
            return 5;
        const auto createdCharacter = characters->getCharacterByUserId(createdUser->userId);
        if (!createdCharacter)
            return 7;
        characterId = createdCharacter->characterId;

        database::StoryDAO progress(connection);
        database::CharacterWandRecord wand;
        wand.characterId = characterId;
        wand.woodId = "oak";
        wand.coreId = "phoenix";
        wand.woodName = "Oak";
        wand.coreName = "Phoenix feather";
        wand.lengthInches = 11.0;
        wand.flexibility = "supple";
        wand.handleStyle = "plain";
        wand.finish = "polished";
        wand.colorTone = "brown";
        if (!progress.upsertWand(wand) || !progress.markWandClaimed(characterId))
            return 8;
        player::ProfileReader profileReader(connection);
        world::FirstTermState term;
        term.eraId = "parents";
        term.explorationScene = "library";
        const auto library = QStringLiteral("library");
        const auto beforeClass = profileReader.load(characterId, term);
        if (!beforeClass || beforeClass->name != QLatin1String("Local First Year")
            || !beforeClass->wand || !beforeClass->wand->claimed || beforeClass->knowsLevitation()
            || player::resolveLibraryLedger(term, library, beforeClass->knowsLevitation(), world::TermAction::CatchLibraryLedger)) return 21;
        const auto help = player::resolveLibraryLedger(term, library, false, world::TermAction::AskAboutLibraryLedger);
        if (!help || help->libraryLedger != world::LibraryLedgerOutcome::Help || help->phase != term.phase
            || help->reputation != term.reputation || help->subjects != term.subjects) return 22;
        if (!progress.upsertStoryState(
                {characterId, "prologue", "diagon_alley", "diagon_alley_arrival", ""}))
            return 9;
        if (!progress.upsertStoryState(
                {characterId, "diagon_alley_shopping", "street", "active", "wand"}))
            return 18;
        database::LocationDAO locations(connection);
        if (!locations.upsertLocation(characterId, 1, 0, 0, true))
            return 10;
        if (!connection->execute(
                "INSERT INTO character_story_states "
                "(character_id, chapter_id, scene_id, stage, flags, status, "
                "state_json) "
                "VALUES (?, 'first_charms_lesson', 'charms_classroom', "
                "'completed', '', "
                "'completed', ?)",
                {std::to_string(characterId),
                 R"({"flags":["levitation_mastered","main_story_complete","open_world_handoff_ready"]})"}))
            return 11;
        const auto afterClass = profileReader.load(characterId, term);
        if (!afterClass || !afterClass->knowsLevitation()
            || !afterClass->completedChapters.contains(QStringLiteral("first_charms_lesson"))) return 23;
        if (player::checkLibraryLedger(term, QStringLiteral("great_hall"), true, world::TermAction::CatchLibraryLedger)
                != player::LedgerDecision::NotHere
            || player::libraryLedgerCommand(QStringLiteral("Cast Levitation on the ledger")) != world::TermAction::CatchLibraryLedger
            || player::libraryLedgerCommand(QStringLiteral("请同学帮忙接住借阅册")) != world::TermAction::AskAboutLibraryLedger
            || player::libraryLedgerCommand(QStringLiteral("你看过那本借阅册吗？"))) return 24;
        auto busy = term;
        busy.critical = true;
        if (player::resolveLibraryLedger(busy, library, true, world::TermAction::CatchLibraryLedger)) return 25;
        const auto cast = player::resolveLibraryLedger(term, library, true, world::TermAction::CatchLibraryLedger);
        if (!cast || cast->libraryLedger != world::LibraryLedgerOutcome::Levitation
            || player::resolveLibraryLedger(*cast, library, true, world::TermAction::AskAboutLibraryLedger)
            || !world::FirstTermStore(connection).save(characterId, *cast)) return 26;

        story::persistence::StoryPersistenceService persistence(connection);
        const auto alleyRestored = persistence.load(alleyChapter, characterId);
        if (!alleyRestored.success || !alleyRestored.found ||
            !alleyRestored.state.flags.contains(QStringLiteral("wand")))
            return 19;
        story::StoryRuntimeService alleyRuntime;
        alleyRuntime.setCommitter([&persistence](const story::ChapterDefinition &definition,
                                                 const story::StoryRuntimeState &state,
                                                 const story::StoryExecutionResult &result,
                                                 QString &commitError) {
            return persistence.commit(definition, state, result, commitError);
        });
        if (!alleyRuntime.start(alleyChapter, alleyRestored.state) ||
            !alleyRuntime.submitAction(QStringLiteral("enter_flourish_and_blotts"))) {
            std::cerr << connection->lastError() << '\n';
            return 20;
        }
        // Fail the final write of a real SQLite transaction, after inventory, gold and chapter updates.
        if (!connection->execute(
                "CREATE TEMP TRIGGER reject_book_purchase BEFORE INSERT ON story_event_log "
                "WHEN NEW.action_id = 'buy_first_year_books' "
                "BEGIN SELECT RAISE(ABORT, 'injected purchase log failure'); END")) return 28;
        const auto beforePurchase = *alleyRuntime.state();
        QString purchaseError;
        QObject::connect(&alleyRuntime, &story::StoryRuntimeService::runtimeError, &alleyRuntime,
                         [&](const QString& message) { purchaseError = message; });
        if (alleyRuntime.submitAction(QStringLiteral("buy_first_year_books"))
            || !purchaseError.contains(QStringLiteral("injected purchase log failure"))) return 29;
        const auto rolledBack = persistence.load(alleyChapter, characterId);
        if (!rolledBack.success || rolledBack.state.gold != beforePurchase.gold
            || rolledBack.state.inventory != beforePurchase.inventory
            || rolledBack.state.flags != beforePurchase.flags
            || rolledBack.state.revision != beforePurchase.revision
            || alleyRuntime.state()->revision != beforePurchase.revision) return 30;
        if (!connection->execute("DROP TRIGGER reject_book_purchase")
            || !alleyRuntime.submitAction(QStringLiteral("buy_first_year_books"))) return 31;
        alleyRuntime.stop();

        const auto restored = persistence.load(chapter, characterId);
        if (!restored.success || restored.found ||
            !restored.state.flags.contains(QStringLiteral("levitation_mastered")))
            return 13;

        story::StoryRuntimeService runtime;
        runtime.setCommitter([&persistence](const story::ChapterDefinition &definition,
                                            const story::StoryRuntimeState &state,
                                            const story::StoryExecutionResult &result,
                                            QString &commitError) {
            return persistence.commit(definition, state, result, commitError);
        });
        if (!runtime.start(chapter, restored.state) ||
            !runtime.submitAction(QStringLiteral("hall_to_library")) ||
            !runtime.submitAction(QStringLiteral("inspect_turning_book")) ||
            !runtime.submitAction(QStringLiteral("lift_page_with_charm")) ||
            !runtime.submitAction(QStringLiteral("library_to_hall")) ||
            !runtime.submitAction(QStringLiteral("share_story_with_rowan"))) {
            std::cerr << connection->lastError() << '\n';
            return 14;
        }
        runtime.stop();
    }

    auto reopened = database::LocalSaveBootstrap::open(path, &error);
    if (!reopened)
        return 15;
    const auto loadedTerm = world::FirstTermStore(reopened).load(characterId);
    const auto loadedProfile = player::ProfileReader(reopened).load(characterId, loadedTerm);
    if (!loadedProfile || !loadedProfile->knowsLevitation() || !loadedProfile->term
        || loadedProfile->term->eraId != "parents" || loadedProfile->term->explorationScene != "library"
        || loadedProfile->term->libraryLedger != world::LibraryLedgerOutcome::Levitation) return 27;
    arcane::application::service::SessionService resumedSession(
        std::make_shared<database::UserDAO>(reopened),
        std::make_shared<database::CharacterDAO>(reopened),
        std::make_shared<database::InventoryDAO>(reopened));
    if (!resumedSession.enterCampus({"local_first_year", "Ravenclaw"}).success)
        return 21;
    story::persistence::StoryPersistenceService reopenedPersistence(reopened);
    const auto resumedAlley = reopenedPersistence.load(alleyChapter, characterId);
    const auto continued = reopenedPersistence.load(chapter, characterId);
    database::StoryDAO reopenedProgress(reopened);
    const auto latest = reopenedProgress.getStoryState(characterId);
    const auto events =
        reopened->query("SELECT event_id FROM story_event_log WHERE character_id = ?",
                        {std::to_string(characterId)});
    if (!resumedAlley.success || !resumedAlley.found ||
        resumedAlley.state.currentSceneId != QLatin1String("flourish_and_blotts") ||
        !resumedAlley.state.flags.contains(QStringLiteral("books")) ||
        resumedAlley.state.inventory.value(12) != 1 || resumedAlley.state.gold != 38 ||
        !continued.success || !continued.found || !continued.state.chapterCompleted ||
        !continued.state.npcMemoryFacts.value(QStringLiteral("rowan_vale"))
             .contains(QStringLiteral("shared_erins_story")) ||
        !events || events->rows.size() < 6 || !latest || latest->chapterId != "turning_pages")
        return 16;
    std::cout << "PASS: automatic local schema, character, wand, Diagon Alley purchase, "
                 "story transaction, learned ability, library choices and restart\n";
    return 0;
}
