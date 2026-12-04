#pragma once

#include "application/service/CampusService.hpp"
#include "application/service/ChatService.hpp"
#include "application/service/InventoryService.hpp"
#include "application/service/MapService.hpp"
#include "application/service/SessionService.hpp"
#include "application/service/SocialService.hpp"
#include "application/narrative/NarrativeService.hpp"
#include "application/prologue/PrologueService.hpp"
#include "application/service/StoryProgressService.hpp"
#include "application/story/StoryRuntimeService.hpp"
#include "application/story/campaign/StoryCampaignService.hpp"
#include "application/story/persistence/StoryPersistenceService.hpp"
#include "application/world/WorldClock.hpp"
#include "application/world/WorldEvent.hpp"
#include "application/world/FirstTermEngine.hpp"
#include "application/world/FirstTermStore.hpp"
#include "application/world_pack/EraWorldPack.hpp"
#include "application/character/CharacterProfile.hpp"
#include "application/open_world/npc/NpcInteraction.hpp"
#include "application/open_world/npc/CustomNpcStore.hpp"

#include <QMap>
#include <QObject>
#include <QString>
#include <QVector>
#include <optional>
#include <variant>

namespace arcane::core {
class DeepSeekClient;
}

namespace arcane::database {
class DBConnection;
}

namespace arcane::application::controller {

class CampusController final : public QObject {
    Q_OBJECT

public:
    explicit CampusController(QObject* parent = nullptr);
    ~CampusController() override;

    // Inject the database-backed DAOs. Safe to call with nullptr to run in demo mode.
    void configureSessionService(std::shared_ptr<arcane::database::UserDAO> userDao,
                                 std::shared_ptr<arcane::database::CharacterDAO> characterDao,
                                 std::shared_ptr<arcane::database::InventoryDAO> inventoryDao);
    void configureChatService(std::shared_ptr<arcane::database::MessageDAO> messageDao);
    void configureInventoryService(std::shared_ptr<arcane::database::InventoryDAO> inventoryDao);
    void configureMapService(std::shared_ptr<arcane::database::InventoryDAO> inventoryDao,
                             std::shared_ptr<arcane::database::LocationDAO> locationDao);
    void configureCampusService(std::shared_ptr<arcane::database::RoomDAO> roomDao,
                                std::shared_ptr<arcane::database::NPCDAO> npcDao);
    void configureSocialService(std::shared_ptr<arcane::database::FriendDAO> friendDao,
                                std::shared_ptr<arcane::database::CharacterDAO> characterDao);
    void configureStoryProgressService(std::shared_ptr<arcane::database::StoryDAO> storyDao,
                                       std::shared_ptr<arcane::database::CharacterDAO> characterDao);
    void configureStoryPersistence(std::shared_ptr<arcane::database::DBConnection> connection);
    void configureCustomNpcStorage(const QString& saveFolder);
    [[nodiscard]] bool importCustomNpcPack(const QByteArray& json, QString& error);
    // Starts a generic chapter from a consistent database snapshot when live
    // storage is configured. Diagon Alley uses this runtime in production.
    [[nodiscard]] bool startStoryChapter(story::ChapterDefinition chapter);
    [[nodiscard]] bool hasActiveStory() const noexcept;
    [[nodiscard]] bool tryHandleNpcInput(const QString& text);
    [[nodiscard]] bool tryHandleInvestigationInput(const QString& text);
    // 入学注册：从 EnrollmentDialog 获取请求后直接调用（非信号槽驱动）。
    void handleEnrollment(const dto::EnrollmentRequestDTO& request);

public slots:
    void handleLogin(const QString& studentName, const QString& house);
    void handleChat(const QString& channel, const QString& text);
    void handleMove(const QString& locationId);
    void handleCourseJoin(const QString& courseId);
    void handleCourseDetails(const QString& courseId);
    void handleProfessorInfo(const QString& professorId);
    void handleItemUse(const QString& itemId);
    void handleItemInspect(const QString& itemId);
    void handleItemGift(const QString& itemId, const QString& npcId);
    void handleStudy(const QString& locationId);
    void handleRest(const QString& locationId);
    void handleActivity(const QString& activityId);
    void handleMemberSelected(const QString& memberId);
    void handlePrivateChat(const QString& memberId);
    void handleProfile(const QString& memberId);
    void handleUseMaraudersMap(std::uint64_t roomId);
    void handleRefreshInventory();
    void onAiReplyReceived(const QString& channel, const QString& speaker, const QString& text);
    void onAiErrorOccurred(const QString& message);
    void onTimePeriodChanged(int period);
    // 夜游入口：targetId 为空表示独自夜游，非空表示邀请 NPC 或玩家朋友。
    void handleStartNightPatrol(const QString& targetId);
    // 学院积分手动增减槽（供 UI/剧情模块调用）。
    void slotAddHousePoints(const QString& house, int points);
    void slotDeductHousePoints(const QString& house, int points);
    // 剧情模块入口：做出选择 / 查询风评。
    void handleMakeChoice(const QString& choiceId);
    void handleQueryReputation();
    // 开局剧情：处理当前叙事选项。
    void handlePrologueChoice(int index);
    void handleTermAction(world::TermAction action);

signals:
    void loginAccepted(const QString& studentName, const QString& house);
    void campusMessageProduced(const QString& channel, const QString& speaker, const QString& text);
    // 富文本广播：body 原样插入 ChatEventWidget（学院色日志、剧情回馈等可信内容）。
    void richCampusMessageProduced(const QString& channel, const QString& speaker, const QString& htmlBody);
    // 开局剧情驱动：场景 Header / 输入提示 / 选项按钮。
    void sceneHeaderChanged(const QString& title);
    void inputHintChanged(const QString& hint);
    void choicesPresented(const QStringList& labels);
    void playerLocationChanged(const QString& location, const QString& state);
    void playerGoldChanged(std::uint64_t gold);
    void feedbackProduced(const QString& text);
    void maraudersMapRevealed(const QString& spellQuote,
                              std::uint32_t onlineCount,
                              const std::vector<arcane::application::vo::MapPlayerVO>& players);
    void inventoryRefreshed(const std::vector<arcane::application::vo::InventoryItemVO>& items);
    // 学院积分变化（delta 正=加分，负=扣分）。
    void housePointsChanged(const QString& house, int delta, const QString& reason);
    void termProgressChanged(const QString& schedule, int week, int weekday,
                             int health, int reputation, const QVector<int>& subjects,
                             int morningSubject, int afternoonSubject);
    void worldEraChanged(const QString& eraId);
    void onlineSceneChanged(const QString& sceneId);
    void characterProfileChanged(const std::optional<character::Profile>& profile);
    void sceneNpcsChanged(const QMap<QString, QString>& present, const QStringList& replacedLegacyIds);

private:
    [[nodiscard]] do_model::PlayerSessionDO* activeSession();
    void publish(const vo::OperationResultVO& result);
    // 统一的学院积分变化出口：emit housePointsChanged 信号。
    void applyHousePointsChange(const std::string& house, int delta, const std::string& reason);
    void beginDiagonAlley(const QString& sceneId = QStringLiteral("street"),
                          const QStringList& flags = {});
    [[nodiscard]] bool ensureStoryCampaign();
    [[nodiscard]] bool beginCampaignChapter(const QString& chapterId);
    void enterFreeExplorationMode(bool announce);
    void resumeSavedStory();
    void ensureFirstTerm();
    void publishFirstTerm(bool announce = true);
    void refreshSceneNpcs();
    void restoreCustomNpcPack();
    void handleNpcTalk(const open_world::npc::TalkRequest& request);
    std::optional<character::Profile> refreshCharacterProfile();
    void handleLibraryLedger(world::TermAction action);
    void handleInvestigationAction(const QString& id);

    std::unique_ptr<service::SessionService> sessionService_;
    std::unique_ptr<service::CampusService> campusService_;
    std::unique_ptr<service::ChatService> chatService_;
    std::unique_ptr<service::InventoryService> inventoryService_;
    std::unique_ptr<service::SocialService> socialService_;
    std::unique_ptr<service::MapService> mapService_;
    std::unique_ptr<service::NarrativeService> narrativeService_;
    std::unique_ptr<prologue::PrologueService> prologueService_;
    std::unique_ptr<story::campaign::StoryCampaignService> storyCampaignService_;
    std::unique_ptr<story::StoryRuntimeService> storyRuntimeService_;
    std::unique_ptr<story::persistence::StoryPersistenceService> storyPersistenceService_;
    std::unique_ptr<service::StoryProgressService> storyProgressService_;
    std::unique_ptr<core::DeepSeekClient> deepSeekClient_;
    std::unique_ptr<world::FirstTermStore> firstTermStore_;
    std::unique_ptr<character::ProfileReader> profileReader_;
    std::optional<world::FirstTermState> firstTermState_;
    std::shared_ptr<const storyforge::StoryPackage> eraPackage_;
    open_world::npc::Catalog npcCatalog_;
    open_world::npc::Catalog builtInNpcCatalog_;
    std::unique_ptr<open_world::npc::Interaction> npcInteraction_;
    std::unique_ptr<open_world::npc::CustomNpcStore> customNpcStore_;
    QVector<std::variant<world::TermAction, QString>> termChoices_;
    bool freeExplorationActive_ = false;
    QString rememberedEncounterOutcome_;
};

} // namespace arcane::application::controller
