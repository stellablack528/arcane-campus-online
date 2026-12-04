#include "application/story/talestate/CopperBirdInvestigation.hpp"

#include "application/world_pack/EraWorldPack.hpp"

#include <storyforge/io/story_loader.hpp>
#include <storyforge/runtime/story_runtime.hpp>

#include <QFile>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace arcane::application::world {
namespace {

constexpr auto root = ":/story/investigations/";

struct CasePack {
    std::optional<storyforge::StoryPackage> rules;
    QJsonArray actions;
    QJsonObject narration;
};

const CasePack& pack()
{
    static const auto loaded = [] {
        QFile rulesFile(QString::fromLatin1(root) + QStringLiteral("copper_bird.json"));
        QFile textFile(QString::fromLatin1(root) + QStringLiteral("copper_bird_text.json"));
        if (!rulesFile.open(QIODevice::ReadOnly) || !textFile.open(QIODevice::ReadOnly)) return CasePack{};
        auto rules = storyforge::load_story_package_text(rulesFile.readAll().toStdString());
        const auto copy = QJsonDocument::fromJson(textFile.readAll()).object();
        if (!rules.report.valid()) {
            for (const auto& issue : rules.report.issues)
                qWarning().noquote() << "Copper Bird Case:" << QString::fromStdString(issue.path)
                                     << QString::fromStdString(issue.message);
        }
        return CasePack{std::move(rules.package), copy.value("actions").toArray(), copy.value("narration").toObject()};
    }();
    return loaded;
}

QString local(bool chinese, const char* zh, const char* en)
{
    return QString::fromUtf8(chinese ? zh : en);
}

QString sceneFor(const FirstTermState& state, const QString& location)
{
    for (const auto& role : {QStringLiteral("library"), QStringLiteral("charms"), QStringLiteral("hall")})
        if (!location.isEmpty() && EraWorldPack::investigationLocation(state.eraId, role) == location)
            return role;
    return {};
}

QString bind(const FirstTermState& state, QString text, bool chinese)
{
    return EraWorldPack::investigationText(state.eraId,
        state.copperBird.edition.empty() ? "classic" : state.copperBird.edition, std::move(text), chinese);
}

QString localized(const FirstTermState& state, bool chinese, const char* zh, const char* en)
{
    return bind(state, local(chinese, zh, en), chinese);
}

storyforge::StoryState project(const storyforge::StoryPackage& rules, const FirstTermState& state,
                               const QString& scene)
{
    using namespace storyforge;
    auto story = make_initial_state(rules);
    story.position.scene = SceneId{"scene." + scene.toStdString()};
    story.variables[VariableId{"var.class"}] = state.accidentOutcome;
    story.variables[VariableId{"var.day"}] = std::int64_t{state.day};
    story.variables[VariableId{"var.charms"}] = std::int64_t{state.subjects[0]};
    story.variables[VariableId{"var.has-slip"}] = state.clueFound || state.libraryLedger != LibraryLedgerOutcome::Unresolved;
    const auto& p = state.copperBird;
    if (p.registry) story.completed_events.insert(EventId{"event.registry"});
    if (p.witness) story.completed_events.insert(EventId{"event.witness"});
    if (p.compared) story.completed_events.insert(EventId{"event.compared"});
    if (p.ending == CopperBirdEnding::PublicCorrection) story.completed_events.insert(EventId{"event.public"});
    if (p.ending == CopperBirdEnding::PrivateReport) story.completed_events.insert(EventId{"event.private"});
    if (p.witnessFollowup) story.completed_events.insert(EventId{"event.followup"});
    return story;
}

CopperBirdProgress readProgress(const storyforge::StoryState& state, const std::string& edition)
{
    const auto has = [&](const char* id) { return state.completed_events.contains(storyforge::EventId{id}); };
    return {has("event.registry"), has("event.witness"), has("event.compared"),
        has("event.public") ? CopperBirdEnding::PublicCorrection :
            has("event.private") ? CopperBirdEnding::PrivateReport : CopperBirdEnding::Open,
        has("event.followup"), edition};
}

const storyforge::AgentAction* available(const storyforge::StoryPackage& rules,
                                          const storyforge::StoryState& state, const QString& key)
{
    const auto prefix = "action." + key.toStdString();
    const auto found = std::ranges::find_if(rules.agent_actions, [&](const auto& action) {
        const auto& id = action.id.value();
        return (id == prefix || id.starts_with(prefix + "."))
            && std::ranges::all_of(action.conditions, [&](const auto& condition) {
                return storyforge::evaluate_condition(condition, state);
            });
    });
    return found == rules.agent_actions.end() ? nullptr : &*found;
}

QString normalized(QString input)
{
    input = input.simplified().toCaseFolded();
    while (!input.isEmpty() && QStringLiteral("。！？.!?").contains(input.back())) input.chop(1);
    return input.trimmed();
}

} // namespace

bool CopperBirdInvestigation::isOpen(const FirstTermState& state)
{
    return !state.copperBird.edition.empty() && state.day >= 8 && !state.accidentPending
        && !state.critical && !state.forestChoice;
}

bool CopperBirdInvestigation::draw(FirstTermState& state, std::uint32_t entropy)
{
    if (!state.copperBird.edition.empty() || !pack().rules) return false;
    auto story = project(*pack().rules, state, QStringLiteral("library"));
    QStringList eligible;
    for (const auto& edition : EraWorldPack::investigationEditions(state.eraId)) {
        if (available(*pack().rules, story, QStringLiteral("activate.") + edition))
            eligible.push_back(edition);
    }
    if (eligible.isEmpty()) return false;
    const auto edition = eligible.at(entropy % static_cast<std::uint32_t>(eligible.size()));
    const auto* action = available(*pack().rules, story, QStringLiteral("activate.") + edition);
    if (!action || !std::holds_alternative<storyforge::StoryDelta>(
            storyforge::execute_agent_actions(*pack().rules, story, {action->id}))) return false;
    state.copperBird.edition = edition.toStdString();
    return true;
}

QList<CopperBirdChoice> CopperBirdInvestigation::choices(const FirstTermState& state,
                                                       const QString& location, bool chinese)
{
    QList<CopperBirdChoice> result;
    const auto& data = pack();
    if (!isOpen(state) || !data.rules) return result;
    const auto scene = sceneFor(state, location);
    const auto story = project(*data.rules, state, scene);
    for (const auto& value : data.actions) {
        const auto action = value.toObject();
        const auto id = action.value("key").toString();
        if (action.value("scene").toString() == scene && available(*data.rules, story, id))
            result.push_back({id, bind(state, action.value(chinese ? "zh" : "en").toString(), chinese)});
    }
    return result;
}

QString CopperBirdInvestigation::command(const FirstTermState& state, const QString& input)
{
    const auto text = normalized(input);
    for (const auto& value : pack().actions) {
        const auto action = value.toObject();
        const auto id = action.value("key").toString();
        if (text == normalized(bind(state, action.value("zh").toString(), true))
            || text == normalized(bind(state, action.value("en").toString(), false))
            || text == QStringLiteral("/case ") + id) return id;
        for (const auto& alias : action.value("aliases").toArray())
            if (text == normalized(bind(state, alias.toString(), true))
                || text == normalized(bind(state, alias.toString(), false))) return id;
    }
    return {};
}

std::optional<CopperBirdResult> CopperBirdInvestigation::apply(const FirstTermState& state,
    const QString& location, const QString& id, bool chinese)
{
    const auto& data = pack();
    if (!isOpen(state) || !data.rules || id.isEmpty()) return std::nullopt;
    auto story = project(*data.rules, state, sceneFor(state, location));
    const auto* action = available(*data.rules, story, id);
    if (!action) return std::nullopt;
    const auto result = storyforge::execute_agent_actions(*data.rules, story, {action->id});
    const auto* delta = std::get_if<storyforge::StoryDelta>(&result);
    if (!delta) return std::nullopt;
    QStringList lines;
    for (const auto& event : delta->events) {
        if (event.type != "narrative") continue;
        const auto line = data.narration.value(QString::fromStdString(event.text)).toObject()
            .value(chinese ? "zh" : "en").toString();
        if (line.isEmpty()) return std::nullopt;
        lines.push_back(bind(state, line, chinese));
    }
    if (lines.isEmpty()) return std::nullopt;
    return CopperBirdResult{readProgress(delta->after, state.copperBird.edition), std::move(lines)};
}

QString CopperBirdInvestigation::hint(const FirstTermState& state, bool chinese)
{
    if (!isOpen(state) || !pack().rules) return {};
    const auto& p = state.copperBird;
    if (p.ending != CopperBirdEnding::Open)
        return p.witnessFollowup ? QString{} : localized(state, chinese, "铜鸟错签案 · {{witness}}在大礼堂等你谈谈后续。",
                                                          "The Copper Bird Case · {{witness}} is in the Great Hall for a follow-up.");
    if (p.compared)
        return localized(state, chinese, "铜鸟错签案 · 去图书馆公开更正，或去魔咒课教室私下报告。",
                              "The Copper Bird Case · Go to the library for a public correction or the Charms classroom for a private report.");
    if (p.registry && p.witness)
        return localized(state, chinese, "铜鸟错签案 · 两条证据齐了。去大礼堂的长桌比对。",
                              "The Copper Bird Case · Compare both clues at the long table in the Great Hall.");
    if (p.registry)
        return localized(state, chinese, "铜鸟错签案 · 还需要确认实际送进教室的是哪只。可以验看铜鸟，或去大礼堂问{{witness}}。",
                              "The Copper Bird Case · Find which bird arrived. Examine it in the Charms classroom or ask {{witness}} in the Great Hall.");
    if (p.witness)
        return localized(state, chinese, "铜鸟错签案 · 还需要确认原定借出的是哪只。去图书馆查看登记。",
                              "The Copper Bird Case · Check the library records to find which bird was due.");
    return localized(state, chinese, "铜鸟错签案 · 从图书馆的登记、教室里的铜鸟，或大礼堂的{{witness}}查起。",
                          "The Copper Bird Case · Start with the library register, the bird in the Charms classroom, or {{witness}} in the Great Hall.");
}

QString CopperBirdInvestigation::journal(const FirstTermState& state, bool chinese)
{
    if (state.day < 8 || EraWorldPack::investigationEditions(state.eraId).isEmpty()) return {};
    const auto& p = state.copperBird;
    QString entry;
    if (p.ending == CopperBirdEnding::PublicCorrection)
        entry = localized(state, chinese, "图书馆已公开更正，借阅台可查证结果。", "The library posted a public correction at the loan desk.");
    else if (p.ending == CopperBirdEnding::PrivateReport)
        entry = localized(state, chinese, "教授已封存报告，{{actual}} 号归入检修柜。", "{{professor}} sealed the report and locked away bird {{actual}}.");
    else if (p.compared)
        entry = localized(state, chinese, "{{record}} 等你决定如何处理。", "{{record}} A decision is pending.");
    else {
        entry = localized(state, chinese, "已核实的证据 %1/2。", "Verified evidence %1/2.").arg(int(p.registry) + int(p.witness));
        if (p.registry) entry += localized(state, chinese, " 原定出借 {{expected}} 号（圆印）。", " Bird {{expected}} (circle) was due.");
        if (p.witness) entry += localized(state, chinese, " 实发待修的 {{actual}} 号（三角印）。", " Faulty bird {{actual}} (triangle) arrived.");
    }
    if (p.witnessFollowup) entry += localized(state, chinese, " 已和{{witness}}谈过后续。", " Spoke with {{witness}} afterward.");
    return entry;
}

QString CopperBirdInvestigation::denial(const FirstTermState& state, const QString& location,
                                        const QString& id, bool chinese)
{
    if (EraWorldPack::investigationEditions(state.eraId).isEmpty())
        return localized(state, chinese, "当前世界包没有配置铜鸟错签案。", "This world pack does not include the Copper Bird Case.");
    if (state.day < 8) return localized(state, chinese, "铜鸟错签案从第二周开放。", "The Copper Bird Case opens in week two.");
    if (!isOpen(state)) return localized(state, chinese, "请先处理眼前的事件，再回来调查。",
                                             "Resolve the current event before returning to the investigation.");
    if (!pack().rules) return localized(state, chinese, "铜鸟错签案的剧情包加载失败。", "The Copper Bird Case could not be loaded.");
    const auto& p = state.copperBird;
    for (const auto& value : pack().actions) {
        const auto action = value.toObject();
        if (action.value("key").toString() != id) continue;
        const auto scene = action.value("scene").toString();
        if (scene != sceneFor(state, location)) {
            if (scene == QLatin1String("library")) return localized(state, chinese, "这一步要去图书馆。", "Go to the library for this step.");
            if (scene == QLatin1String("hall")) return localized(state, chinese, "这一步要去大礼堂。", "Go to the Great Hall for this step.");
            return localized(state, chinese, "这一步要去魔咒课教室。", "Go to the Charms classroom for this step.");
        }
        break;
    }
    if (id == QLatin1String("compare") && (!p.registry || !p.witness))
        return localized(state, chinese, "还缺一条或两条证据。原定出借记录和实际编号都要核实。",
                              "You need both facts: which bird was due and which bird actually arrived.");
    if (id == QLatin1String("stub") && !p.registry && !state.clueFound && state.libraryLedger == LibraryLedgerOutcome::Unresolved)
        return localized(state, chinese, "你手上还没有存根，可以查柜台的登记簿。", "You don't have the slip yet. The register is at the desk.");
    if (p.ending != CopperBirdEnding::Open && (id == QLatin1String("public") || id == QLatin1String("private")))
        return localized(state, chinese, "你已决定了此案的处理方式。", "You have already decided how to resolve the case.");
    if (const auto next = hint(state, chinese); !next.isEmpty()) return next;
    return localized(state, chinese, "这一步目前不可用。", "This action is currently unavailable.");
}

} // namespace arcane::application::world
