#pragma once

#include <QString>
#include <memory>
#include <QStringList>
#include <string>

namespace storyforge { struct StoryPackage; }

namespace arcane::application::world {

class EraWorldPack final {
public:
    [[nodiscard]] static std::shared_ptr<const storyforge::StoryPackage> load(const QString& eraId,
                                                                               QString* error = nullptr);
    [[nodiscard]] static QString title(const storyforge::StoryPackage& package);
    [[nodiscard]] static QString classmate(const storyforge::StoryPackage& package);
    [[nodiscard]] static QString professor(const storyforge::StoryPackage& package);
    [[nodiscard]] static QStringList investigationEditions(const std::string& era);
    [[nodiscard]] static QString investigationText(const std::string& era, const std::string& edition,
                                                   QString text, bool chinese);
    [[nodiscard]] static QString investigationLocation(const std::string& era, const QString& role);
};

} // namespace arcane::application::world
