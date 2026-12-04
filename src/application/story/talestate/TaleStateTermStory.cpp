#include "application/story/talestate/TaleStateTermStory.hpp"
#include "application/story/talestate/CopperBirdInvestigation.hpp"
#include "application/world_pack/EraWorldPack.hpp"

#include <storyforge/runtime/story_runtime.hpp>

#include <algorithm>
#include <cstdint>
#include <utility>
#include <variant>

namespace arcane::application::world {
namespace {

storyforge::StoryPackage forestPackage()
{
    using namespace storyforge;
    StoryPackage package;
    package.format = "story-package/v1";
    package.id = StoryId{"first-term-forest"};
    package.version = "1";
    package.entry = {ChapterId{"first_term"}, SceneId{"forbidden_forest"}, NodeId{"edge"}};
    StoryChapter chapter;
    chapter.id = package.entry.chapter;
    chapter.entry_scene = package.entry.scene;
    chapter.scenes.push_back({SceneId{"forbidden_forest"}, "禁林边缘", NodeId{"edge"},
                              {{NodeId{"edge"}, "树影中的脚步声忽近忽远。", {}, false}}});
    package.chapters.push_back(std::move(chapter));
    package.variables.push_back({VariableId{"health"}, std::int64_t{90}});
    package.variables.push_back({VariableId{"reputation"}, std::int64_t{0}});
    package.agent_actions.push_back({ChoiceId{"careful"}, "谨慎观察", {},
        {StoryEffect{ModifyVariableEffect{VariableId{"health"}, VariableOperation::add, std::int64_t{-12}}},
         StoryEffect{ModifyVariableEffect{VariableId{"reputation"}, VariableOperation::add, std::int64_t{2}}}}, {}});
    package.agent_actions.push_back({ChoiceId{"deep"}, "深入禁林", {},
        {StoryEffect{ModifyVariableEffect{VariableId{"health"}, VariableOperation::add, std::int64_t{-38}}},
         StoryEffect{ModifyVariableEffect{VariableId{"reputation"}, VariableOperation::add, std::int64_t{4}}}}, {}});
    return package;
}

TermOutcome reject(const FirstTermState& state, const std::string& reason)
{
    return {false, state, reason};
}

} // namespace

bool TaleStateTermStory::hasClassroomAccident(const FirstTermState& state) const
{
    return era_ && state.day == 5 && state.phase == 1;
}

TermOutcome TaleStateTermStory::resolveAccident(const FirstTermState& state, TermAction action) const
{
    auto next = state;
    const char* actionId = action == TermAction::AccidentCast ? "action.accident.cast"
        : action == TermAction::AccidentHelp ? "action.accident.help"
        : action == TermAction::AccidentIgnore ? "action.accident.ignore" : nullptr;
    if (!actionId || !era_) return reject(state, "请先处理眼前的课堂意外。");
    auto worldState = storyforge::make_initial_state(*era_);
    worldState.variables[storyforge::VariableId{"var.charms"}] = std::int64_t{state.subjects[0]};
    worldState.variables[storyforge::VariableId{"var.absent"}] = false;
    worldState.variables[storyforge::VariableId{"var.reputation"}] = std::int64_t{state.reputation};
    const auto applied = storyforge::execute_agent_requests(*era_, worldState,
        {{storyforge::AgentActionKind::authored, actionId, {}}});
    if (std::holds_alternative<storyforge::RuntimeError>(applied))
        return reject(state, "你的魔咒水平还不足以稳稳托住铜鸟；可以向教授求助，或先退开。");
    next.reputation = std::clamp(static_cast<int>(std::get<std::int64_t>(
        worldState.variables.at(storyforge::VariableId{"var.reputation"}))), -100, 100);
    next.accidentPending = false;
    next.accidentOutcome = action == TermAction::AccidentCast ? "cast"
        : action == TermAction::AccidentHelp ? "help" : "ignore";
    const std::string npc = era_->agent_npcs.empty() ? "一位同学"
        : era_->agent_npcs.front().name;
    return {true, next, next.accidentOutcome == "cast"
        ? "你念出漂浮咒，铜鸟在撞上玻璃前停住。" + npc + "长出一口气，记住了你的出手。"
        : next.accidentOutcome == "help"
            ? "你提醒教授，并拉开身旁同学。铜鸟被控制住，" + npc + "向你点头致谢。"
            : "你退到安全位置。教授处理了失控的铜鸟，" + npc + "看了你一眼，没有说话。"};
}

std::optional<TermOutcome> TaleStateTermStory::resolveForest(const FirstTermState& state, TermAction action) const
{
    auto next = state;
    static const auto package = forestPackage();
    auto forestState = storyforge::make_initial_state(package);
    forestState.variables[storyforge::VariableId{"health"}] = std::int64_t{state.health};
    forestState.variables[storyforge::VariableId{"reputation"}] = std::int64_t{state.reputation};
    const auto result = storyforge::execute_agent_requests(package, forestState,
        {{storyforge::AgentActionKind::authored,
          action == TermAction::ForestDeep ? "deep" : "careful", {}}});
    if (const auto* error = std::get_if<storyforge::RuntimeError>(&result))
        return reject(state, error->message.c_str());
    next.health = std::max(0, static_cast<int>(std::get<std::int64_t>(forestState.variables.at(storyforge::VariableId{"health"}))));
    next.reputation = std::clamp(static_cast<int>(std::get<std::int64_t>(forestState.variables.at(storyforge::VariableId{"reputation"}))), -100, 100);
    return TermOutcome{true, next, {}};
}

std::string TaleStateTermStory::explore(FirstTermState& next, const std::string& location) const
{
    const auto state = next;
    std::string exploration;
    if (era_ && state.day <= 7 && location == "library" && !state.clueFound) {
        auto worldState = storyforge::make_initial_state(*era_);
        worldState.position.scene = storyforge::SceneId{"scene.library"};
        if (!std::holds_alternative<storyforge::RuntimeError>(storyforge::execute_agent_requests(
                *era_, worldState, {{storyforge::AgentActionKind::authored,
                    "action.clue.find", {}}}))) {
            next.clueFound = true;
            const std::string clue = era_->agent_objects.empty()
                ? "旧借阅记录" : era_->agent_objects.front().name;
            exploration = "你在旧书堆里找到“" + clue + "”，上面留着与失控铜鸟有关的借阅线索。";
        }
    }
    if (era_ && state.day <= 7 && location == "great_hall"
        && !state.accidentOutcome.empty()
        && (!state.followupSeen || (state.clueFound && !state.clueShared))) {
        auto worldState = storyforge::make_initial_state(*era_);
        worldState.position.scene = storyforge::SceneId{"scene.hall"};
        worldState.completed_events.insert(storyforge::EventId{"event.accident.resolved"});
        if (!std::holds_alternative<storyforge::RuntimeError>(storyforge::execute_agent_requests(
                *era_, worldState, {{storyforge::AgentActionKind::authored,
                    "action.followup", {}}}))) {
            next.followupSeen = true;
            if (state.clueFound) next.clueShared = true;
            const std::string npc = era_->agent_npcs.empty() ? "一位同学"
                : era_->agent_npcs.front().name;
            exploration = state.followupSeen && state.clueFound
                ? npc + "接过你后来找到的借阅线索，仔细核对了铜鸟的编号。你们决定继续追查。"
                : npc + (state.accidentOutcome == "cast" ? "说：“那天多亏你托住了铜鸟。”"
                : state.accidentOutcome == "help" ? "说：“你先顾着大家，我记得。”"
                : state.accidentOutcome == "missed" ? "说：“你缺席那天，教室里险些出了事。”"
                : "说：“那天你先退开了。我想知道你后来有没有查过原因。”");
            if (!state.followupSeen && state.clueFound)
                exploration += "你拿出图书馆的借阅线索，对方立刻认真起来。";
        }
    }
    return exploration;
}

std::string TaleStateTermStory::onNewDay(const FirstTermState& state) const
{
    if (state.day <= 7) {
        switch (state.day) {
        case 2: return "\n【周二清晨】楼梯口贴出了新的课表。有人边走边背咒语，礼堂里仍留着早餐的香气。";
        case 3: return "\n【周三清晨】魔咒课的练习越来越细。教授提醒大家，稳定比响亮的咒语更重要。";
        case 4: return "\n【周四清晨】图书馆的旧借阅册被人重新放回桌上，一张写着铜鸟编号的纸条露出一角。";
        case 5: return "\n【周五清晨】魔咒教室的窗边摆着一只练习用铜鸟。它的翅膀偶尔闪出不自然的蓝光。";
        case 6: return state.accidentOutcome == "missed"
            ? "\n【周六清晨】昨天的课堂意外传遍了礼堂。有人问起你为何没有到场。"
            : "\n【周六清晨】昨天的课堂意外传遍了礼堂。同学们谈起了你当时的举动。";
        case 7: return state.clueFound
            ? "\n【周日清晨】那条借阅线索仍夹在你的笔记里。下一次见到当事人，你有了可以追问的事。"
            : "\n【周日清晨】铜鸟失控的原因仍无人说清。图书馆的旧借阅册也许还留着答案。";
        default: break;
        }
    }
    if ((state.day - 1) % 7 != 0) return {};
    switch ((state.day - 1) / 7 + 1) {
    case 2: return "\n【第二周】课程渐渐加快，同学们在图书馆组织了小小的复习会。";
    case 3: return "\n【第三周】温室里的植物长势异常，草药课后仍有人留下观察。";
    case 4: return "\n【第四周】禁林边缘有了新的脚印。教授提醒你，任何冒险都要考虑身体状况。";
    case 5: return "\n【第五周】学期阶段考核临近，你的出勤、声望和各科积累开始显出差别。";
    default: return {};
    }
}

std::string TaleStateTermStory::activateAvailableEvents(FirstTermState& next, std::uint32_t entropy) const
{
    if (next.day < 8 || !CopperBirdInvestigation::draw(next, entropy)) return {};
    return EraWorldPack::investigationText(next.eraId, next.copperBird.edition,
        QStringLiteral("\n图书馆开始核对上周的器材借阅记录。{{witness}}在大礼堂提起那只铜鸟，怀疑送进教室的器材和登记上的不同。"),
        true).toStdString();
}

} // namespace arcane::application::world
