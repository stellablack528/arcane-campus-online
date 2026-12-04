#pragma once

#include "application/character/CharacterProfile.hpp"

#include <QTextBrowser>

class CharacterProfileWidget final : public QTextBrowser {
public:
    explicit CharacterProfileWidget(QWidget* parent = nullptr);
    void setProfile(const std::optional<arcane::application::character::Profile>& profile);

private:
    void render();
    std::optional<arcane::application::character::Profile> profile_;
};
