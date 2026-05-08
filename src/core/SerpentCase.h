#pragma once

#include "DepParser.h"
#include "ResParser.h"

#include <optional>

namespace serpent {

struct SerpentCase
{
    QString label;
    QString depPath;
    QString resPath;
    std::optional<DepFile> dep;
    std::optional<ResData> res;

    bool hasDep() const { return dep.has_value(); }
    bool hasRes() const { return res.has_value(); }
    QString displayName() const;
};

QString pairedDepPath(const QString &path);
QString pairedResPath(const QString &path);
SerpentCase loadCase(const QString &depPath, const QString &resPath, const QString &label);
QString caseSummary(const SerpentCase &runCase);

} // namespace serpent
