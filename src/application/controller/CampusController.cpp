#include "application/controller/CampusController.hpp"
#include "application/story/talestate/CopperBirdInvestigation.hpp"
#include "application/story/talestate/TaleStateTermStory.hpp"

#include <QRandomGenerator>

#include "application/dto/CampusDTO.hpp"
#include "application/story/adapters/DiagonAlleyChapterAdapter.hpp"
#include "application/open_world/talestate/OpenWorldRouteGuard.hpp"
#include "core/DeepSeekClient.hpp"
#include "ui/I18n.hpp"
#include <storyforge/model/story_types.hpp>

#include <QSet>
#include <QDebug>
#include <QTime>
#include <QTimer>
#include <utility>

namespace arcane::application::controller {

namespace {

QString storySceneForCampusLocation(const QString& location)
{
    if (location == QLatin1String("Great Hall")) return QStringLiteral("great_hall");
    if (location == QLatin1String("Library")) return QStringLiteral("library");
    if (location == QLatin1String("Courtyard")) return QStringLiteral("courtyard");
    if (location == QLatin1String("Transfiguration Classroom")) return QStringLiteral("transfiguration_classroom");
    if (location == QLatin1String("Hogsmeade")) return QStringLiteral("hogsmeade");
    if (location == QLatin1String("Charms Classroom")) return QStringLiteral("charms_classroom");
    if (location == QLatin1String("Greenhouse Three")) return QStringLiteral("greenhouse_three");
    if (location == QLatin1String("Defense Classroom")) return QStringLiteral("defense_classroom");
    if (location == QLatin1String("Forbidden Forest")) return QStringLiteral("forbidden_forest");
    return location;
}

// Per-channel NPC persona used as the AI system prompt.
struct NpcPersona {
    const char* name;
    const char* personality;
};

NpcPersona npcForChannel(const std::string& channel)
{
    if (channel == "Location") {
        return {"Gareth Weasley",
                "Curious, experimental, warm, and easily distracted by snacks."};
    }
    if (channel == "World") {
        return {"Campus Notice",
                "A formal campus announcement voice. Concise, official, slightly theatrical."};
    }
    return {"Campus Guide",
            "A patient senior student who explains how things work at Hogwarts."};
}

// 学院代表色（与 QSS 沙漏条配色呼应）。
const char* houseAccentColor(const std::string& house)
{
    if (house == "Gryffindor") return "#e0a020"; // 金红 — 金
    if (house == "Slytherin")  return "#5d7d6a"; // 银绿 — 银
    if (house == "Ravenclaw")  return "#cd7f32"; // 蓝铜 — 铜青铜
    if (house == "Hufflepuff") return "#ecb939"; // 黄黑 — 黄
    return "#b89860";
}

const char* houseBgColor(const std::string& house)
{
    if (house == "Gryffindor") return "#2a1414"; // 暗红底
    if (house == "Slytherin")  return "#13241a"; // 暗绿底
    if (house == "Ravenclaw")  return "#0f1830"; // 暗蓝底
    if (house == "Hufflepuff") return "#241c08"; // 暗黄底
    return "#1a201c";
}

// 拼接学院积分变动的富文本日志。
QString buildHousePointsHtml(const std::string& house, int delta, const std::string& reason)
{
    const QString houseQ = QString::fromStdString(house).toHtmlEscaped();
    const QString reasonQ = QString::fromStdString(reason).toHtmlEscaped();
    const QString sign = delta >= 0 ? QStringLiteral("+") : QString();
    const QString verb = delta >= 0 ? QStringLiteral("earns") : QStringLiteral("loses");
    const QString color = QString::fromLatin1(houseAccentColor(house));
    const QString bg = QString::fromLatin1(houseBgColor(house));
    return QStringLiteral(
        "<div style='background:%1; border-left:4px solid %2; border-radius:4px;"
        " padding:8px 10px; margin:4px 0;'>"
        "<span style='color:%2; font-weight:700; font-size:13px;'>%3</span> "
        "<span style='color:#d4d8cc;'>%4 </span>"
        "<span style='color:%5; font-weight:700;'>%6%7</span>"
        "<span style='color:#9aa49a;'> pts \xe2\x80\x94 %8</span>"
        "</div>")
        .arg(bg, color, houseQ, verb,
             delta >= 0 ? QStringLiteral("#7ec88a") : QStringLiteral("#e08a8a"),
             sign, QString::number(delta), reasonQ);
}

// 拼接剧情选择结果的富文本日志。
QString buildNarrativeHtml(const vo::NarrativeResultVO& result)
{
    const QString msg = QString::fromStdString(result.message).toHtmlEscaped();
    const QString summary = QString::fromStdString(result.consequenceSummary).toHtmlEscaped();
    QString html = QStringLiteral(
        "<div style='background:#1c231e; border-left:4px solid #b89860; border-radius:4px;"
        " padding:8px 10px; margin:4px 0;'>"
        "<span style='color:#e8d5a4; font-weight:700;'>\xf0\x9f\x93\x9c Choice</span><br>"
        "<span style='color:#d4d8cc;'>%1</span>")
        .arg(msg);
    if (!summary.isEmpty()) {
        html.append(QStringLiteral("<br><span style='color:#8a948a; font-size:11px;'>"
                                   "Consequence: </span>"
                                   "<span style='color:#9aa49a; font-size:11px;'>%1</span>")
                        .arg(summary));
    }
    html.append(QStringLiteral("</div>"));
    return html;
}

// 拼接风评卡片的富文本日志。
QString buildReputationHtml(const vo::ReputationVO& rep)
{
    const bool chinese = ui::I18n::instance().language() == ui::I18n::Lang::Chinese;
    auto statLine = [](const QString& label, int v, const QString& standing) {
        const QString color = v >= 0 ? QStringLiteral("#7ec88a") : QStringLiteral("#e08a8a");
        return QStringLiteral(
            "<div style='margin:2px 0;'>"
            "<span style='color:#9aa49a;'>%1: </span>"
            "<span style='color:%2; font-weight:700;'>%3</span> "
            "<span style='color:#8a948a;'>(%4)</span></div>")
            .arg(label, color, QString::number(v), standing.toHtmlEscaped());
    };
    QString html = QStringLiteral(
        "<div style='background:#1c231e; border:1px solid #364239; border-radius:4px;"
        " padding:8px 10px; margin:4px 0;'>"
        "<span style='color:#e8d5a4; font-weight:700;'>%1</span><br>")
                       .arg(TR("log.reputation.label").toHtmlEscaped());
    html.append(statLine(chinese ? QStringLiteral("同学") : QStringLiteral("Peers"), rep.peerReputation,
                         QString::fromStdString(rep.peerStanding)));
    html.append(statLine(chinese ? QStringLiteral("教授") : QStringLiteral("Teachers"), rep.teacherReputation,
                         QString::fromStdString(rep.teacherStanding)));
    html.append(statLine(chinese ? QStringLiteral("同院同学") : QStringLiteral("Housemates"), rep.houseReputation,
                         QString::fromStdString(rep.houseStanding)));
    html.append(QStringLiteral(
        "<hr style='border:0; border-top:1px solid #2a342d; margin:6px 0;'>"
        "<span style='color:#9aa49a; font-size:11px;'>%1</span>")
                    .arg(chinese ? QStringLiteral("人物关系：") : QStringLiteral("Relationships:")));
    for (const auto& r : rep.relationships) {
        const QString name = QString::fromStdString(r.displayName).toHtmlEscaped();
        const QString role = QString::fromStdString(r.role).toHtmlEscaped();
        const QString standing = QString::fromStdString(r.standing).toHtmlEscaped();
        html.append(QStringLiteral(
            "<div style='margin:1px 0; color:#d4d8cc;'>"
            "%1 <span style='color:#8a948a; font-size:11px;'>(%2)</span> "
            "<span style='color:#b89860;'>%3</span></div>")
            .arg(name, role, standing));
    }
    html.append(QStringLiteral("</div>"));
    return html;
}

std::string prologueStageId(prologue::PrologueStage stage)
{
    switch (stage) {
    case prologue::PrologueStage::Idle: return "idle";
    case prologue::PrologueStage::DiagonAlleyArrival: return "diagon_alley_arrival";
    case prologue::PrologueStage::Ollivanders: return "ollivanders";
    case prologue::PrologueStage::WandReading: return "wand_reading";
    case prologue::PrologueStage::DiagonAlleyOpen: return "diagon_alley_open";
    case prologue::PrologueStage::Completed: return "completed";
    }
    return "idle";
}

prologue::PrologueStage prologueStageFromId(const std::string& id)
{
    if (id == "ollivanders") return prologue::PrologueStage::Ollivanders;
    if (id == "wand_reading") return prologue::PrologueStage::WandReading;
    if (id == "diagon_alley_open") return prologue::PrologueStage::DiagonAlleyOpen;
    if (id == "completed") return prologue::PrologueStage::Completed;
    return prologue::PrologueStage::DiagonAlleyArrival;
}

QStringList splitFlags(const std::string& serialized)
{
    return QString::fromStdString(serialized).split(QLatin1Char(';'), Qt::SkipEmptyParts);
}

QString storyChannel(const story::StoryRuntimeState& state)
{
    if (state.chapterId == QLatin1String("diagon_alley_shopping"))
        return QStringLiteral("Diagon Alley");
    if (state.chapterId == QLatin1String("journey_to_hogwarts"))
        return QStringLiteral("Journey to Hogwarts");
    if (state.chapterId == QLatin1String("sorting_ceremony"))
        return QStringLiteral("Sorting Ceremony");
    if (state.chapterId == QLatin1String("first_charms_lesson"))
        return QStringLiteral("Charms Class");
    if (state.chapterId == QLatin1String("turning_pages"))
        return QStringLiteral("The Turning Pages");
    return QStringLiteral("Story");
}

QString storyLocation(const story::StoryRuntimeState& state)
{
    if (state.chapterId == QLatin1String("diagon_alley_shopping"))
        return QStringLiteral("diagon_alley");
    if (state.chapterId == QLatin1String("journey_to_hogwarts"))
        return state.currentSceneId;
    return state.currentSceneId;
}

std::string storyStatus(const story::StoryRuntimeState& state)
{
    if (state.chapterId == QLatin1String("diagon_alley_shopping")) {
        return state.chapterCompleted
            ? "First-year supplies complete"
            : "Shopping for school supplies";
    }
    if (state.chapterId == QLatin1String("journey_to_hogwarts")) {
        if (state.chapterCompleted) return "Journey to Hogwarts complete";
        if (state.currentSceneId == QLatin1String("kings_cross")) return "Finding the hidden platform";
        if (state.currentSceneId == QLatin1String("platform_nine_three_quarters")) return "Boarding the Hogwarts Express";
        if (state.currentSceneId == QLatin1String("hogwarts_express")) return "Travelling to Hogwarts";
        if (state.currentSceneId == QLatin1String("hogsmeade_station")) return "Following the first-years";
    }
    if (state.chapterId == QLatin1String("sorting_ceremony")) {
        if (state.chapterCompleted) return "Sorting Ceremony complete";
        if (state.currentSceneId == QLatin1String("black_lake_crossing")) return "Crossing the Black Lake";
        if (state.currentSceneId == QLatin1String("entrance_hall")) return "Waiting for the Sorting";
        if (state.currentSceneId == QLatin1String("sorting_stool")) return "Attending the Sorting Ceremony";
        if (state.currentSceneId == QLatin1String("house_tables")) return "Joining the house table";
    }
    if (state.chapterId == QLatin1String("first_charms_lesson"))
        return state.chapterCompleted ? "Free exploration" : "Attending class";
    if (state.chapterId == QLatin1String("turning_pages"))
        return state.chapterCompleted ? "Free exploration" : "Investigating";
    return "Story in progress";
}

prologue::WandConfig toWandConfig(const database::CharacterWandRecord& record)
{
    prologue::WandConfig wand;
    wand.woodId = QString::fromStdString(record.woodId);
    wand.coreId = QString::fromStdString(record.coreId);
    wand.woodName = QString::fromStdString(record.woodName);
    wand.coreName = QString::fromStdString(record.coreName);
    wand.lengthInches = record.lengthInches;
    wand.flexibility = QString::fromStdString(record.flexibility);
    wand.handleStyle = QString::fromStdString(record.handleStyle);
    wand.finish = QString::fromStdString(record.finish);
    wand.colorTone = QString::fromStdString(record.colorTone);
    wand.engraving = QString::fromStdString(record.engraving);
    return wand;
}

} // namespace

CampusController::CampusController(QObject* parent)
    : QObject(parent)
    , sessionService_(std::make_unique<service::SessionService>(nullptr, nullptr, nullptr))
    , campusService_(std::make_unique<service::CampusService>(nullptr, nullptr))
    , chatService_(std::make_unique<service::ChatService>(nullptr))
    , inventoryService_(std::make_unique<service::InventoryService>(nullptr))
    , socialService_(std::make_unique<service::SocialService>(nullptr, nullptr))
    , narrativeService_(std::make_unique<service::NarrativeService>())
    , prologueService_(std::make_unique<prologue::PrologueService>(this))
    , storyCampaignService_(std::make_unique<story::campaign::StoryCampaignService>())
    , storyRuntimeService_(std::make_unique<story::StoryRuntimeService>(this))
    , storyProgressService_(std::make_unique<service::StoryProgressService>(nullptr, nullptr))
    , deepSeekClient_(std::make_unique<core::DeepSeekClient>(this))
{
    for (const auto& error : builtInNpcCatalog_.loadBuiltIns()) qWarning().noquote() << "NPC content:" << error;
    npcCatalog_ = builtInNpcCatalog_;
    connect(this, &CampusController::playerLocationChanged, this, &CampusController::refreshSceneNpcs);
    connect(deepSeekClient_.get(), &core::DeepSeekClient::replyReceived,
            this, &CampusController::onAiReplyReceived);
    connect(deepSeekClient_.get(), &core::DeepSeekClient::errorOccurred,
            this, &CampusController::onAiErrorOccurred);

    // 开局剧情信号 → 转发到 UI。
    connect(prologueService_.get(), &prologue::PrologueService::narrativeProduced,
            this, [this](const QString& speaker, const QString& html) {
                emit richCampusMessageProduced(QStringLiteral("Prologue"),
                                               speaker, html);
            });
    connect(prologueService_.get(), &prologue::PrologueService::sceneHeaderChanged,
            this, &CampusController::sceneHeaderChanged);
    connect(prologueService_.get(), &prologue::PrologueService::inputHintChanged,
            this, &CampusController::inputHintChanged);
    connect(prologueService_.get(), &prologue::PrologueService::choicesPresented,
            this, &CampusController::choicesPresented);
    connect(prologueService_.get(), &prologue::PrologueService::wandConfigured,
            this, [this](const prologue::WandConfig&) {
                auto* session = activeSession();
                if (!session) {
                    return;
                }
                const auto granted = inventoryService_->grantItem(session->characterId, 1, 1);
                if (!granted.success) {
                    publish(granted);
                }
                (void)storyProgressService_->markWandClaimed(session->characterId);
                handleRefreshInventory();
                refreshCharacterProfile();
            });
    connect(prologueService_.get(), &prologue::PrologueService::stageChanged,
            this, [this](prologue::PrologueStage stage) {
                auto* session = activeSession();
                if (!session) return;
                if (stage == prologue::PrologueStage::Completed) {
                    (void)storyProgressService_->saveState(
                        {session->characterId, "prologue", "diagon_alley", "completed", {}});
                    QTimer::singleShot(0, this, [this] { beginDiagonAlley(QStringLiteral("street"), {QStringLiteral("wand")}); });
                    return;
                }
                const char* sceneId = stage == prologue::PrologueStage::DiagonAlleyArrival
                    ? "diagon_alley"
                    : "ollivanders";
                (void)storyProgressService_->saveState(
                    {session->characterId, "prologue", sceneId, prologueStageId(stage), {}});
            });

    // Generic story events share the same central narrative surface as the
    // prologue. Diagon Alley is the first production chapter hosted here.
    connect(storyRuntimeService_.get(), &story::StoryRuntimeService::narrativeProduced,
            this, [this](const QString& speaker, const QString& html) {
                const auto* state = storyRuntimeService_->state();
                const QString channel = state ? storyChannel(*state) : QStringLiteral("Story");
                emit richCampusMessageProduced(channel, speaker, html);
            });
    connect(storyRuntimeService_.get(), &story::StoryRuntimeService::sceneHeaderChanged,
            this, &CampusController::sceneHeaderChanged);
    connect(storyRuntimeService_.get(), &story::StoryRuntimeService::inputHintChanged,
            this, &CampusController::inputHintChanged);
    connect(storyRuntimeService_.get(), &story::StoryRuntimeService::choicesPresented,
            this, &CampusController::choicesPresented);
    connect(storyRuntimeService_.get(), &story::StoryRuntimeService::runtimeError,
            this, &CampusController::feedbackProduced);
    connect(storyRuntimeService_.get(), &story::StoryRuntimeService::runtimeStateChanged,
            this, [this](const QString&, const QStringList&) {
                auto* session = activeSession();
                const auto* state = storyRuntimeService_->state();
                if (!session || !state) return;

                const QString location = storyLocation(*state);
                session->currentLocation = location.toStdString();
                session->currentState = storyStatus(*state);
                emit playerLocationChanged(location, QString::fromStdString(session->currentState));
                emit playerGoldChanged(state->gold);
                refreshCharacterProfile();

                const auto inventory = inventoryService_->listInventory({session->characterId});
                if (inventory.success) emit inventoryRefreshed(inventory.items);
            });
    connect(storyRuntimeService_.get(), &story::StoryRuntimeService::chapterTransitionRequested,
            this, [this](const QString& chapterId) {
                QTimer::singleShot(0, this, [this, chapterId] {
                    (void)beginCampaignChapter(chapterId);
                });
            });
    connect(storyRuntimeService_.get(), &story::StoryRuntimeService::chapterCompleted,
            this, [this](const QString& chapterId) {
                if (chapterId != QLatin1String("first_charms_lesson")
                    && chapterId != QLatin1String("turning_pages")) return;
                QTimer::singleShot(0, this, [this] {
                    enterFreeExplorationMode(false);
                });
            });
    const auto updateStoryLanguage = [this](arcane::ui::I18n::Lang language) {
        storyRuntimeService_->setLanguage(language == arcane::ui::I18n::Lang::Chinese
                                              ? story::StoryLanguage::Chinese
                                              : story::StoryLanguage::English);
        if (freeExplorationActive_ && !hasActiveStory()) publishFirstTerm(false);
        else refreshSceneNpcs();
    };
    updateStoryLanguage(arcane::ui::I18n::instance().language());
    connect(&arcane::ui::I18n::instance(), &arcane::ui::I18n::languageChanged,
            this, updateStoryLanguage);
}

void CampusController::configureSessionService(std::shared_ptr<arcane::database::UserDAO> userDao,
                                               std::shared_ptr<arcane::database::CharacterDAO> characterDao,
                                               std::shared_ptr<arcane::database::InventoryDAO> inventoryDao)
{
    sessionService_ = std::make_unique<service::SessionService>(std::move(userDao),
                                                                 std::move(characterDao),
                                                                 std::move(inventoryDao));
}

CampusController::~CampusController() = default;

void CampusController::configureStoryProgressService(
    std::shared_ptr<arcane::database::StoryDAO> storyDao,
    std::shared_ptr<arcane::database::CharacterDAO> characterDao)
{
    storyProgressService_ = std::make_unique<service::StoryProgressService>(
        std::move(storyDao), std::move(characterDao));
}

void CampusController::configureStoryPersistence(
    std::shared_ptr<arcane::database::DBConnection> connection)
{
    firstTermStore_ = std::make_unique<world::FirstTermStore>(connection);
    profileReader_ = std::make_unique<character::ProfileReader>(connection);
    npcInteraction_ = std::make_unique<open_world::npc::Interaction>(connection);
    storyPersistenceService_ =
        std::make_unique<story::persistence::StoryPersistenceService>(std::move(connection));
    storyRuntimeService_->setCommitter(
        [this](const story::ChapterDefinition& chapter,
               const story::StoryRuntimeState& currentState,
               const story::StoryExecutionResult& result,
               QString& error) {
            if (!storyPersistenceService_) {
                error = QStringLiteral("Story storage is unavailable.");
                return false;
            }
            return storyPersistenceService_->commit(chapter, currentState, result, error);
        });
}

void CampusController::configureCustomNpcStorage(const QString& saveFolder)
{
    if (!saveFolder.isEmpty()) customNpcStore_ = std::make_unique<open_world::npc::CustomNpcStore>(saveFolder);
}

bool CampusController::importCustomNpcPack(const QByteArray& json, QString& error)
{
    const auto* session = activeSession();
    if (!customNpcStore_ || !session || !firstTermState_) {
        error = arcane::ui::I18n::instance().language() == arcane::ui::I18n::Lang::Chinese
            ? QStringLiteral("请先使用本地存档登录角色。") : QStringLiteral("Sign in with a local save first.");
        return false;
    }
    if (!customNpcStore_->importPack(session->characterId, QString::fromStdString(firstTermState_->eraId),
                                     json, builtInNpcCatalog_, npcCatalog_, error)) return false;
    refreshSceneNpcs();
    return true;
}

void CampusController::restoreCustomNpcPack()
{
    npcCatalog_ = builtInNpcCatalog_;
    const auto* session = activeSession();
    if (!customNpcStore_ || !session || !firstTermState_) return;
    QString error;
    if (!customNpcStore_->restore(session->characterId, QString::fromStdString(firstTermState_->eraId),
                                   builtInNpcCatalog_, npcCatalog_, error)) {
        const bool zh = arcane::ui::I18n::instance().language() == arcane::ui::I18n::Lang::Chinese;
        emit feedbackProduced((zh ? QStringLiteral("自定义 NPC 读取失败，已保留原著人物：%1")
                                  : QStringLiteral("Custom NPC pack unavailable; built-ins were kept: %1")).arg(error));
    }
}

bool CampusController::startStoryChapter(story::ChapterDefinition chapter)
{
    const bool startingFromExploration = freeExplorationActive_;
    const QString currentLocation = activeSession()
        ? storySceneForCampusLocation(QString::fromStdString(activeSession()->currentLocation))
        : QString();
    freeExplorationActive_ = false;
    const auto* session = activeSession();
    if (!session) {
        freeExplorationActive_ = startingFromExploration;
        emit feedbackProduced(QStringLiteral("Enter the campus before starting a story chapter."));
        return false;
    }

    story::StoryRuntimeState state;
    if (storyPersistenceService_) {
        const auto restored = storyPersistenceService_->load(chapter, session->characterId);
        if (!restored.success) {
            freeExplorationActive_ = startingFromExploration;
            emit feedbackProduced(restored.error);
            return false;
        }
        state = restored.state;
        if (!restored.found && startingFromExploration
            && chapter.chapterId == QLatin1String("turning_pages")
            && chapter.findScene(currentLocation))
            state.currentSceneId = currentLocation;
    } else {
        state.characterId = session->characterId;
        state.chapterId = chapter.chapterId;
        state.contentVersion = chapter.contentVersion;
        state.currentSceneId = chapter.entrySceneId;
        if (startingFromExploration && chapter.chapterId == QLatin1String("turning_pages")
            && chapter.findScene(currentLocation))
            state.currentSceneId = currentLocation;
    }
    const bool started = storyRuntimeService_->start(std::move(chapter), std::move(state));
    if (!started) freeExplorationActive_ = startingFromExploration;
    else if (startingFromExploration) emit onlineSceneChanged({});
    const auto* activeState = storyRuntimeService_->state();
    if (started && activeState
        && activeState->chapterId == QLatin1String("sorting_ceremony")
        && activeState->chapterCompleted) {
        QTimer::singleShot(0, this, [this] {
            (void)beginCampaignChapter(QStringLiteral("first_charms_lesson"));
        });
    }
    if (started && activeState
        && (activeState->chapterId == QLatin1String("first_charms_lesson")
            || activeState->chapterId == QLatin1String("turning_pages"))
        && activeState->chapterCompleted
        && activeState->flags.contains(QStringLiteral("open_world_handoff_ready"))) {
        QTimer::singleShot(0, this, [this] {
            enterFreeExplorationMode(true);
        });
    }
    return started;
}

bool CampusController::hasActiveStory() const noexcept
{
    return storyRuntimeService_ && storyRuntimeService_->isActive();
}

void CampusController::handleEnrollment(const dto::EnrollmentRequestDTO& request)
{
    const auto result = sessionService_->registerStudent(request);
    if (!result.success) {
        publish({false, result.message});
        return;
    }
    if (auto* student = activeSession()) {
        world::FirstTermState term;
        term.eraId = request.eraId;
        if (firstTermStore_ && !firstTermStore_->save(student->characterId, term))
            emit feedbackProduced(QStringLiteral("入学时代暂时无法保存。"));
        firstTermState_ = term;
        restoreCustomNpcPack();
        QString worldError;
        eraPackage_ = world::EraWorldPack::load(QString::fromStdString(term.eraId), &worldError);
        if (!eraPackage_) emit feedbackProduced(worldError);
        emit worldEraChanged(QString::fromStdString(term.eraId));
    }
    emit loginAccepted(QString::fromStdString(result.studentName),
                        QString::fromStdString(result.house));
    emit playerLocationChanged(QString::fromStdString(result.location),
                                QStringLiteral("Shopping for school supplies"));
    emit campusMessageProduced(QStringLiteral("System"), QStringLiteral("Campus Notice"),
                               QString::fromStdString(result.message));
    if (eraPackage_) emit campusMessageProduced(QStringLiteral("Story"), QStringLiteral("时代旁白"),
        world::EraWorldPack::title(*eraPackage_) + QStringLiteral("：")
        + QString::fromStdString(eraPackage_->world_context));
    handleRefreshInventory();

    prologue::WandConfig wand;
    wand.woodId = QString::fromStdString(request.wandWoodId);
    wand.coreId = QString::fromStdString(request.wandCoreId);
    wand.woodName = QString::fromStdString(request.wandWoodName);
    wand.coreName = QString::fromStdString(request.wandCoreName);
    wand.lengthInches = request.wandLength;
    wand.flexibility = QString::fromStdString(request.wandFlexibility);
    wand.handleStyle = QString::fromStdString(request.wandHandleStyle);
    wand.finish = QString::fromStdString(request.wandFinish);
    wand.colorTone = QString::fromStdString(request.wandColorTone);
    wand.engraving = QString::fromStdString(request.wandEngraving);
    if (auto* session = activeSession()) {
        database::CharacterWandRecord wandRecord;
        wandRecord.characterId = session->characterId;
        wandRecord.woodId = request.wandWoodId;
        wandRecord.coreId = request.wandCoreId;
        wandRecord.woodName = request.wandWoodName;
        wandRecord.coreName = request.wandCoreName;
        wandRecord.lengthInches = request.wandLength;
        wandRecord.flexibility = request.wandFlexibility;
        wandRecord.handleStyle = request.wandHandleStyle;
        wandRecord.finish = request.wandFinish;
        wandRecord.colorTone = request.wandColorTone;
        wandRecord.engraving = request.wandEngraving;
        (void)storyProgressService_->saveWand(wandRecord);
        (void)storyProgressService_->saveState(
            {session->characterId, "prologue", "diagon_alley", "diagon_alley_arrival", {}});
        emit playerGoldChanged(50);
    }
    refreshCharacterProfile();
    prologueService_->begin(wand);
}

void CampusController::configureChatService(std::shared_ptr<arcane::database::MessageDAO> messageDao)
{
    chatService_ = std::make_unique<service::ChatService>(std::move(messageDao));
}

void CampusController::configureInventoryService(std::shared_ptr<arcane::database::InventoryDAO> inventoryDao)
{
    inventoryService_ = std::make_unique<service::InventoryService>(std::move(inventoryDao));
}

void CampusController::configureMapService(std::shared_ptr<arcane::database::InventoryDAO> inventoryDao,
                                           std::shared_ptr<arcane::database::LocationDAO> locationDao)
{
    mapService_ = std::make_unique<service::MapService>(std::move(inventoryDao),
                                                         std::move(locationDao));
}

void CampusController::configureCampusService(std::shared_ptr<arcane::database::RoomDAO> roomDao,
                                             std::shared_ptr<arcane::database::NPCDAO> npcDao)
{
    campusService_ = std::make_unique<service::CampusService>(std::move(roomDao),
                                                                std::move(npcDao));
}

void CampusController::configureSocialService(std::shared_ptr<arcane::database::FriendDAO> friendDao,
                                              std::shared_ptr<arcane::database::CharacterDAO> characterDao)
{
    socialService_ = std::make_unique<service::SocialService>(std::move(friendDao),
                                                               std::move(characterDao));
}

void CampusController::handleLogin(const QString& studentName, const QString& house)
{
    const auto result = sessionService_->enterCampus({studentName.toStdString(), house.toStdString()});
    if (!result.success) {
        publish({false, result.message});
        return;
    }
    emit loginAccepted(QString::fromStdString(result.studentName), QString::fromStdString(result.house));
    const auto* session = activeSession();
    const bool hasSavedStory = session
        && storyProgressService_->loadState(session->characterId).has_value();
    if (!hasSavedStory) {
        emit playerLocationChanged(QString::fromStdString(result.location), QStringLiteral("Breakfast"));
        emit campusMessageProduced(QStringLiteral("System"), QStringLiteral("Campus Notice"),
                                   QString::fromStdString(result.message));
    }
    // 登录成功后自动刷新背包，无需用户手动点菜单。
    handleRefreshInventory();
    firstTermState_.reset();
    eraPackage_.reset();
    ensureFirstTerm();
    restoreCustomNpcPack();
    refreshCharacterProfile();
    resumeSavedStory();
}

void CampusController::handleChat(const QString& channel, const QString& text)
{
    if ((channel == QLatin1String("Location") || channel == QStringLiteral("地点")
         || text.startsWith(QStringLiteral("/case "), Qt::CaseInsensitive))
        && tryHandleInvestigationInput(text)) return;
    if (!hasActiveStory()) {
        if (const auto action = character::libraryLedgerCommand(text)) {
            handleLibraryLedger(*action);
            return;
        }
    }
    if (freeExplorationActive_) {
        const QString action = text.trimmed();
        const QHash<QString, world::TermAction> termCommands{
            {QStringLiteral("吃饭"), world::TermAction::Eat},
            {QStringLiteral("在礼堂按时吃饭"), world::TermAction::Eat},
            {QStringLiteral("上课"), world::TermAction::Attend},
            {QStringLiteral("自由探索"), world::TermAction::Explore},
            {QStringLiteral("休息一晚"), world::TermAction::Rest},
            {QStringLiteral("回去休息"), world::TermAction::Rest},
            {QStringLiteral("跳过时段"), world::TermAction::Skip},
            {QStringLiteral("错过这餐"), world::TermAction::Skip},
            {QStringLiteral("缺席这节课"), world::TermAction::Skip},
            {QStringLiteral("熬夜"), world::TermAction::Skip},
            {QStringLiteral("进入禁林"), world::TermAction::EnterForest},
            {QStringLiteral("去禁林"), world::TermAction::EnterForest},
            {QStringLiteral("谨慎观察"), world::TermAction::ForestCareful},
            {QStringLiteral("深入禁林"), world::TermAction::ForestDeep},
            {QStringLiteral("冒险深入"), world::TermAction::ForestDeep},
            {QStringLiteral("撤离禁林"), world::TermAction::ForestRetreat},
            {QStringLiteral("接受救治"), world::TermAction::Recover},
            {QStringLiteral("接受校医救治"), world::TermAction::Recover},
            {QStringLiteral("施展漂浮咒托住铜鸟"), world::TermAction::AccidentCast},
            {QStringLiteral("提醒教授并协助同学"), world::TermAction::AccidentHelp},
            {QStringLiteral("先保护自己"), world::TermAction::AccidentIgnore}};
        if (termCommands.contains(action)
            || (action.startsWith(QStringLiteral("按时上")) && action.endsWith(QStringLiteral("课")))) {
            handleTermAction(termCommands.contains(action)
                ? termCommands.value(action) : world::TermAction::Attend);
            return;
        }
        const auto* session = activeSession();
        const QString location = session
            ? storySceneForCampusLocation(QString::fromStdString(session->currentLocation))
            : QString();
        if (action == QLatin1String("去图书馆") || action == QLatin1String("go to library")) {
            handleMove(QStringLiteral("library"));
            return;
        }
        if (action == QLatin1String("去礼堂") || action == QLatin1String("go to great hall")) {
            handleMove(QStringLiteral("great_hall"));
            return;
        }
        if (action == QLatin1String("去庭院") || action == QLatin1String("go to courtyard")) {
            handleMove(QStringLiteral("courtyard"));
            return;
        }
        if (action == QLatin1String("去变形术教室") || action == QLatin1String("go to transfiguration classroom")) {
            handleMove(QStringLiteral("transfiguration_classroom"));
            return;
        }
        if (action == QLatin1String("去霍格莫德") || action == QLatin1String("go to hogsmeade")) {
            handleMove(QStringLiteral("hogsmeade"));
            return;
        }
        const bool sceneInvestigation =
            (location == QLatin1String("great_hall")
             && (action.contains(QStringLiteral("罗温")) || action.contains(QStringLiteral("调查礼堂"))))
            || (location == QLatin1String("library")
                && (action.contains(QStringLiteral("调查")) || action.contains(QStringLiteral("观察旧书"))))
            || (location == QLatin1String("courtyard")
                && (action.contains(QStringLiteral("喷泉")) || action.contains(QStringLiteral("刻字"))));
        if ((action.contains(QStringLiteral("翻页")) || action.contains(QStringLiteral("调查旧书"))
             || action.compare(QStringLiteral("investigate book"), Qt::CaseInsensitive) == 0
             || sceneInvestigation)
            && (location == QLatin1String("great_hall")
                || location == QLatin1String("library")
                || location == QLatin1String("courtyard"))
            && rememberedEncounterOutcome_.isEmpty()) {
            (void)beginCampaignChapter(QStringLiteral("turning_pages"));
            return;
        }
        if ((action.contains(QStringLiteral("罗温"))
             || (eraPackage_ && action.contains(world::EraWorldPack::classmate(*eraPackage_))))
            && location == QLatin1String("great_hall")
            && !rememberedEncounterOutcome_.isEmpty()) {
            emit campusMessageProduced(QStringLiteral("Location"),
                eraPackage_ ? world::EraWorldPack::classmate(*eraPackage_) : QStringLiteral("罗温·维尔"),
                rememberedEncounterOutcome_ == QLatin1String("shared")
                    ? QStringLiteral("“艾琳的名字现在有人记得了。谢谢你愿意把故事讲出来。”")
                    : rememberedEncounterOutcome_ == QLatin1String("archived")
                        ? QStringLiteral("“你请教授好好保存了那页纸。我想，那样也很好。”")
                        : QStringLiteral("“我没再听到那本书的消息。如果你想保留沉默，我不会追问。”"));
            return;
        }
        if (action.contains(QStringLiteral("教授")) && location == QLatin1String("courtyard")
            && rememberedEncounterOutcome_ == QLatin1String("archived")) {
            emit campusMessageProduced(QStringLiteral("Location"),
                eraPackage_ ? world::EraWorldPack::professor(*eraPackage_) : QStringLiteral("弗立维教授"),
                QStringLiteral("“艾琳的名字已经写进档案。你的慎重帮了她。”"));
            return;
        }
        if ((action.contains(QStringLiteral("米拉")) || action.contains(QStringLiteral("管理员")))
            && location == QLatin1String("library")
            && rememberedEncounterOutcome_ == QLatin1String("private")) {
            emit campusMessageProduced(QStringLiteral("Location"), QStringLiteral("图书管理员米拉"),
                QStringLiteral("“那页仍放在原处。我记得你替它保留了安静。”"));
            return;
        }
        if (action.contains(QStringLiteral("最高层")) || action.contains(QStringLiteral("顶层"))) {
            emit campusMessageProduced(QStringLiteral("Story"), QStringLiteral("旁白"),
                QStringLiteral("你望向城堡高处的楼梯。最高层暂时还不能进入；现在可以先去大礼堂、变形术教室、图书馆或庭院，霍格莫德也已有可停留的场景。"));
            return;
        }
        if (action.contains(QStringLiteral("探索")) || action.contains(QStringLiteral("前往"))
            || action.contains(QStringLiteral("我要到"))) {
            emit campusMessageProduced(QStringLiteral("Story"), QStringLiteral("旁白"),
                QStringLiteral("你可以从左侧“场景 → 前往”选择地点，也可以输入“去图书馆”“去庭院”“去霍格莫德”等指令。其他地点会随之后的剧情逐步开放。"));
            return;
        }
    }
    const dto::ChatSendRequestDTO request{channel.toStdString(), text.trimmed().toStdString()};
    const auto validation = chatService_->validate(request);
    if (!validation.success) {
        publish(validation);
        return;
    }

    // Persist local story input against its current room. Multi-player routing remains
    // deliberately separate from this deterministic chapter runtime.
    if (auto* session = activeSession()) {
        const auto* storyState = storyRuntimeService_->state();
        const std::uint64_t roomId = storyState ? 9 : 1;
        (void)chatService_->saveMessage(session->characterId, roomId, request);
    }

    if (storyRuntimeService_->isActive()) {
        (void)storyRuntimeService_->submitText(text);
        return;
    }

    // Prefer an AI-generated reply when the user has configured an API key.
    if (core::DeepSeekClient::hasApiKey()) {
        const auto persona = npcForChannel(request.channel);
        const bool historicalLocation = eraPackage_ && firstTermState_
            && firstTermState_->eraId != "harry" && request.channel == "Location";
        const QString speaker = historicalLocation
            ? world::EraWorldPack::classmate(*eraPackage_) : QString::fromLatin1(persona.name);
        const QString systemPrompt =
            QStringLiteral("You are %1, a character in a Hogwarts-themed text RPG campus. "
                           "Personality: %2 Reply in 1-2 short English sentences, staying fully "
                           "in character. Never mention that you are an AI.")
                .arg(speaker, historicalLocation
                    ? QString::fromStdString(eraPackage_->world_context)
                    : QString::fromLatin1(persona.personality));
        deepSeekClient_->sendChat(systemPrompt, text,
                                  channel, speaker);
        return; // The reply arrives asynchronously via onAiReplyReceived.
    }

    // Fallback: hardcoded replies when no API key is configured.
    if (eraPackage_ && firstTermState_ && firstTermState_->eraId != "harry"
        && request.channel == "Location") {
        emit campusMessageProduced(QStringLiteral("Location"),
            world::EraWorldPack::classmate(*eraPackage_),
            QStringLiteral("我也在留意这几天的事。若你发现了线索，来礼堂和我谈谈。"));
        return;
    }
    const auto reply = chatService_->npcReply(request);
    emit campusMessageProduced(QString::fromStdString(reply.channel), QString::fromStdString(reply.speaker),
                               QString::fromStdString(reply.text));
}

void CampusController::onAiReplyReceived(const QString& channel, const QString& speaker, const QString& text)
{
    emit campusMessageProduced(channel, speaker, text);
}

void CampusController::onAiErrorOccurred(const QString& message)
{
    publish({false, message.toStdString()});
}

void CampusController::onTimePeriodChanged(int period)
{
    if (firstTermState_) return; // 学期由玩家行动推进，不受现实时间跳转影响。
    using namespace arcane::application::world;
    const auto timePeriod = static_cast<TimePeriod>(period);

    // 构造事件评估上下文。PlayerState 梳理：登录态/当前地点/时段。
    // 未来迁移到 TCP Server 时，服务端可以用同样的 context 在每个时段切换时评估事件。
    WorldEventContext context;
    context.period = timePeriod;
    auto* session = activeSession();
    context.playerOnline = (session != nullptr);
    context.locationId = session ? session->currentLocation : std::string{};

    // 评估世界事件并把产生的消息广播到聊天区。
    // 事件只产生"消息反馈"，不直接改数据库游戏状态（保持 AI / 事件边界清晰）。
    const auto results = evaluateWorldEvents(context);
    for (const auto& result : results) {
        emit campusMessageProduced(
            QStringLiteral("World"),
            QString::fromStdString(result.speaker),
            QString::fromStdString(result.message));
    }
}

void CampusController::handleStartNightPatrol(const QString& targetId)
{
    auto* session = activeSession();
    if (!session) {
        publish({false, "Enter the campus before starting a night patrol."});
        return;
    }

    const int hour = QTime::currentTime().hour();
    const bool termNight = firstTermState_ && firstTermState_->phase == 6;
    if (!(firstTermState_ ? (freeExplorationActive_ && termNight) : world::WorldClock::isCurfew(hour))) {
        publish({false, firstTermState_
            ? "夜游只能在学期日程的夜间进行。"
            : "It is not curfew hours. Night patrol is only meaningful between 23:00 and 06:00."});
        return;
    }

    // 没有活点地图，夜游风险高。
    const bool hasMap = inventoryService_->hasItemByName(
        session->characterId, "Marauder's Map");
    if (!hasMap) {
        emit campusMessageProduced(
            QStringLiteral("World"), QStringLiteral("Patrol"),
            QStringLiteral("Without the Marauder's Map, you stumble through the dark "
                           "corridors. Filch's cat yowls nearby \xe2\x80\x94 you retreat "
                           "before things get worse."));
        applyHousePointsChange(session->house, -5, "Risky night patrol without a map");
        publish({false, "Your night patrol was cut short \xe2\x80\x94 no map to guide you."});
        if (firstTermState_) handleTermAction(world::TermAction::Skip);
        return;
    }

    // 有地图，夜游成功。
    QString patrolMsg;
    if (targetId.isEmpty()) {
        patrolMsg = QStringLiteral("You slip through the moonlit corridors alone, the map "
                                   "guiding your every step. The castle feels alive in a way "
                                   "daylight never reveals.");
    } else {
        patrolMsg = QStringLiteral("You invite %1 to join your night patrol. Together, you "
                                   "trace secret passages and dodge Filch's lamp with "
                                   "practiced ease.").arg(targetId);
    }
    emit campusMessageProduced(QStringLiteral("World"), QStringLiteral("Night Patrol"), patrolMsg);
    // 夜游成功的冒险奖励。
    applyHousePointsChange(session->house, 3, "Successful night patrol with the Marauder's Map");
    publish({true, "Night patrol completed. The castle remembers."});
    if (firstTermState_) handleTermAction(world::TermAction::Skip);
}

void CampusController::applyHousePointsChange(const std::string& house, int delta, const std::string& reason)
{
    emit housePointsChanged(
        QString::fromStdString(house),
        delta,
        QString::fromStdString(reason));
    // 同步把带学院颜色的富文本日志推送到聊天/事件面板。
    emit richCampusMessageProduced(
        QStringLiteral("House Cup"),
        QStringLiteral("House Points"),
        buildHousePointsHtml(house, delta, reason));
}

void CampusController::slotAddHousePoints(const QString& house, int points)
{
    if (points <= 0) {
        publish({false, "Points to add must be positive."});
        return;
    }
    applyHousePointsChange(house.toStdString(), points, "Manual house points award");
    publish({true, house.toStdString() + " +" + std::to_string(points) + " pts."});
}

void CampusController::slotDeductHousePoints(const QString& house, int points)
{
    if (points <= 0) {
        publish({false, "Points to deduct must be positive."});
        return;
    }
    applyHousePointsChange(house.toStdString(), -points, "Manual house points deduction");
    publish({true, house.toStdString() + " -" + std::to_string(points) + " pts."});
}

void CampusController::handleMakeChoice(const QString& choiceId)
{
    if (firstTermState_ && firstTermState_->eraId != "harry") {
        emit feedbackProduced(QStringLiteral("这个时代尚未开放旧版校园选项；可以继续当前的时代剧情与探索。"));
        return;
    }
    auto* session = activeSession();
    if (!session) {
        publish({false, "Enter the campus before making story choices."});
        return;
    }
    const dto::ChoiceRequestDTO request{session->characterId, choiceId.toStdString()};
    const auto result = narrativeService_->applyChoice(request);
    if (!result.success) {
        publish({false, result.message});
        return;
    }
    emit richCampusMessageProduced(
        QStringLiteral("Story"), QStringLiteral("Narrative"), buildNarrativeHtml(result));
    publish({true, result.message});
}

void CampusController::handleQueryReputation()
{
    auto* session = activeSession();
    if (!session) {
        publish({false, "Enter the campus to view your reputation."});
        return;
    }
    const auto rep = narrativeService_->queryReputation({session->characterId});
    if (!rep.success) {
        publish({false, rep.message});
        return;
    }
    emit richCampusMessageProduced(
        QStringLiteral("Story"), QStringLiteral("Reputation"), buildReputationHtml(rep));
    publish({true, rep.message});
}

void CampusController::handlePrologueChoice(int index)
{
    if (storyRuntimeService_->isActive()) {
        (void)storyRuntimeService_->submitChoice(index);
        return;
    }
    if (prologueService_->isActive()) {
        prologueService_->submitChoice(index);
        return;
    }
    if (freeExplorationActive_ && index >= 0 && index < termChoices_.size()) {
        const auto choice = termChoices_.at(index);
        if (const auto* action = std::get_if<world::TermAction>(&choice)) handleTermAction(*action);
        else handleInvestigationAction(std::get<QString>(choice));
        return;
    }
    publish({false, "No active story choice to respond to."});
}

void CampusController::handleMove(const QString& locationId)
{
    if (firstTermState_ && firstTermState_->accidentPending) {
        emit feedbackProduced(QStringLiteral("请先处理教室里的意外。"));
        return;
    }
    if (firstTermState_ && firstTermState_->forestChoice) {
        emit feedbackProduced(QStringLiteral("先决定如何处理禁林中的危险。"));
        return;
    }
    if (storyRuntimeService_->isActive()) {
        const auto* state = storyRuntimeService_->state();
        if (!state || state->chapterId != QLatin1String("turning_pages")) {
            emit feedbackProduced(QStringLiteral("先完成当前剧情，再探索校园。"));
            return;
        }
        const QString from = state->currentSceneId;
        if (from == locationId) return;
        const QHash<QString, QString> routes{
            {QStringLiteral("great_hall:library"), QStringLiteral("hall_to_library")},
            {QStringLiteral("great_hall:courtyard"), QStringLiteral("hall_to_courtyard")},
            {QStringLiteral("library:great_hall"), QStringLiteral("library_to_hall")},
            {QStringLiteral("library:courtyard"), QStringLiteral("library_to_courtyard")},
            {QStringLiteral("courtyard:great_hall"), QStringLiteral("courtyard_to_hall")},
            {QStringLiteral("courtyard:library"), QStringLiteral("courtyard_to_library")}};
        const auto route = routes.value(from + QLatin1Char(':') + locationId);
        if (!route.isEmpty()) {
            (void)storyRuntimeService_->submitAction(route);
            return;
        }
        storyRuntimeService_->stop();
        freeExplorationActive_ = true;
        emit choicesPresented({});
        emit sceneHeaderChanged(QStringLiteral("霍格沃茨 · 自主探索"));
        emit inputHintChanged(QStringLiteral("描述你想探索的地点、角色或行动……"));
        emit campusMessageProduced(QStringLiteral("Story"), QStringLiteral("旁白"),
            QStringLiteral("你暂时放下旧书的线索。以后仍可回来继续调查。"));
        ensureFirstTerm();
        publishFirstTerm();
    }
    auto* session = activeSession();
    if (!session) {
        publish({false, "Enter the campus before travelling."});
        return;
    }
    const auto route = open_world::talestate::OpenWorldRouteGuard::check(
        storySceneForCampusLocation(QString::fromStdString(session->currentLocation)).toStdString(),
        locationId.toStdString());
    if (!route.allowed) {
        emit feedbackProduced(QStringLiteral("目前没有从这里通往该地点的路线。"));
        return;
    }
    auto moved = *session;
    const auto result = campusService_->moveTo(moved, {locationId.toStdString()});
    if (!result.success) {
        publish(result);
        return;
    }
    if (result.success) {
        if (freeExplorationActive_ && firstTermState_) {
            auto next = *firstTermState_;
            next.explorationScene = locationId.toStdString();
            if (firstTermStore_ && !firstTermStore_->save(session->characterId, next)) {
                emit feedbackProduced(QStringLiteral("地点保存失败，你仍在原处。"));
                return;
            }
            *firstTermState_ = std::move(next);
        }
        *session = std::move(moved);
        // The UI and story runtime use stable scene IDs; the DAO uses room names.
        session->currentLocation = locationId.toStdString();
        session->currentState = "Free exploration";
        const QHash<QString, QString> sceneTitles{
            {QStringLiteral("great_hall"), TR("loc.greathall")},
            {QStringLiteral("charms_classroom"), TR("loc.charmsclassroom")},
            {QStringLiteral("transfiguration_classroom"), TR("loc.classroom")},
            {QStringLiteral("greenhouse_three"), TR("loc.greenhouse")},
            {QStringLiteral("defense_classroom"), TR("loc.defenseclassroom")},
            {QStringLiteral("forbidden_forest"), TR("loc.forbiddenforest")},
            {QStringLiteral("library"), TR("loc.library")},
            {QStringLiteral("courtyard"), TR("loc.courtyard")},
            {QStringLiteral("hogsmeade"), TR("loc.hogsmeade")}};
        emit sceneHeaderChanged(sceneTitles.value(locationId, locationId));
        const QString scene = locationId == QLatin1String("charms_classroom")
            ? QStringLiteral("魔咒课教室里还留着练习时的羽毛和粉笔印。按学期日程来上课，才能增长魔咒学能力。")
            : locationId == QLatin1String("greenhouse_three")
            ? QStringLiteral("三号温室弥漫着潮湿的草木气息。上课时别忘了戴好防护手套。")
            : locationId == QLatin1String("defense_classroom")
            ? QStringLiteral("黑魔法防御术教室里，练习用的护盾仍在微微发亮。")
            : locationId == QLatin1String("forbidden_forest")
            ? QStringLiteral("你停在禁林边缘。树影深处并不安全；请先做出眼前的剧情选择。")
            : locationId == QLatin1String("library")
            ? QStringLiteral("书架间有一册会自行翻页的魔咒史，几位同学正在低声讨论。")
            : locationId == QLatin1String("courtyard")
                ? QStringLiteral("庭院里晚风吹动长袍，有学生正在练习刚学会的漂浮咒。")
                : locationId == QLatin1String("great_hall")
                    ? QStringLiteral("礼堂的长桌重新热闹起来，今天的课堂传闻正在学生之间流转。")
                    : locationId == QLatin1String("transfiguration_classroom")
                        ? QStringLiteral("变形术教室的桌面收拾得整整齐齐。这里暂时没有正在发生的事件，你可以观察四周，或前往别处。")
                        : QStringLiteral("霍格莫德的街道在你面前展开。这里的故事还未开始，你可以停留片刻，或返回校园。");
        emit campusMessageProduced(QStringLiteral("Story"), QStringLiteral("旁白"), scene);
        if (locationId == QLatin1String("great_hall")) {
            emit campusMessageProduced(QStringLiteral("Location"),
                eraPackage_ ? world::EraWorldPack::classmate(*eraPackage_) : QStringLiteral("罗温·维尔"),
                rememberedEncounterOutcome_.isEmpty()
                    ? QStringLiteral("“图书馆那本自己翻页的书像在找人。你想一起查查吗？输入‘调查翻页的书’。”")
                    : QStringLiteral("“关于那本书，我还记得你当时的选择。想聊聊就叫我。”"));
        } else if (locationId == QLatin1String("courtyard")) {
            emit campusMessageProduced(QStringLiteral("Location"),
                eraPackage_ ? world::EraWorldPack::professor(*eraPackage_) : QStringLiteral("弗立维教授"),
                QStringLiteral("“喷泉旁那盏灯有一段很久以前的故事。你可以读读刻字。”"));
        } else if (locationId == QLatin1String("library")) {
            emit campusMessageProduced(QStringLiteral("Location"), QStringLiteral("图书管理员米拉"),
                QStringLiteral("“那本自己翻页的旧书可以调查，但请轻一些。”"));
        }
        // 宵禁+限制区域+活点地图检查
        const int hour = QTime::currentTime().hour();
        const bool curfewActive = firstTermState_
            ? firstTermState_->phase == 6 : world::WorldClock::isCurfew(hour);
        const bool restricted = campusService_->checkRoomRestricted(locationId.toStdString());

        if (curfewActive && restricted) {
            const bool hasMap = inventoryService_->hasItemByName(
                session->characterId, "Marauder's Map");
            if (hasMap) {
                emit campusMessageProduced(
                    QStringLiteral("World"), QStringLiteral("Marauder's Map"),
                    QStringLiteral("Your map glows faintly \xe2\x80\x94 passages shift to show "
                                   "you a safe route past the patrols."));
            } else {
                // 随机巡逻警告（用毫秒数取模，避免引入 <random> 增加复杂度）。
                static const QStringList warnings = {
                    QStringLiteral("Filch's lamp swings around the corner \xe2\x80\x94 you barely "
                                   "dodge behind a suit of armor."),
                    QStringLiteral("Mrs. Norris fixes her lamp-like eyes on you from the shadows. "
                                   "You've been spotted."),
                    QStringLiteral("A prefect's footsteps echo down the corridor. 'Hey! You! Halt!'")
                };
                const int index = QTime::currentTime().msec() % warnings.size();
                emit campusMessageProduced(
                    QStringLiteral("World"), QStringLiteral("Patrol"), warnings[index]);

                // 扣学院分 -5。
                applyHousePointsChange(session->house, -5,
                    "Curfew violation at " + session->currentLocation);
            }
        }

        emit playerLocationChanged(QString::fromStdString(session->currentLocation),
                                   QString::fromStdString(session->currentState));
        if (freeExplorationActive_ && firstTermState_) {
            if (character::checkLibraryLedger(*firstTermState_, locationId, false,
                    world::TermAction::AskAboutLibraryLedger) == character::LedgerDecision::Allowed) {
                const bool zh = arcane::ui::I18n::instance().language() == arcane::ui::I18n::Lang::Chinese;
                emit campusMessageProduced(QStringLiteral("Story"), zh ? QStringLiteral("旁白") : QStringLiteral("Narrator"),
                    zh ? QStringLiteral("高架上一册厚重的借阅册缓缓滑出，旁边的同学还低着头。你可以先处理它，也可以继续手头的事。")
                       : QStringLiteral("A heavy ledger slips toward the edge of the top shelf. A nearby student hasn't noticed. You can intervene or carry on."));
            }
            publishFirstTerm(false);
        }
    }
}

void CampusController::handleCourseJoin(const QString& courseId)
{
    if (storyRuntimeService_->isActive()) {
        emit feedbackProduced(QStringLiteral("先完成当前剧情，再选择课程。"));
        return;
    }
    auto* session = activeSession();
    if (!session) {
        publish({false, "Enter the campus before joining a class."});
        return;
    }
    if (firstTermState_ && !firstTermState_->complete) {
        const QHash<QString, QString> rooms{
            {QStringLiteral("charms"), QStringLiteral("charms_classroom")},
            {QStringLiteral("transfiguration"), QStringLiteral("transfiguration_classroom")},
            {QStringLiteral("herbology"), QStringLiteral("greenhouse_three")},
            {QStringLiteral("defense"), QStringLiteral("defense_classroom")}};
        const QString room = rooms.value(courseId);
        if (room.isEmpty()) return;
        handleMove(room);
        const int subject = world::FirstTermEngine::subjectFor(*firstTermState_);
        if (subject >= 0 && room == QLatin1String(world::FirstTermEngine::classroomFor(subject)))
            handleTermAction(world::TermAction::Attend);
        return;
    }
    const auto result = campusService_->joinCourse(*session, {courseId.toStdString()});
    publish(result);
    if (result.success) {
        emit playerLocationChanged(QString::fromStdString(session->currentLocation),
                                   QString::fromStdString(session->currentState));
    }
}

void CampusController::handleCourseDetails(const QString& courseId)
{
    publish(campusService_->describeCourse({courseId.toStdString()}));
}

void CampusController::handleProfessorInfo(const QString& professorId)
{
    publish(campusService_->describeProfessor(professorId.toStdString()));
}

void CampusController::handleItemUse(const QString& itemId)
{
    publish(inventoryService_->useItem({itemId.toStdString(), {}}));
}

void CampusController::handleItemInspect(const QString& itemId)
{
    publish(inventoryService_->inspectItem({itemId.toStdString(), {}}));
}

void CampusController::handleItemGift(const QString& itemId, const QString& npcId)
{
    publish(inventoryService_->giftItem({itemId.toStdString(), npcId.toStdString()}));
}

void CampusController::handleStudy(const QString& locationId)
{
    if (locationId != QLatin1String("library")) {
        emit feedbackProduced(QStringLiteral("只有在图书馆才能安静学习。"));
        return;
    }
    const bool chinese = arcane::ui::I18n::instance().language()
        == arcane::ui::I18n::Lang::Chinese;
    emit campusMessageProduced(QStringLiteral("Story"),
        chinese ? QStringLiteral("旁白") : QStringLiteral("Narrator"),
        chinese ? QStringLiteral("你在书架旁坐下，安静地读了一会儿书。")
                : QStringLiteral("You find a quiet place beside the shelves and read for a while."));
}

void CampusController::handleRest(const QString& locationId)
{
    if (!activeSession()) return;
    if (storyRuntimeService_->isActive() || prologueService_->isActive()) {
        emit feedbackProduced(QStringLiteral("先完成当前剧情，再找地方休息。"));
        return;
    }
    if (freeExplorationActive_ && firstTermState_ && firstTermState_->phase == 6) {
        handleTermAction(world::TermAction::Rest);
        return;
    }
    const QString place = locationId == QLatin1String("library") ? TR("loc.library")
        : locationId == QLatin1String("courtyard") ? TR("loc.courtyard")
        : locationId == QLatin1String("transfiguration_classroom") ? TR("loc.classroom")
        : locationId == QLatin1String("hogsmeade") ? TR("loc.hogsmeade")
        : locationId == QLatin1String("great_hall") ? TR("loc.greathall")
        : QString();
    const bool chinese = arcane::ui::I18n::instance().language()
        == arcane::ui::I18n::Lang::Chinese;
    emit campusMessageProduced(QStringLiteral("Story"),
        chinese ? QStringLiteral("旁白") : QStringLiteral("Narrator"),
        chinese ? (place.isEmpty() ? QStringLiteral("你稍作休息，整理了一下思绪。")
                                   : QStringLiteral("你在%1稍作休息，整理了一下思绪。").arg(place))
                : (place.isEmpty() ? QStringLiteral("You take a short break and gather your thoughts.")
                                   : QStringLiteral("You take a short break in %1 and gather your thoughts.").arg(place)));
}

void CampusController::handleActivity(const QString& activityId)
{
    publish(campusService_->joinActivity(activityId.toStdString()));
}

void CampusController::handleMemberSelected(const QString& memberId)
{
    if (memberId.isEmpty()) return;
    if (npcCatalog_.find(memberId)) {
        handleNpcTalk({memberId, {}});
        return;
    }
    const QHash<QString, QString> names{
        {QStringLiteral("npc_gareth"), TR("npc.gareth")},
        {QStringLiteral("npc_hermione"), TR("npc.hermione")},
        {QStringLiteral("prof_mcgonagall"), TR("npc.mcgonagall")},
        {QStringLiteral("player_002"), TR("npc.cedric")},
        {QStringLiteral("ghost_gray_lady"), TR("npc.grey")},
        {QStringLiteral("shop_ollivander"), TR("npc.ollivander")},
        {QStringLiteral("npc_rowan_vale"), TR("npc.rowan")},
        {QStringLiteral("keeper_bramble"), TR("npc.bramble")},
        {QStringLiteral("deputy_head"), TR("npc.deputyhead")},
        {QStringLiteral("sorting_hat"), TR("npc.sortinghat")},
        {QStringLiteral("prof_flitwick"), TR("npc.flitwick")}};
    QString displayName = names.value(memberId, memberId);
    if (eraPackage_ && memberId == QLatin1String("npc_rowan_vale"))
        displayName = world::EraWorldPack::classmate(*eraPackage_);
    else if (eraPackage_ && memberId == QLatin1String("prof_flitwick"))
        displayName = world::EraWorldPack::professor(*eraPackage_);
    emit campusMessageProduced(QStringLiteral("Location"), displayName,
        arcane::ui::I18n::instance().language() == arcane::ui::I18n::Lang::Chinese
            ? QStringLiteral("对方向你点点头，暂时没有新的话题。")
            : QStringLiteral("They nod to you, but have nothing new to say just yet."));
}

void CampusController::handlePrivateChat(const QString& memberId)
{
    publish(socialService_->startPrivateChat(memberId.toStdString()));
}

void CampusController::handleProfile(const QString& memberId)
{
    publish(socialService_->viewProfile(memberId.toStdString()));
}

void CampusController::handleUseMaraudersMap(std::uint64_t roomId)
{
    if (!mapService_) {
        publish({false, "The Marauder's Map is not available in demo mode."});
        return;
    }
    auto* session = activeSession();
    if (!session) {
        publish({false, "Enter the campus before consulting the map."});
        return;
    }

    const dto::MapUseRequestDTO request{session->characterId, roomId};
    const auto result = mapService_->useMaraudersMap(request);

    if (!result.success) {
        publish({false, result.message});
        return;
    }

    emit maraudersMapRevealed(QString::fromStdString(result.spellQuote),
                              result.onlineCount,
                              result.players);
    publish({true, result.message});
}

void CampusController::handleRefreshInventory()
{
    auto* session = activeSession();
    if (!session) {
        publish({false, "Enter the campus before opening your inventory."});
        return;
    }
    const dto::InventoryListRequestDTO request{session->characterId};
    const auto result = inventoryService_->listInventory(request);
    if (!result.success) {
        publish({false, result.message});
        return;
    }
    emit inventoryRefreshed(result.items);
    publish({true, result.message});
}

void CampusController::beginDiagonAlley(const QString& sceneId, const QStringList& initialFlags)
{
    auto* session = activeSession();
    if (!session) return;

    if (!ensureStoryCampaign()) return;
    auto chapterValue = storyCampaignService_->chapter(QStringLiteral("diagon_alley_shopping"));
    if (!chapterValue) {
        emit feedbackProduced(QStringLiteral("The Diagon Alley campaign chapter is unavailable."));
        return;
    }
    story::adapters::DiagonAlleyChapterAdapter adapter;
    auto chapter = std::move(*chapterValue);

    story::StoryRuntimeState runtimeState;
    bool restoredGenericState = false;
    if (storyPersistenceService_) {
        const auto restored = storyPersistenceService_->load(chapter, session->characterId);
        if (!restored.success) {
            emit feedbackProduced(restored.error);
            return;
        }
        runtimeState = restored.state;
        restoredGenericState = restored.found;
    } else {
        runtimeState.characterId = session->characterId;
        runtimeState.chapterId = chapter.chapterId;
        runtimeState.contentVersion = chapter.contentVersion;
        runtimeState.currentSceneId = chapter.entrySceneId;
        runtimeState.gold = storyProgressService_->currentGold(session->characterId).value_or(50);
    }

    // The v4 database may still contain the legacy "diagon_alley" row. Seed the
    // first generic save from it once; after that, the versioned generic state is
    // authoritative and these values are deliberately ignored.
    if (!restoredGenericState) {
        adapter.seedFromLegacyProgress(runtimeState, chapter, sceneId, initialFlags);
    }

    // A claimed wand is stored as both an inventory item and a character record.
    // Preserve the original chapter fact for completion-rule compatibility.
    if (runtimeState.inventory.value(1, 0) > 0
        || runtimeState.characterAttributes.contains(QStringLiteral("wand_wood"))) {
        runtimeState.flags.insert(QStringLiteral("wand"));
    }

    session->currentLocation = "diagon_alley";
    session->currentState = "Shopping for school supplies";
    emit playerLocationChanged(QStringLiteral("diagon_alley"),
                               QStringLiteral("Shopping for school supplies"));
    emit playerGoldChanged(runtimeState.gold);
    (void)storyRuntimeService_->start(std::move(chapter), std::move(runtimeState));
}

bool CampusController::ensureStoryCampaign()
{
    if (storyCampaignService_->isLoaded()) return true;
    QStringList errors;
    if (storyCampaignService_->loadBuiltIn(errors)) return true;
    emit feedbackProduced(
        QStringLiteral("The story campaign could not be loaded: %1")
            .arg(errors.join(QStringLiteral("; "))));
    return false;
}

bool CampusController::beginCampaignChapter(const QString& chapterId)
{
    if (!ensureStoryCampaign()) return false;
    if (chapterId == QLatin1String("diagon_alley_shopping")) {
        beginDiagonAlley();
        return storyRuntimeService_->isActive();
    }
    auto chapter = storyCampaignService_->chapterForEra(chapterId,
        firstTermState_ ? QString::fromStdString(firstTermState_->eraId) : QStringLiteral("harry"));
    if (!chapter) {
        emit feedbackProduced(QStringLiteral("The requested story chapter is unavailable."));
        return false;
    }
    return startStoryChapter(std::move(*chapter));
}

void CampusController::enterFreeExplorationMode(bool announce)
{
    const auto* state = storyRuntimeService_->state();
    if (!state || (state->chapterId != QLatin1String("first_charms_lesson")
                   && state->chapterId != QLatin1String("turning_pages"))
        || !state->chapterCompleted
        || !state->flags.contains(QStringLiteral("open_world_handoff_ready"))) {
        return;
    }

    QString freeLocation = state->currentSceneId;
    if (state->chapterId == QLatin1String("turning_pages")) {
        rememberedEncounterOutcome_ = state->flags.contains(QStringLiteral("book_shared_with_rowan"))
            ? QStringLiteral("shared")
            : state->flags.contains(QStringLiteral("book_archived"))
                ? QStringLiteral("archived") : QStringLiteral("private");
    }
    // Active chapters always restore through their own runtime; this position belongs only to free exploration.
    ensureFirstTerm();
    auto* session = activeSession();
    if (session && firstTermState_) {
        if (announce) {
            const auto& saved = firstTermState_->explorationScene;
            if (open_world::talestate::OpenWorldRouteGuard::containsScene(saved)) freeLocation = QString::fromStdString(saved);
            else if (firstTermState_->forestChoice) freeLocation = QStringLiteral("forbidden_forest");
        } else {
            auto next = *firstTermState_;
            next.explorationScene = freeLocation.toStdString();
            if (!firstTermStore_ || firstTermStore_->save(session->characterId, next)) *firstTermState_ = std::move(next);
            else emit feedbackProduced(QStringLiteral("离开章节时暂未保存新地点。"));
        }
    }
    if (session) {
        session->currentLocation = freeLocation.toStdString();
        session->currentState = "Free exploration";
        emit playerLocationChanged(freeLocation,
                                   QStringLiteral("Free exploration"));
    }

    storyRuntimeService_->stop();
    freeExplorationActive_ = true;
    emit choicesPresented({});

    const bool chinese = arcane::ui::I18n::instance().language()
        == arcane::ui::I18n::Lang::Chinese;
    emit sceneHeaderChanged(eraPackage_
        ? world::EraWorldPack::title(*eraPackage_)
        : (chinese ? QStringLiteral("霍格沃茨 · 自主探索")
                   : QStringLiteral("Hogwarts · Free Exploration")));
    emit inputHintChanged(chinese
                              ? QStringLiteral("描述你想探索的地点、角色或行动……")
                              : QStringLiteral("Describe the place, person, or action you want to explore..."));

    if (announce) {
        emit richCampusMessageProduced(
            QStringLiteral("World"),
            chinese ? QStringLiteral("校园指引") : QStringLiteral("Campus Guide"),
            chinese
                ? QStringLiteral("<b>校园向你开放。</b><br>礼堂里的%1想谈一本自己翻页的书；你也可以先去图书馆、庭院，或者自由交谈。")
                    .arg(eraPackage_ ? world::EraWorldPack::classmate(*eraPackage_) : QStringLiteral("罗温"))
                : QStringLiteral("<b>The campus is open.</b><br>A classmate in the Great Hall has heard of a book that turns its own pages. You can also visit the library or courtyard, or speak freely."));
    }
    publishFirstTerm();
}

void CampusController::ensureFirstTerm()
{
    if (firstTermState_) {
        if (!eraPackage_) {
            QString error;
            eraPackage_ = world::EraWorldPack::load(
                QString::fromStdString(firstTermState_->eraId), &error);
            if (!eraPackage_) emit feedbackProduced(error);
        }
        emit worldEraChanged(QString::fromStdString(firstTermState_->eraId));
        return;
    }
    auto* session = activeSession();
    if (!session) return;
    firstTermState_ = firstTermStore_ ? firstTermStore_->load(session->characterId)
                                      : std::nullopt;
    if (!firstTermState_) {
        firstTermState_ = world::FirstTermState{};
        if (firstTermStore_ && !firstTermStore_->save(session->characterId, *firstTermState_))
            emit feedbackProduced(QStringLiteral("第一学期进度暂时无法写入本地存档。"));
    }
    QString error;
    eraPackage_ = world::EraWorldPack::load(QString::fromStdString(firstTermState_->eraId), &error);
    if (!eraPackage_) emit feedbackProduced(error);
    auto next = *firstTermState_;
    const world::TaleStateTermStory story(eraPackage_.get());
    if (!story.activateAvailableEvents(next, QRandomGenerator::global()->generate()).empty()) {
        if (firstTermStore_ && firstTermStore_->save(session->characterId, next)) firstTermState_ = std::move(next);
        else emit feedbackProduced(QStringLiteral("调查档案暂时无法保存。"));
    }
    emit worldEraChanged(QString::fromStdString(firstTermState_->eraId));
}

std::optional<character::Profile> CampusController::refreshCharacterProfile()
{
    const auto* session = activeSession();
    auto profile = session && profileReader_ ? profileReader_->load(session->characterId, firstTermState_) : std::nullopt;
    emit characterProfileChanged(profile);
    return profile;
}

void CampusController::publishFirstTerm(bool announce)
{
    refreshSceneNpcs();
    if (!firstTermState_) return;
    const auto profile = refreshCharacterProfile();
    const auto& state = *firstTermState_;
    const int subject = world::FirstTermEngine::subjectFor(state);
    const QString schedule = state.complete ? QStringLiteral("第一学期前五周已完成")
        : QStringLiteral("第%1周 · 周%2 · %3%4")
        .arg(world::FirstTermEngine::week(state))
        .arg(QStringList{QStringLiteral("一"), QStringLiteral("二"), QStringLiteral("三"),
                         QStringLiteral("四"), QStringLiteral("五"), QStringLiteral("六"),
                         QStringLiteral("日")}.at(world::FirstTermEngine::weekday(state)))
        .arg(QString::fromUtf8(world::FirstTermEngine::phaseName(state)))
        .arg(subject >= 0 ? QStringLiteral(" · %1").arg(QString::fromUtf8(world::FirstTermEngine::subjectName(subject))) : QString());
    QVector<int> subjects;
    for (int value : state.subjects) subjects.push_back(value);
    auto morning = state;
    morning.phase = 1;
    auto afternoon = state;
    afternoon.phase = 3;
    const QString displaySchedule = eraPackage_
        ? world::EraWorldPack::title(*eraPackage_) + QStringLiteral(" · ") + schedule : schedule;
    emit termProgressChanged(displaySchedule, world::FirstTermEngine::week(state),
        state.complete ? -1 : world::FirstTermEngine::weekday(state),
        state.health, state.reputation, subjects,
        state.complete ? -1 : world::FirstTermEngine::subjectFor(morning),
        state.complete ? -1 : world::FirstTermEngine::subjectFor(afternoon));
    termChoices_.clear();
    QStringList labels;
    auto add = [&](world::TermAction action, const QString& label) {
        termChoices_.push_back(action); labels.push_back(label);
    };
    const bool zh = arcane::ui::I18n::instance().language() == arcane::ui::I18n::Lang::Chinese;
    const auto* session = activeSession();
    const auto location = session ? storySceneForCampusLocation(QString::fromStdString(session->currentLocation)) : QString{};
    if (freeExplorationActive_ && !hasActiveStory()) emit onlineSceneChanged(location);
    for (const auto& choice : world::CopperBirdInvestigation::choices(state, location, zh)) {
        termChoices_.push_back(choice.id);
        labels.push_back(choice.label);
    }
    const auto offerLedger = [&] {
        using enum world::TermAction;
        const bool knowsLevitation = profile && profile->knowsLevitation();
        if (character::checkLibraryLedger(state, location, knowsLevitation, CatchLibraryLedger) == character::LedgerDecision::Allowed)
            add(CatchLibraryLedger, zh ? QStringLiteral("用漂浮咒托住借阅册") : QStringLiteral("Cast Levitation on the ledger"));
        if (character::checkLibraryLedger(state, location, knowsLevitation, AskAboutLibraryLedger) == character::LedgerDecision::Allowed)
            add(AskAboutLibraryLedger, zh ? QStringLiteral("请同学帮忙接住借阅册") : QStringLiteral("Ask for help with the ledger"));
    };
    if (const auto hint = world::CopperBirdInvestigation::hint(state, zh); !hint.isEmpty()) {
        emit inputHintChanged(hint);
    } else if (location == QLatin1String("library") && state.libraryLedger == world::LibraryLedgerOutcome::Unresolved
        && !state.accidentPending && !state.critical && !state.forestChoice) {
        emit inputHintChanged(zh ? QStringLiteral("高架上的借阅册正在滑落。你可以先接住它，也可以继续探索。")
                                : QStringLiteral("The ledger is slipping. You can catch it or keep exploring."));
    } else {
        emit inputHintChanged(zh ? QStringLiteral("按当前课表行动，或在场景抽屉选择想去的地方。")
                                : QStringLiteral("Follow your timetable or choose a place to explore in the scene drawer."));
    }
    if (state.complete) {
        offerLedger();
        emit choicesPresented(labels);
        if (!announce) return;
        emit campusMessageProduced(QStringLiteral("Story"), QStringLiteral("学期旁白"),
            QStringLiteral("第一学期前五周结束。你上了%1节课，缺席%2节，吃了%3餐；这些成绩和选择已留在存档中。")
                .arg(state.attended).arg(state.missed).arg(state.meals));
        return;
    }
    if (state.accidentPending) {
        if (state.subjects[0] >= 15)
            add(world::TermAction::AccidentCast, QStringLiteral("施展漂浮咒托住铜鸟"));
        add(world::TermAction::AccidentHelp, QStringLiteral("提醒教授并协助同学"));
        add(world::TermAction::AccidentIgnore, QStringLiteral("先保护自己"));
    } else if (state.critical) add(world::TermAction::Recover, QStringLiteral("接受校医救治"));
    else if (state.forestChoice) {
        add(world::TermAction::ForestCareful, QStringLiteral("谨慎观察"));
        add(world::TermAction::ForestDeep, QStringLiteral("冒险深入"));
        add(world::TermAction::ForestRetreat, QStringLiteral("撤离禁林"));
    } else if (state.phase == 0 || state.phase == 2 || state.phase == 4) {
        add(world::TermAction::Eat, QStringLiteral("在礼堂按时吃饭"));
        add(world::TermAction::Skip, QStringLiteral("错过这餐"));
    } else if (subject >= 0) {
        add(world::TermAction::Attend, QStringLiteral("按时上%1课").arg(QString::fromUtf8(world::FirstTermEngine::subjectName(subject))));
        add(world::TermAction::Skip, QStringLiteral("缺席这节课"));
    } else if (state.phase == 6) {
        add(world::TermAction::Rest, QStringLiteral("回去休息"));
        add(world::TermAction::Skip, QStringLiteral("熬夜"));
    } else {
        add(world::TermAction::Explore, QStringLiteral("自由探索"));
        if (state.phase == 5) add(world::TermAction::EnterForest, QStringLiteral("从庭院靠近禁林"));
        add(world::TermAction::Skip, QStringLiteral("跳过这段时间"));
    }
    offerLedger();
    emit choicesPresented(labels);
    if (!announce) return;
    emit campusMessageProduced(QStringLiteral("System"), QStringLiteral("学期日程"),
        schedule + QStringLiteral("。健康 %1/100，声望 %2。先移动到对应地点，再选择行动；也可以选择跳过。")
            .arg(state.health).arg(state.reputation));
}

void CampusController::handleTermAction(world::TermAction action)
{
    if (character::isLibraryLedgerAction(action)) {
        handleLibraryLedger(action);
        return;
    }
    if (!freeExplorationActive_ || !firstTermState_) return;
    auto* session = activeSession();
    if (!session) return;
    const world::TaleStateTermStory story(eraPackage_.get());
    const auto result = world::FirstTermEngine::apply(*firstTermState_, action,
        storySceneForCampusLocation(QString::fromStdString(session->currentLocation)).toStdString(),
        &story);
    if (!result.accepted) {
        const QString reason = QString::fromStdString(result.narration);
        emit feedbackProduced(reason);
        emit campusMessageProduced(QStringLiteral("System"), QStringLiteral("学期日程"), reason);
        return;
    }
    const bool forestEntry = action == world::TermAction::EnterForest;
    const bool forestExit = action == world::TermAction::ForestCareful
        || action == world::TermAction::ForestDeep || action == world::TermAction::ForestRetreat;
    do_model::PlayerSessionDO moved = *session;
    if (forestEntry || forestExit) {
        const std::string destination = forestEntry ? "forbidden_forest" : "courtyard";
        const auto route = open_world::talestate::OpenWorldRouteGuard::check(
            storySceneForCampusLocation(QString::fromStdString(session->currentLocation)).toStdString(),
            destination);
        if (!route.allowed || !campusService_->moveTo(moved, {destination}).success) {
            emit feedbackProduced(QStringLiteral("当前无法进出禁林。"));
            return;
        }
        moved.currentLocation = destination;
        moved.currentState = "Free exploration";
    }
    auto next = result.next;
    const auto eventNarration = story.activateAvailableEvents(next, QRandomGenerator::global()->generate());
    if (forestEntry || forestExit) next.explorationScene = moved.currentLocation;
    if (firstTermStore_ && !firstTermStore_->save(session->characterId, next)) {
        emit feedbackProduced(QStringLiteral("学期进度保存失败，本次行动没有生效。"));
        return;
    }
    *firstTermState_ = std::move(next);
    if (forestEntry || forestExit) {
        *session = std::move(moved);
        emit playerLocationChanged(QString::fromStdString(session->currentLocation),
                                   QStringLiteral("Free exploration"));
        emit sceneHeaderChanged(forestEntry ? TR("loc.forbiddenforest") : TR("loc.courtyard"));
    }
    emit campusMessageProduced(QStringLiteral("Story"), QStringLiteral("旁白"),
        QString::fromStdString(result.narration + eventNarration));
    publishFirstTerm();
}

void CampusController::handleLibraryLedger(world::TermAction action)
{
    const auto* session = activeSession();
    const bool zh = arcane::ui::I18n::instance().language() == arcane::ui::I18n::Lang::Chinese;
    const auto say = [zh](const char* chinese, const char* english) { return QString::fromUtf8(zh ? chinese : english); };
    if (!session || !freeExplorationActive_ || !firstTermState_ || hasActiveStory()) {
        emit feedbackProduced(say("自主探索开放后，再去图书馆看看。", "Visit the library after free exploration opens."));
        return;
    }
    const auto profile = profileReader_ ? profileReader_->load(session->characterId, firstTermState_) : std::nullopt;
    const auto scene = storySceneForCampusLocation(QString::fromStdString(session->currentLocation));
    const bool known = profile && profile->knowsLevitation();
    using enum character::LedgerDecision;
    switch (character::checkLibraryLedger(*firstTermState_, scene, known, action)) {
    case NotHere: emit feedbackProduced(say("图书馆的借阅册不在这里。", "The ledger is in the library.")); return;
    case Busy: emit feedbackProduced(say("请先处理眼前的事件。", "Resolve the current event first.")); return;
    case AlreadyResolved: emit feedbackProduced(say("借阅册已经放回书架。", "The ledger is already back on the shelf.")); return;
    case NeedsLevitation:
        emit feedbackProduced(say("你还不能施展漂浮咒，可以请旁边的同学帮忙。", "You can't cast Levitation yet, but you can ask the student nearby for help."));
        return;
    case Allowed: break;
    }
    const auto next = character::resolveLibraryLedger(*firstTermState_, scene, known, action);
    if (!next || !firstTermStore_ || !firstTermStore_->save(session->characterId, *next)) {
        emit feedbackProduced(say("借阅册的经历保存失败，本次行动没有生效。", "The ledger encounter couldn't be saved. No action was recorded."));
        return;
    }
    *firstTermState_ = *next;
    const bool cast = next->libraryLedger == world::LibraryLedgerOutcome::Levitation;
    emit campusMessageProduced(QStringLiteral("Story"), say("旁白", "Narrator"), cast
        ? say("你用漂浮咒托住借阅册，缓缓把它送回架上。旁边的同学抬起头，松了一口气。随身册记下了这次实战。",
              "You steady the ledger with Levitation and lower it onto the shelf. The nearby student looks up in relief. Your journal records the field use.")
        : say("你提醒旁边的同学。对方伸手接住借阅册，你扶稳书脊，两人一起把它放回架上。随身册记下了这次合作。",
              "You alert the nearby student. They catch the ledger, you steady the spine, and together you put it back. Your journal records the moment."));
    publishFirstTerm(false);
}

bool CampusController::tryHandleInvestigationInput(const QString& text)
{
    if (!freeExplorationActive_ || !firstTermState_ || hasActiveStory()) return false;
    const auto action = world::CopperBirdInvestigation::command(*firstTermState_, text);
    if (action.isEmpty()) return false;
    handleInvestigationAction(action);
    return true;
}

void CampusController::handleInvestigationAction(const QString& id)
{
    const auto* session = activeSession();
    if (!session || !firstTermState_ || !freeExplorationActive_ || hasActiveStory()) return;
    const bool zh = arcane::ui::I18n::instance().language() == arcane::ui::I18n::Lang::Chinese;
    const auto title = zh ? QStringLiteral("铜鸟错签案") : QStringLiteral("The Copper Bird Case");
    const auto location = storySceneForCampusLocation(QString::fromStdString(session->currentLocation));
    const auto result = world::CopperBirdInvestigation::apply(*firstTermState_, location, id, zh);
    if (!result) {
        emit campusMessageProduced(QStringLiteral("System"), title,
            world::CopperBirdInvestigation::denial(*firstTermState_, location, id, zh));
        return;
    }
    if (result->next != firstTermState_->copperBird) {
        auto next = *firstTermState_;
        next.copperBird = result->next;
        if (!firstTermStore_ || !firstTermStore_->save(session->characterId, next)) {
            emit campusMessageProduced(QStringLiteral("System"), title,
                zh ? QStringLiteral("调查进度保存失败。请重试这一步。")
                   : QStringLiteral("The investigation could not be saved. Retry this step."));
            return;
        }
        firstTermState_ = std::move(next);
    }
    for (const auto& line : result->narration) emit campusMessageProduced(QStringLiteral("Story"), title, line);
    publishFirstTerm(false);
}

void CampusController::refreshSceneNpcs()
{
    QMap<QString, QString> present;
    QStringList replaced;
    const auto* session = activeSession();
    if (session && freeExplorationActive_ && firstTermState_ && !hasActiveStory()) {
        const auto& term = *firstTermState_;
        const auto scene = storySceneForCampusLocation(QString::fromStdString(session->currentLocation));
        const auto era = QString::fromStdString(term.eraId);
        const bool chinese = arcane::ui::I18n::instance().language() == arcane::ui::I18n::Lang::Chinese;
        for (const auto& profile : npcCatalog_.profiles()) {
            if (profile.era != era) continue;
            if (!profile.legacyMemberId.isEmpty()) replaced << profile.legacyMemberId;
            if (!term.accidentPending && !term.forestChoice && !term.critical
                && profile.isPresent(scene, term.phase))
                present.insert(profile.id, profile.name.forLanguage(chinese));
        }
    }
    emit sceneNpcsChanged(present, replaced);
}

bool CampusController::tryHandleNpcInput(const QString& text)
{
    const auto request = npcCatalog_.matchInput(text,
        firstTermState_ ? QString::fromStdString(firstTermState_->eraId) : QString{});
    if (!request) return false;
    handleNpcTalk(*request);
    return true;
}

void CampusController::handleNpcTalk(const open_world::npc::TalkRequest& request)
{
    const bool chinese = arcane::ui::I18n::instance().language() == arcane::ui::I18n::Lang::Chinese;
    const auto* session = activeSession();
    if (!session || !freeExplorationActive_ || !firstTermState_ || hasActiveStory()
        || firstTermState_->critical || firstTermState_->accidentPending || firstTermState_->forestChoice) {
        emit feedbackProduced(chinese ? QStringLiteral("请先处理当前剧情，再找同学交谈。")
                                      : QStringLiteral("Finish the current scene before looking for a classmate."));
        return;
    }
    const open_world::npc::TalkContext context{session->characterId, QString::fromStdString(firstTermState_->eraId),
        storySceneForCampusLocation(QString::fromStdString(session->currentLocation)), firstTermState_->phase, chinese};
    const auto result = npcInteraction_ ? npcInteraction_->talk(npcCatalog_, context, request)
                                       : open_world::npc::TalkResult{false, {}, chinese
                                           ? QStringLiteral("NPC 存档暂不可用。") : QStringLiteral("NPC storage is unavailable.")};
    if (result.spoken) emit campusMessageProduced(QStringLiteral("Location"), result.speaker, result.text);
    else emit feedbackProduced(result.text);
}

void CampusController::resumeSavedStory()
{
    auto* session = activeSession();
    if (!session) return;
    const auto state = storyProgressService_->loadState(session->characterId);
    if (!state) return;

    if (state->chapterId == "diagon_alley"
        || state->chapterId == "diagon_alley_shopping") {
        beginDiagonAlley(QString::fromStdString(state->sceneId), splitFlags(state->flags));
        return;
    }
    if (ensureStoryCampaign()
        && storyCampaignService_->contains(QString::fromStdString(state->chapterId))) {
        (void)beginCampaignChapter(QString::fromStdString(state->chapterId));
        return;
    }
    if (state->chapterId != "prologue") return;

    const auto wandRecord = storyProgressService_->loadWand(session->characterId);
    if (!wandRecord) return;
    const auto savedStage = prologueStageFromId(state->stage);
    if (savedStage == prologue::PrologueStage::DiagonAlleyOpen
        || savedStage == prologue::PrologueStage::Completed) {
        beginDiagonAlley(QStringLiteral("street"), {QStringLiteral("wand")});
        return;
    }

    session->currentLocation = "diagon_alley";
    session->currentState = "Shopping for school supplies";
    emit playerLocationChanged(QStringLiteral("diagon_alley"),
                               QStringLiteral("Shopping for school supplies"));
    if (const auto gold = storyProgressService_->currentGold(session->characterId))
        emit playerGoldChanged(*gold);
    prologueService_->resume(toWandConfig(*wandRecord), savedStage);
}

do_model::PlayerSessionDO* CampusController::activeSession()
{
    return sessionService_ ? sessionService_->activeSession() : nullptr;
}

void CampusController::publish(const vo::OperationResultVO& result)
{
    emit feedbackProduced(QString::fromStdString(result.message));
}

} // namespace arcane::application::controller
