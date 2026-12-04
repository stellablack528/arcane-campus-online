#include "ui/widgets/CharacterProfileWidget.h"

#include "application/story/talestate/CopperBirdInvestigation.hpp"
#include "ui/I18n.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScrollBar>

namespace {
using namespace Qt::StringLiterals;

QString wandOption(const QString& group, const std::string& id, const std::string& fallback, bool zh)
{
    static const auto catalog = [] {
        QFile file(u":/data/wand_customization.json"_s);
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject{};
    }();
    for (const auto& item : catalog.value(group).toArray()) {
        const auto row = item.toObject();
        if (row.value(u"id"_s).toString() == QString::fromStdString(id))
            return row.value(zh ? u"name_zh"_s : u"name_en"_s).toString();
    }
    return QString::fromStdString(fallback.empty() ? id : fallback);
}
}

CharacterProfileWidget::CharacterProfileWidget(QWidget* parent) : QTextBrowser(parent)
{
    setObjectName(u"StudentProfileBook"_s);
    setOpenLinks(false);
    connect(&arcane::ui::I18n::instance(), &arcane::ui::I18n::languageChanged, this, [this] { render(); });
    render();
}

void CharacterProfileWidget::setProfile(const std::optional<arcane::application::character::Profile>& profile)
{
    profile_ = profile;
    render();
}

void CharacterProfileWidget::render()
{
    const auto scroll = verticalScrollBar()->value();
    const bool zh = arcane::ui::I18n::instance().language() == arcane::ui::I18n::Lang::Chinese;
    const auto trText = [zh](const char* chinese, const char* english) { return QString::fromUtf8(zh ? chinese : english); };
    if (!profile_) { setPlainText(trText("暂无可读取的学生档案。", "No student profile is available yet.")); return; }
    const auto& p = *profile_;
    QString html = u"<h2>%1</h2>"_s.arg(p.name.toHtmlEscaped());
    auto heading = [&](const QString& text) { html += u"<h3>%1</h3>"_s.arg(text.toHtmlEscaped()); };
    auto line = [&](const QString& text) { html += u"<p>%1</p>"_s.arg(text.toHtmlEscaped()); };
    auto detail = [&](const QString& label, const QString& value) {
        if (!value.isEmpty()) html += u"<p><b>%1</b>　%2</p>"_s.arg(label.toHtmlEscaped(), value.toHtmlEscaped());
    };
    const auto era = p.term ? p.term->eraId : std::string{};
    const auto house = p.house == u"Gryffindor"_s ? trText("格兰芬多", "Gryffindor")
        : p.house == u"Hufflepuff"_s ? trText("赫奇帕奇", "Hufflepuff")
        : p.house == u"Ravenclaw"_s ? trText("拉文克劳", "Ravenclaw")
        : p.house == u"Slytherin"_s ? trText("斯莱特林", "Slytherin") : p.house;
    heading(trText("入学身份", "Enrollment"));
    detail(trText("学院", "House"), house);
    detail(trText("时代", "Era"), era == "parents" ? trText("亲世代", "Parents' generation")
        : era == "riddle" ? trText("里德尔在校时期", "Tom Riddle's school years")
        : era == "harry" ? trText("哈利在校时期", "Harry's school years") : QString{});
    detail(trText("血统", "Blood status"), p.bloodStatus == u"muggleborn"_s ? trText("麻瓜出身", "Muggle-born")
        : p.bloodStatus == u"pureblood"_s ? trText("纯血", "Pure-blood")
        : p.bloodStatus == u"halfblood"_s ? trText("混血", "Half-blood") : p.bloodStatus);
    detail(trText("性别", "Gender"), p.gender == u"male"_s ? trText("男", "Male")
        : p.gender == u"female"_s ? trText("女", "Female")
        : p.gender == u"other"_s ? trText("其他", "Other") : p.gender);
    detail(trText("发色", "Hair"), p.hairColor);
    detail(trText("瞳色", "Eyes"), p.eyeColor);

    heading(trText("魔杖", "Wand"));
    if (!p.wand) line(trText("暂无魔杖登记。", "No wand on file."));
    else {
        const auto& wand = *p.wand;
        line(wand.claimed ? trText("已在奥利凡德领取。", "Collected from Ollivanders.")
                          : trText("偏好已登记，尚未领取。", "Preferences registered; not yet collected."));
        detail(trText("木材", "Wood"), wandOption(u"official_wood_options"_s, wand.woodId, wand.woodName, zh));
        detail(trText("杖芯", "Core"), wandOption(u"official_ollivander_core_options"_s, wand.coreId, wand.coreName, zh));
        detail(trText("长度", "Length"), QString::number(wand.lengthInches) + trText(" 英寸", " in"));
        detail(trText("柔韧度", "Flexibility"), QString::fromStdString(wand.flexibility));
        detail(trText("刻字", "Engraving"), QString::fromStdString(wand.engraving));
    }

    heading(trText("已学能力", "Learned abilities"));
    if (p.knowsLevitation()) {
        detail(trText("漂浮咒 · 已掌握", "Levitation Charm · Learned"),
               trText("第一堂魔咒课习得，可以托起物体。", "Learned in the first Charms lesson. Lifts objects."));
        if (p.term && p.term->libraryLedger == arcane::application::world::LibraryLedgerOutcome::Levitation)
            line(trText("实战记录：在图书馆稳住了滑落的借阅册。", "Field use: steadied a falling ledger in the library."));
    } else line(trText("还没有掌握的咒语。完成第一堂魔咒课可学习漂浮咒。",
                       "No spells learned yet. Complete your first Charms lesson to learn Levitation."));

    heading(trText("重要经历", "Milestones"));
    bool any = false;
    auto milestone = [&](bool reached, const char* chinese, const char* english) {
        if (reached) { line(trText(chinese, english)); any = true; }
    };
    milestone(p.completedChapters.contains(u"diagon_alley_shopping"_s), "备齐了入学用品。", "Collected the first-year supplies.");
    milestone(p.completedChapters.contains(u"sorting_ceremony"_s), "完成了分院仪式。", "Completed the Sorting Ceremony.");
    milestone(p.completedChapters.contains(u"first_charms_lesson"_s), "完成第一堂魔咒课，校园向你开放。", "Finished the first Charms lesson and unlocked campus exploration.");
    milestone(p.completedChapters.contains(u"turning_pages"_s), "查清了那本自己翻页的书。", "Investigated the book that turned its own pages.");
    if (p.term) {
        const auto& term = *p.term;
        milestone(term.accidentOutcome == "cast", "在课堂上用漂浮咒托住了铜鸟。", "Caught the classroom's copper bird with Levitation.");
        milestone(term.accidentOutcome == "help", "铜鸟失控时提醒教授，并协助同学。", "Alerted the professor and helped classmates when the copper bird broke loose.");
        milestone(term.accidentOutcome == "ignore", "铜鸟失控时先退到了安全位置。", "Moved to safety when the copper bird broke loose.");
        milestone(term.accidentOutcome == "missed", "错过了铜鸟失控的那堂课。", "Missed the lesson when the copper bird broke loose.");
        milestone(term.libraryLedger == arcane::application::world::LibraryLedgerOutcome::Help,
                  "请同学帮忙，一起接住了图书馆的借阅册。", "Asked a classmate to help save the library ledger.");
        milestone(term.libraryLedger == arcane::application::world::LibraryLedgerOutcome::Levitation,
                  "在图书馆用漂浮咒托住了借阅册。", "Saved the library ledger with the Levitation Charm.");
        milestone(term.complete, "完成了学期前五周。", "Completed the first five weeks of term.");
        if (p.completedChapters.contains(u"first_charms_lesson"_s))
            line(trText("已出席 %1 节课 · 缺席 %2 节", "%1 lessons attended · %2 missed").arg(term.attended).arg(term.missed));
        const auto investigation = arcane::application::world::CopperBirdInvestigation::journal(term, zh);
        if (!investigation.isEmpty()) {
            any = true;
            heading(trText("铜鸟错签案", "The Copper Bird Case"));
            line(investigation);
        }
    }
    if (!any) line(trText("你的故事刚刚开始。", "Your story has just begun."));
    setHtml(html);
    verticalScrollBar()->setValue(scroll);
}
