#include "application/world_pack/EraWorldPack.hpp"

#include <storyforge/io/story_loader.hpp>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace arcane::application::world {
namespace {

const QJsonObject& investigationCatalog()
{
    static const auto catalog = [] {
        QFile file(QStringLiteral(":/story/worlds/investigation_bindings.json"));
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject{};
    }();
    return catalog;
}

QJsonObject bindings(const std::string& era)
{
    return investigationCatalog().value("worlds").toObject().value(QString::fromStdString(era)).toObject();
}

} // namespace

std::shared_ptr<const storyforge::StoryPackage> EraWorldPack::load(const QString& eraId,
                                                                  QString* error)
{
    if (eraId != QLatin1String("parents") && eraId != QLatin1String("harry")
        && eraId != QLatin1String("riddle")) {
        if (error) *error = QStringLiteral("未知的入学时代。");
        return {};
    }
    QFile file(QStringLiteral(":/story/worlds/%1.json").arg(eraId));
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("世界包文件缺失：%1").arg(eraId);
        return {};
    }
    const auto loaded = storyforge::load_story_package_text(file.readAll().toStdString());
    if (!loaded.package || !loaded.report.valid()) {
        if (error) *error = loaded.report.issues.empty()
            ? QStringLiteral("世界包无法加载。")
            : QString::fromStdString(loaded.report.issues.front().message);
        return {};
    }
    if (loaded.package->id.value() != "arcane-campus-" + eraId.toStdString()) {
        if (error) *error = QStringLiteral("世界包与入学时代不匹配。");
        return {};
    }
    return std::make_shared<const storyforge::StoryPackage>(*loaded.package);
}

QString EraWorldPack::title(const storyforge::StoryPackage& package)
{
    return QString::fromStdString(package.title);
}

QString EraWorldPack::classmate(const storyforge::StoryPackage& package)
{
    for (const auto& npc : package.agent_npcs)
        if (npc.id.value() == "npc.classmate") return QString::fromStdString(npc.name);
    return {};
}

QString EraWorldPack::professor(const storyforge::StoryPackage& package)
{
    for (const auto& npc : package.agent_npcs)
        if (npc.id.value() == "npc.professor") return QString::fromStdString(npc.name);
    return {};
}

QStringList EraWorldPack::investigationEditions(const std::string& era)
{
    QStringList editions;
    const auto declared = investigationCatalog().value("editions").toObject();
    for (const auto& value : bindings(era).value("editions").toArray()) {
        const auto key = value.toString();
        const auto edition = declared.value(key).toObject();
        if (!key.isEmpty() && !edition.value("expected").toString().isEmpty()
            && !edition.value("actual").toString().isEmpty() && !editions.contains(key))
            editions.push_back(key);
    }
    return editions;
}

QString EraWorldPack::investigationText(const std::string& era, const std::string& edition,
                                        QString text, bool chinese)
{
    const auto copy = bindings(era);
    const auto language = chinese ? "zh" : "en";
    const auto facts = investigationCatalog().value("editions").toObject()
        .value(QString::fromStdString(edition)).toObject();
    text.replace(QStringLiteral("{{witness}}"), copy.value("witness").toObject().value(language).toString());
    text.replace(QStringLiteral("{{professor}}"), copy.value("professor").toObject().value(language).toString());
    text.replace(QStringLiteral("{{packet}}"), facts.value("packet").toObject().value(language).toString());
    text.replace(QStringLiteral("{{deduction}}"), facts.value("deduction").toObject().value(language).toString());
    text.replace(QStringLiteral("{{record}}"), facts.value("record").toObject().value(language).toString());
    text.replace(QStringLiteral("{{expected}}"), facts.value("expected").toString());
    text.replace(QStringLiteral("{{actual}}"), facts.value("actual").toString());
    return text;
}

QString EraWorldPack::investigationLocation(const std::string& era, const QString& role)
{
    const auto copy = bindings(era);
    if (copy.isEmpty()) return {};
    return copy.value("locations").toObject().value(role)
        .toString(investigationCatalog().value("locations").toObject().value(role).toString());
}

} // namespace arcane::application::world
