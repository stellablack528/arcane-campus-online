#pragma once

#include "application/vo/CampusVO.hpp"
#include "application/character/CharacterProfile.hpp"

#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <vector>

class CampusTimeWidget;
class CharacterStatusWidget;
class CharacterProfileWidget;
class ChatEventWidget;
class CourseScheduleWidget;
class HouseRankingWidget;
class InventoryWidget;
class LocationPanel;
class QComboBox;
class QAction;
class QFrame;
class QLabel;
class QTabWidget;
class QToolButton;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

public slots:
    void setPlayerIdentity(const QString &studentName, const QString &houseName);
    void setWorldEra(const QString &eraId);
    void setCharacterProfile(const std::optional<arcane::application::character::Profile>& profile);
    void setSceneNpcs(const QMap<QString, QString>& present, const QStringList& replacedLegacyIds);
    void appendCampusMessage(const QString &channel, const QString &speaker, const QString &text);
    void updatePlayerLocation(const QString &location, const QString &state);
    void updatePlayerGold(std::uint64_t gold);
    void showFeedback(const QString &text);
    // 触发左栏"当前地点"刷新 + 此地角色列表更新。
    void updateCurrentLocationPanel(const QString &location);
    void displayMaraudersMap(const QString &spellQuote,
                             std::uint32_t onlineCount,
                             const std::vector<arcane::application::vo::MapPlayerVO> &players);
    void refreshInventory(const std::vector<arcane::application::vo::InventoryItemVO> &items);
    void setMaraudersMapAvailable(bool available);
    void onHousePointsChanged(const QString &house, int delta, const QString &reason);
    // 富文本广播通道：body 原样插入聊天面板（学院色日志/剧情回馈）。
    void appendRichCampusMessage(const QString &channel, const QString &speaker, const QString &htmlBody);
    // 开局剧情驱动：场景 Header / 输入提示 / 选项按钮。
    void setSceneHeader(const QString &title);
    void setInputHint(const QString &hint);
    void presentChoices(const QStringList &labels);
    void updateTermProgress(const QString &schedule, int week, int weekday,
                            int health, int reputation, const QVector<int> &subjects,
                            int morningSubject, int afternoonSubject);

signals:
    void sendChatRequested(const QString &channel, const QString &text);
    void moveToLocationRequested(const QString &locationId);
    void joinClassRequested(const QString &courseId);
    void itemUseRequested(const QString &itemId);
    void itemInspectRequested(const QString &itemId);
    void itemGiftRequested(const QString &itemId, const QString &npcId);
    void courseDetailsRequested(const QString &courseId);
    void professorInfoRequested(const QString &professorId);
    void studyRequested(const QString &locationId);
    void restRequested(const QString &locationId);
    void activityJoinRequested(const QString &activityId);
    void memberSelected(const QString &memberId);
    void privateChatRequested(const QString &memberId);
    void profileRequested(const QString &memberId);
    void useMaraudersMapRequested(std::uint64_t roomId);
    void refreshInventoryRequested();
    void importNpcPackRequested();
    void timePeriodChanged(int period);
    void nightPatrolRequested(const QString &targetId);
    // 剧情模块：做出选择 / 查询风评。
    void storyChoiceRequested(const QString &choiceId);
    void reputationQueryRequested();
    // 开局剧情选项点击。
    void prologueChoiceSelected(int index);

private:
    void buildMenu();
    void buildUi();
    void connectWidgetSignals();
    void retranslateUi();
    void setLeftDrawerVisible(bool visible);
    void setRightDrawerVisible(bool visible);
    void updateDrawerControls();

    ChatEventWidget *m_chatEvents = nullptr;
    CharacterStatusWidget *m_characterStatus = nullptr;
    CharacterProfileWidget *m_characterProfile = nullptr;
    InventoryWidget *m_inventory = nullptr;
    CourseScheduleWidget *m_courses = nullptr;
    CampusTimeWidget *m_campusTime = nullptr;
    HouseRankingWidget *m_houseRanking = nullptr;
    LocationPanel *m_locationPanel = nullptr;
    QComboBox *m_languageCombo = nullptr;
    QFrame *m_leftDrawer = nullptr;
    QFrame *m_rightDrawer = nullptr;
    QLabel *m_worldTitleLabel = nullptr;
    QLabel *m_worldSubtitleLabel = nullptr;
    QLabel *m_leftDrawerTitle = nullptr;
    QLabel *m_rightDrawerTitle = nullptr;
    QTabWidget *m_rightTabs = nullptr;
    QToolButton *m_leftDrawerButton = nullptr;
    QToolButton *m_rightDrawerButton = nullptr;
    QAction *m_mapAction = nullptr;
    QVector<QAction*> m_legacyStoryActions;
    bool m_mapAvailable = false;
};
