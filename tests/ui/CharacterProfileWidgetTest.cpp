#include "ui/widgets/CharacterProfileWidget.h"
#include "ui/I18n.hpp"

#include <QApplication>
#include <iostream>

namespace character = arcane::application::character;
namespace world = arcane::application::world;

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    auto& language = arcane::ui::I18n::instance();
    language.setLanguage(arcane::ui::I18n::Lang::Chinese);
    CharacterProfileWidget widget;
    character::Profile student;
    student.name = QStringLiteral("<b>测试学生</b>");
    student.house = QStringLiteral("Ravenclaw");
    student.term.emplace();
    student.term->eraId = "riddle";
    student.wand.emplace();
    student.wand->engraving = "<i>A & B</i>";
    widget.setProfile(student);
    auto text = widget.toPlainText();
    if (!text.contains(QStringLiteral("<b>测试学生</b>")) || !text.contains(QStringLiteral("<i>A & B</i>"))
        || !text.contains(QStringLiteral("里德尔在校时期")) || !text.contains(QStringLiteral("尚未领取"))
        || !text.contains(QStringLiteral("还没有掌握的咒语"))) return 1;

    student.wand->claimed = true;
    student.abilities.insert(QStringLiteral("levitation_mastered"));
    student.term->libraryLedger = world::LibraryLedgerOutcome::Levitation;
    widget.setProfile(student);
    text = widget.toPlainText();
    if (!text.contains(QStringLiteral("漂浮咒 · 已掌握")) || !text.contains(QStringLiteral("实战记录"))
        || !text.contains(QStringLiteral("已在奥利凡德领取"))) return 2;
    language.setLanguage(arcane::ui::I18n::Lang::English);
    if (!widget.toPlainText().contains(QLatin1String("Levitation Charm"))
        || !widget.toPlainText().contains(QLatin1String("Field use"))) return 3;

    student.term->libraryLedger = world::LibraryLedgerOutcome::Help;
    widget.setProfile(student);
    text = widget.toPlainText();
    if (text.contains(QLatin1String("Field use")) || !text.contains(QLatin1String("Asked a classmate"))) return 4;
    student.term->eraId = "harry";
    student.term->day = 8;
    student.term->copperBird.registry = true;
    widget.setProfile(student);
    if (!widget.toPlainText().contains(QLatin1String("Verified evidence 1/2."))) return 5;
    student.term->copperBird = {true, true, true, world::CopperBirdEnding::PrivateReport, true};
    widget.setProfile(student);
    language.setLanguage(arcane::ui::I18n::Lang::Chinese);
    if (!widget.toPlainText().contains(QStringLiteral("已和罗温谈过后续"))) return 6;
    std::cout << "PASS: localized profile, spell, field-use milestones and copper-bird case journal\n";
    return 0;
}
