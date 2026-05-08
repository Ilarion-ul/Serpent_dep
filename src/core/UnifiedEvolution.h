#pragma once

#include "SerpentCase.h"

#include <QString>

namespace serpent {

void saveUnifiedEvolutionFile(const SerpentCase &runCase, const QString &path);
QString defaultUnifiedEvolutionPath(const QString &depPath, const QString &resPath);

} // namespace serpent
