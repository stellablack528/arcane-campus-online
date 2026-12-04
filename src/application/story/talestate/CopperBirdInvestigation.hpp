#pragma once

#include "application/world/FirstTermEngine.hpp"

#include <QString>
#include <QStringList>

#include <optional>
#include <cstdint>

namespace arcane::application::world {

struct CopperBirdChoice {
    QString id;
    QString label;
};

struct CopperBirdResult {
    CopperBirdProgress next;
    QStringList narration;
};

class CopperBirdInvestigation final {
public:
    static bool isOpen(const FirstTermState& state);
    static bool draw(FirstTermState& state, std::uint32_t entropy);
    static QList<CopperBirdChoice> choices(const FirstTermState& state, const QString& location, bool chinese);
    static QString command(const FirstTermState& state, const QString& input);
    static QString hint(const FirstTermState& state, bool chinese);
    static QString journal(const FirstTermState& state, bool chinese);
    static QString denial(const FirstTermState& state, const QString& location, const QString& id, bool chinese);
    static std::optional<CopperBirdResult> apply(const FirstTermState& state, const QString& location,
                                                 const QString& id, bool chinese);
};

} // namespace arcane::application::world
