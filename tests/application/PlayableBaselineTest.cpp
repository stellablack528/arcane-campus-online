#include "application/controller/CampusController.hpp"
#include "LocalSaveBootstrap.hpp"
#include "UserDAO.hpp"
#include "CharacterDAO.hpp"
#include "InventoryDAO.hpp"
#include "RoomDAO.hpp"
#include "NPCDAO.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>

#include <algorithm>
#include <iostream>

namespace app = arcane::application;
namespace db = arcane::database;
using namespace Qt::StringLiterals;

namespace {
int fail(const char* step, const QString& detail)
{
    std::cerr << "FAIL: " << step << ": " << detail.toStdString() << '\n';
    return 1;
}

void drainTransitions()
{
    for (int i = 0; i < 5; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents);
}

int runPlayer(const QString& mode, const QString& save)
{
    const bool askForHelp = mode.endsWith(u"-help");
    const bool missed = mode.endsWith(u"-missed");
    using app::world::CopperBirdEnding;
    using app::world::FirstTermEngine;
    using app::world::LibraryLedgerOutcome;
    using enum app::world::TermAction;
    const auto expectedOutcome = missed ? LibraryLedgerOutcome::Unresolved
        : askForHelp ? LibraryLedgerOutcome::Help : LibraryLedgerOutcome::Levitation;
    const auto expectedEnding = askForHelp ? CopperBirdEnding::PrivateReport : CopperBirdEnding::PublicCorrection;
    std::string storageError;
    const auto dbFile = std::filesystem::path(QDir(save).filePath(u"campus.sqlite"_s).toStdWString());
    const auto connection = db::LocalSaveBootstrap::open(dbFile, &storageError);
    if (!connection) return fail("SQLite initialization", QString::fromStdString(storageError));

    auto users = std::make_shared<db::UserDAO>(connection);
    auto characters = std::make_shared<db::CharacterDAO>(connection);
    auto inventory = std::make_shared<db::InventoryDAO>(connection);
    auto stories = std::make_shared<db::StoryDAO>(connection);
    app::controller::CampusController controller;
    controller.configureSessionService(users, characters, inventory);
    controller.configureInventoryService(inventory);
    controller.configureCampusService(std::make_shared<db::RoomDAO>(connection), std::make_shared<db::NPCDAO>(connection));
    controller.configureStoryProgressService(stories, characters);
    controller.configureStoryPersistence(connection);
    controller.configureCustomNpcStorage(save);

    QString scene;
    QString onlineScene;
    QStringList choices;
    QString feedback;
    QString speaker;
    QString speech;
    std::optional<app::character::Profile> profile;
    QMap<QString, QString> npcs;
    QObject::connect(&controller, &app::controller::CampusController::feedbackProduced, &controller,
        [&](const QString& result) { feedback = result; });
    QObject::connect(&controller, &app::controller::CampusController::choicesPresented, &controller,
        [&](const QStringList& result) { choices = result; });
    QObject::connect(&controller, &app::controller::CampusController::playerLocationChanged, &controller,
        [&](const QString& id, const QString&) { scene = id; });
    QObject::connect(&controller, &app::controller::CampusController::onlineSceneChanged, &controller,
        [&](const QString& id) { onlineScene = id; });
    QObject::connect(&controller, &app::controller::CampusController::campusMessageProduced, &controller,
        [&](const QString&, const QString& npc, const QString& line) { speaker = npc; speech = line; });
    QObject::connect(&controller, &app::controller::CampusController::characterProfileChanged, &controller,
        [&](const std::optional<app::character::Profile>& result) { profile = result; });
    QObject::connect(&controller, &app::controller::CampusController::sceneNpcsChanged, &controller,
        [&](const QMap<QString, QString>& present, const QStringList&) { npcs = present; });
    const auto move = [&](const QString& target) {
        feedback.clear();
        controller.handleMove(target);
        drainTransitions();
        return scene == target && onlineScene == target;
    };
    const auto choose = [&](const QString& label) {
        const auto index = choices.indexOf(label);
        if (index < 0) return false;
        controller.handlePrologueChoice(static_cast<int>(index));
        return true;
    };
    const auto term = [&] { return profile->term.value(); };
    const auto expectedBird = [&] {
        return term().copperBird.edition == "reserve" ? u"4 号"_s : u"7 号"_s;
    };

    if (!mode.startsWith(u"fresh")) {
        controller.handleLogin(u"baseline_student"_s, u"Ravenclaw"_s);
        drainTransitions();
        if (scene != u"great_hall"_s || onlineScene != scene || controller.hasActiveStory())
            return fail("restore free exploration at the saved scene", scene + u" / "_s + feedback);
        if (!profile || !profile->wand || !profile->wand->claimed || !profile->knowsLevitation()
            || !profile->term || profile->term->libraryLedger != expectedOutcome)
            return fail("restore character profile and outcome", feedback);
        const auto user = users->getUserByName("baseline_student");
        const auto character = user ? characters->getCharacterByUserId(user->userId) : std::nullopt;
        if (!character || character->gold >= 50 || inventory->getInventoryByCharacter(character->characterId).size() < 5)
            return fail("restore real purchases", feedback);
        const auto memories = stories->getNpcMemories(character->characterId);
        if (!std::ranges::any_of(memories, [](const auto& memory) {
                return memory.npcId == "harry.hermione_granger" && memory.memoryFlags == "met";
            })) return fail("restore the memory of meeting Hermione", {});
        if (!move(u"library"_s)) return fail("return to the library after reload", feedback);
        if (mode.startsWith(u"restore")) {
            if (term().copperBird.ending != expectedEnding || !term().copperBird.witnessFollowup)
                return fail("restore ending and Rowan's follow-up", speech);
            if (!choose(u"查看借阅台的现行记录"_s)
                || !speech.contains(askForHelp ? u"没有张贴案情"_s : u"更正仍在"_s))
                return fail("restore the distinct effect at the library", speech);
            if (!move(u"charms_classroom"_s) || !choose(u"查看教室的器材柜"_s)
                || !speech.contains(askForHelp ? u"永久编号"_s : u"当面核对"_s))
                return fail("restore the distinct effect at Charms", speech);
            if (!move(u"great_hall"_s) || choices.contains(u"和罗温聊聊调查之后的事"_s))
                return fail("follow-up should not repeat on reload", choices.join(u" / "_s));
            std::cout << "PASS: restored purchases, abilities, NPC memory, ending and both world consequences\n";
            return 0;
        }
        const bool firstIsRegistry = !askForHelp && !missed;
        const auto partial = term();
        if (partial.day != 8 || partial.copperBird.registry != firstIsRegistry
            || partial.copperBird.witness == firstIsRegistry || partial.copperBird.compared)
            return fail("restore exactly one clue from a new process", speech);
        if (firstIsRegistry) {
            if (!move(u"charms_classroom"_s) || !choose(u"查看铜鸟翅膀内侧"_s) || !speech.contains(u"你托住它时"_s))
                return fail("find physical evidence after casting", speech);
        } else {
            if (missed && choices.contains(u"核对借阅册里的存根"_s))
                return fail("a student who never picked up the slip should use the register", choices.join(u" / "_s));
            if (!choose(u"翻查借阅登记"_s) || !speech.contains(expectedBird()))
                return fail("get the register evidence", speech);
        }
        if (!move(u"great_hall"_s) || !choose(u"在长桌摊开两条线索"_s) || !speech.contains(partial.copperBird.edition == "reserve" ? u"误抄"_s : u"挂反了"_s)
            || !term().copperBird.compared || term().phase != partial.phase)
            return fail("compare clues without spending a timetable slot", speech);
        if (!move(askForHelp ? u"charms_classroom"_s : u"library"_s)
            || !choose(askForHelp ? u"把证据私下交给弗立维教授"_s : u"请图书馆公开更正登记"_s)
            || term().copperBird.ending != expectedEnding)
            return fail("choose an ending", speech);
        if (!move(askForHelp ? u"library"_s : u"charms_classroom"_s))
            return fail("go to the opposite ending's scene", feedback);
        controller.handleChat(u"Location"_s, askForHelp ? u"公开更正"_s : u"私下报告"_s);
        if (term().copperBird.ending != expectedEnding || !speech.contains(u"已决定"_s))
            return fail("endings are mutually exclusive", speech);
        if (!move(u"great_hall"_s) || !choose(u"和罗温聊聊调查之后的事"_s)
            || !speech.contains(askForHelp ? u"有人还在猜"_s : u"谁都能去看"_s) || !term().copperBird.witnessFollowup)
            return fail("Rowan remembers the specific decision", speech);
        std::cout << "PASS: resumed partial evidence, compared clues, reached an exclusive ending and heard Rowan's response\n";
        return 0;
    }

    app::dto::EnrollmentRequestDTO request;
    request.username = "baseline_student";
    request.nickname = "Baseline Student";
    request.house = "Ravenclaw";
    request.wandWoodId = "holly";
    request.wandWoodName = "Holly";
    request.wandCoreId = "phoenix_feather";
    request.wandCoreName = "Phoenix feather";
    request.wandFlexibility = "supple";
    request.wandHandleStyle = "plain";
    request.wandFinish = "polished";
    request.wandColorTone = "brown";
    controller.handleEnrollment(request);
    if (scene != u"diagon_alley"_s || !onlineScene.isEmpty()
        || choices.isEmpty() || !profile || profile->knowsLevitation())
        return fail("enroll a fresh student", feedback);
    for (int i = 0; i < 3; ++i) { controller.handlePrologueChoice(0); drainTransitions(); }
    if (!controller.hasActiveStory() || !profile || !profile->wand || !profile->wand->claimed)
        return fail("claim wand and open shops", feedback);

    for (const auto* command : {
            "enter_flourish_and_blotts", "buy_first_year_books", "return_flourish_and_blotts_to_street",
            "enter_madam_malkins", "buy_school_robes", "return_madam_malkins_to_street",
            "enter_apothecary", "buy_potion_kit", "return_apothecary_to_street",
            "enter_magical_menagerie", "buy_adopt_owl", "return_magical_menagerie_to_street", "depart_for_kings_cross",
            "follow_the_owl_family", "help_rowan_with_trunk", "board_the_hogwarts_express",
            "share_sweets_with_rowan", "prepare_to_leave_the_train", "join_the_first_years",
            "cross_the_black_lake", "enter_the_great_hall", "be_sorted_into_ravenclaw", "take_your_place_at_the_table",
            "practice_levitation", "cast_levitation_charm"}) {
        feedback.clear();
        controller.handleChat(u"Location"_s, QString::fromLatin1(command));
        drainTransitions();
        if (!feedback.isEmpty() && !feedback.startsWith(u"Inventory"_s)) return fail(command, feedback);
    }
    if (scene != u"charms_classroom"_s || onlineScene != scene
        || controller.hasActiveStory() || !profile || !profile->knowsLevitation())
        return fail("enter free exploration with a learned ability", scene + u" / "_s + feedback);
    controller.handleMove(u"library"_s);
    if (scene != u"library"_s || !choices.contains(u"用漂浮咒托住借阅册"_s)
        || !choices.contains(u"请同学帮忙接住借阅册"_s) || !npcs.contains(u"harry.hermione_granger"_s))
        return fail("library offers both ledger actions and a present NPC", choices.join(u" / "_s));
    if (!controller.tryHandleNpcInput(u"/npc 赫敏"_s) || speaker != u"赫敏·格兰杰"_s)
        return fail("meet Hermione", speaker + u" / "_s + feedback);
    if (!missed) {
        if (!choose(askForHelp ? u"请同学帮忙接住借阅册"_s : u"用漂浮咒托住借阅册"_s)
            || term().libraryLedger != expectedOutcome || choices.contains(u"用漂浮咒托住借阅册"_s))
            return fail("resolve ledger once", feedback);
    }
    controller.handleChat(u"Location"_s, u"查登记"_s);
    if (!speech.contains(u"第二周"_s) || term().copperBird.registry) return fail("case locked during week one", speech);
    while (term().day < 8) {
        const auto current = term();
        if (current.accidentPending) {
            if (choices.contains(u"施展漂浮咒托住铜鸟"_s) == askForHelp
                || !choose(askForHelp ? u"提醒教授并协助同学"_s : u"施展漂浮咒托住铜鸟"_s))
                return fail("week-one accident honours Charms proficiency", choices.join(u" / "_s));
        } else if (current.phase == 0 || current.phase == 2 || current.phase == 4) {
            if (!move(u"great_hall"_s)) return fail("go to a meal", feedback);
            controller.handleTermAction(Eat);
        } else if (const int subject = FirstTermEngine::subjectFor(current); subject >= 0) {
            const bool attend = current.day == 5 ? !missed && subject == 0
                : !askForHelp && !missed && subject == 0;
            if (attend && !move(QString::fromLatin1(FirstTermEngine::classroomFor(subject))))
                return fail("go to class", feedback);
            controller.handleTermAction(attend ? Attend : Skip);
        } else if (current.phase == 6) controller.handleTermAction(Rest);
        else if (!missed && !askForHelp && current.day == 4 && current.phase == 5) {
            if (!move(u"library"_s)) return fail("go to the first-week clue", feedback);
            controller.handleTermAction(Explore);
        } else controller.handleTermAction(Skip);
        if (term().day == current.day && term().phase == current.phase && term().accidentPending == current.accidentPending)
            return fail("advance the week-one timetable", feedback);
    }
    if (term().accidentOutcome != (missed ? "missed" : askForHelp ? "help" : "cast"))
        return fail("record the classroom path", speech);
    if (!move(u"great_hall"_s)) return fail("go to the investigation's long table", feedback);
    controller.handleChat(u"Location"_s, u"比对线索"_s);
    if (!speech.contains(u"证据"_s) || choices.contains(u"在长桌摊开两条线索"_s))
        return fail("comparison needs evidence", speech);
    if (askForHelp || missed) {
        controller.handleChat(u"Location"_s, u"问罗温铜鸟"_s);
        if (!term().copperBird.witness || !speech.contains(missed ? u"你没来那天"_s : u"你喊大家让开"_s))
            return fail("Rowan responds to the classroom path", speech);
    } else {
        controller.handleChat(u"Location"_s, u"查登记"_s);
        if (!speech.contains(u"去图书馆"_s) || term().copperBird.registry)
            return fail("typed investigation actions are bound to their scenes", speech);
        if (!move(u"library"_s)) return fail("go to the library for the slip", feedback);
        if (!connection->execute("CREATE TRIGGER deny_case_save BEFORE UPDATE ON character_term_states "
                                 "BEGIN SELECT RAISE(ABORT, 'test save failure'); END"))
            return fail("install temporary test trigger", {});
        const bool attempted = choose(u"核对借阅册里的存根"_s);
        const bool rejected = !term().copperBird.registry && speech.contains(u"保存失败"_s);
        if (!connection->execute("DROP TRIGGER deny_case_save") || !attempted || !rejected)
            return fail("do not reveal evidence before a successful commit", speech);
        if (!choose(u"核对借阅册里的存根"_s) || !term().copperBird.registry || !speech.contains(expectedBird()))
            return fail("retry and obtain the slip evidence", speech);
        controller.handleChat(u"Location"_s, u"查登记"_s);
        if (speech.contains(u"盖着馆章"_s) || choices.contains(u"翻查借阅登记"_s))
            return fail("the same evidence should not be awarded twice", speech);
    }
    if (!move(u"great_hall"_s)) return fail("go back to the long table", feedback);
    controller.handleChat(u"Location"_s, u"比对线索"_s);
    if (!speech.contains(u"证据"_s) || term().copperBird.compared || choices.contains(u"在长桌摊开两条线索"_s))
        return fail("one clue is insufficient", speech);
    std::cout << "PASS: fresh enrollment through week one, distinct classroom path and a saved partial investigation\n";
    return 0;
}
}

int main(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    const auto args = application.arguments();
    if (args.size() == 3) return runPlayer(args.at(1), args.at(2));
    for (const auto& branch : {u"-cast"_s, u"-help"_s, u"-missed"_s}) {
        QTemporaryDir save(QDir::current().filePath(u"playable-baseline-XXXXXX"_s));
        if (!save.isValid()) return fail("test save directory", save.errorString());
        for (const auto& mode : {u"fresh"_s, u"resume-case"_s, u"restore"_s}) {
            QProcess process;
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.insert(u"ARCANE_DISABLE_AI"_s, u"1"_s);
            process.setProcessEnvironment(environment);
            process.setProcessChannelMode(QProcess::MergedChannels);
            process.start(application.applicationFilePath(), {mode + branch, save.path()});
            if (!process.waitForStarted() || !process.waitForFinished(5000))
                return fail("start or wait for player process", process.errorString());
            std::cout << (mode + branch).toStdString() << ": " << process.readAll().toStdString();
            if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) return 1;
        }
    }
    return 0;
}
