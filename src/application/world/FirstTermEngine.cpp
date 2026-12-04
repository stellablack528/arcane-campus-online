#include "application/world/FirstTermEngine.hpp"

#include <algorithm>

namespace arcane::application::world {
namespace {

std::string advance(FirstTermState& state, const TermStory* story)
{
    if (++state.phase < 7) return {};
    state.phase = 0;
    if (++state.day > 35) {
        state.complete = true;
        return {};
    }
    if (story) return story->onNewDay(state);
    if (state.day == 8) return "\n【第二周】新一周开始了。";
    return {};
}

TermOutcome reject(const FirstTermState& state, const char* reason)
{
    return {false, state, reason};
}

} // namespace

int FirstTermEngine::week(const FirstTermState& state) noexcept { return std::min(5, (state.day - 1) / 7 + 1); }
int FirstTermEngine::weekday(const FirstTermState& state) noexcept { return (state.day - 1) % 7; }

int FirstTermEngine::subjectFor(const FirstTermState& state) noexcept
{
    if (weekday(state) >= 5 || (state.phase != 1 && state.phase != 3)) return -1;
    return ((state.day - 1) * 2 + (state.phase == 3 ? 1 : 0)) % 4;
}

const char* FirstTermEngine::subjectName(int subject) noexcept
{
    static constexpr std::array names{"魔咒学", "变形术", "草药学", "黑魔法防御术"};
    return subject >= 0 && subject < 4 ? names[subject] : "";
}

const char* FirstTermEngine::classroomFor(int subject) noexcept
{
    static constexpr std::array rooms{"charms_classroom", "transfiguration_classroom",
                                      "greenhouse_three", "defense_classroom"};
    return subject >= 0 && subject < 4 ? rooms[subject] : "";
}

const char* FirstTermEngine::phaseName(const FirstTermState& state) noexcept
{
    static constexpr std::array names{"早餐 07:30", "上午 09:00", "午餐 12:30",
                                      "下午 14:00", "晚餐 18:00", "自由活动 19:00", "夜间 22:00"};
    return state.complete ? "五周结束" : names[std::clamp(state.phase, 0, 6)];
}

TermOutcome FirstTermEngine::apply(const FirstTermState& state, TermAction action,
                                    const std::string& locationId,
                                    const TermStory* story)
{
    if (state.complete) return reject(state, "第一学期前五周已经结束。");
    FirstTermState next = state;
    if (state.accidentPending)
        return story ? story->resolveAccident(state, action) : reject(state, "请先处理眼前的课堂意外。");
    if (state.critical) {
        if (action != TermAction::Recover) return reject(state, "你已重伤，先接受校医救治。");
        next.critical = false;
        next.health = 35;
        next.reputation = std::max(-100, next.reputation - 4);
        next.forestChoice = false;
        next.phase = 6;
        return {true, next, "校医将你从危险边缘救回。你失去了一些声望，今晚只能休息。"};
    }
    if (state.forestChoice) {
        if (action == TermAction::ForestRetreat) {
            next.forestChoice = false;
            const auto beat = advance(next, story);
            return {true, next, "你听见枝叶间不明生物的动静，选择原路退回庭院。" + beat};
        }
        if (action != TermAction::ForestCareful && action != TermAction::ForestDeep)
            return reject(state, "先决定如何处理禁林里的危险。");
        const auto resolved = story ? story->resolveForest(state, action) : std::nullopt;
        if (!resolved) return reject(state, "禁林剧情目前不可用。");
        if (!resolved->accepted) return *resolved;
        next = resolved->next;
        next.forestChoice = false;
        if (next.health == 0) {
            next.critical = true;
            return {true, next, "禁林深处的袭击让你失去意识，幸好巡夜教授及时发现了你。生命垂危，必须接受校医救治。"};
        }
        const auto beat = advance(next, story);
        return {true, next, action == TermAction::ForestDeep
            ? "你冒险深入禁林，带回一段罕见的见闻，也带着明显的伤。" + beat
            : "你保持距离观察，记下一点线索，但还是被荆棘划伤。" + beat};
    }

    if (action == TermAction::EnterForest) {
        if (state.phase != 5 || locationId != "courtyard")
            return reject(state, "只有自由活动时从庭院才能接近禁林。");
        next.forestChoice = true;
        return {true, next, "禁林边缘传来低沉的声响。越往里走，受伤甚至丧命的风险越高；你可以谨慎观察、深入，或立即撤离。"};
    }
    if (action == TermAction::Skip) {
        if (state.phase == 0 || state.phase == 2 || state.phase == 4)
            next.health = std::max(0, next.health - 12);
        else if (subjectFor(state) >= 0) {
            ++next.missed;
            next.reputation = std::max(-100, next.reputation - 3);
            if (story && story->hasClassroomAccident(state)) next.accidentOutcome = "missed";
        } else if (state.phase == 6) next.health = std::max(0, next.health - 5);
        if (next.health == 0) {
            next.critical = true;
            return {true, next, "长期缺餐或熬夜使你晕倒。校医赶来救治，必须先接受治疗。"};
        }
        const auto beat = advance(next, story);
        return {true, next, std::string("这段时间过去了。缺席课程、错过饭点或熬夜都会留下影响。")
            + (next.accidentOutcome == "missed" && state.accidentOutcome.empty()
                ? "你错过的魔咒课上，练习用的铜鸟突然失控了。" : "") + beat};
    }
    if (state.phase == 0 || state.phase == 2 || state.phase == 4) {
        if (action != TermAction::Eat || locationId != "great_hall")
            return reject(state, "现在是饭点，请先到大礼堂用餐。");
        next.health = std::min(100, next.health + 8);
        ++next.meals;
        const auto beat = advance(next, story);
        return {true, next, "你按时在礼堂吃了一餐，精神恢复了一些。" + beat};
    }
    const int subject = subjectFor(state);
    if (subject >= 0) {
        if (action != TermAction::Attend || locationId != classroomFor(subject))
            return reject(state, "这节课已经开始，请前往对应教室上课。");
        next.subjects[subject] = std::min(100, next.subjects[subject] + 5);
        next.reputation = std::min(100, next.reputation + 1);
        ++next.attended;
        const auto beat = advance(next, story);
        if (story && story->hasClassroomAccident(state)) {
            next.accidentPending = true;
            return {true, next, std::string("你按时完成了") + subjectName(subject)
                + "课程。忽然，练习用的铜鸟冲向窗边，翅膀迸出蓝色火花！"};
        }
        return {true, next, std::string("你按时完成了") + subjectName(subject) + "课程，老师记住了你的认真。" + beat};
    }
    if (state.phase == 6) {
        if (action != TermAction::Rest) return reject(state, "夜深了，回宿舍休息或选择跳过这一晚。");
        next.health = std::min(100, next.health + 5);
        const auto beat = advance(next, story);
        return {true, next, "你睡了一夜，身体和思绪都轻松了些。" + beat};
    }
    if (action != TermAction::Explore) return reject(state, "现在可以自由探索，也可以跳过这段时间。");
    std::string exploration;
    if (locationId == "great_hall")
        exploration = "你在礼堂听同学分享传闻，又讲出了自己的见闻；有人开始记住你的名字。";
    else if (locationId == "library")
        exploration = week(state) == 2
            ? "你参加第二周的图书馆复习会，帮同学找回一本遗失的课本。"
            : "你在图书馆帮同学查到一条线索，几个人认真听完了你的解释。";
    else if (locationId == "courtyard")
        exploration = week(state) == 4
            ? "你在庭院查看禁林外的新脚印，也提醒同学别独自越过边界。"
            : "你在庭院和同学练习咒语，周围的人注意到了你的进步。";
    else if (locationId == "hogsmeade")
        exploration = "你在霍格莫德的街道上听人谈起校园近况，带回了有用的消息。";
    else
        exploration = "你观察了这处场景，暂时没有发现会改变别人看法的新线索。";
    if (story) {
        auto sceneEvent = story->explore(next, locationId);
        if (!sceneEvent.empty()) exploration = sceneEvent;
    }
    if (locationId == "great_hall" || locationId == "library"
        || locationId == "courtyard" || locationId == "hogsmeade")
        next.reputation = std::min(100, next.reputation + 1);
    const auto beat = advance(next, story);
    return {true, next, exploration + beat};
}

} // namespace arcane::application::world
