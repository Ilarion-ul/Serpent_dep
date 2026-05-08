#include "SerpentCase.h"

#include <QDir>
#include <QFileInfo>

#include <stdexcept>

namespace serpent {
namespace {

QString firstExistingOrDefault(const QStringList &candidates)
{
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    return candidates.isEmpty() ? QString() : candidates.first();
}

QString siblingCasePath(const QFileInfo &sourceInfo, const QString &folderName, const QString &fileName)
{
    QDir parent = sourceInfo.dir();
    parent.cdUp();
    return parent.absoluteFilePath(folderName + "/" + fileName);
}

} // namespace

QString SerpentCase::displayName() const
{
    if (!label.trimmed().isEmpty()) {
        return label;
    }
    if (!depPath.isEmpty()) {
        return QFileInfo(depPath).completeBaseName();
    }
    if (!resPath.isEmpty()) {
        return QFileInfo(resPath).completeBaseName();
    }
    return "Unnamed case";
}

QString pairedDepPath(const QString &path)
{
    if (path.isEmpty()) {
        return {};
    }
    QString out = path;
    if (out.endsWith("_res.m", Qt::CaseInsensitive)) {
        out.chop(6);
        out += "_dep.m";
        const QFileInfo source(path);
        return firstExistingOrDefault({
            out,
            siblingCasePath(source, "DEP", QFileInfo(out).fileName()),
            siblingCasePath(source, "dep", QFileInfo(out).fileName()),
        });
    }
    if (out.endsWith("res.m", Qt::CaseInsensitive)) {
        out.chop(5);
        out += "dep.m";
        const QFileInfo source(path);
        return firstExistingOrDefault({
            out,
            siblingCasePath(source, "DEP", QFileInfo(out).fileName()),
            siblingCasePath(source, "dep", QFileInfo(out).fileName()),
        });
    }
    return out;
}

QString pairedResPath(const QString &path)
{
    if (path.isEmpty()) {
        return {};
    }
    QString out = path;
    if (out.endsWith("_dep.m", Qt::CaseInsensitive)) {
        out.chop(6);
        out += "_res.m";
        const QFileInfo source(path);
        return firstExistingOrDefault({
            out,
            siblingCasePath(source, "RES", QFileInfo(out).fileName()),
            siblingCasePath(source, "res", QFileInfo(out).fileName()),
        });
    }
    if (out.endsWith("dep.m", Qt::CaseInsensitive)) {
        out.chop(5);
        out += "res.m";
        const QFileInfo source(path);
        return firstExistingOrDefault({
            out,
            siblingCasePath(source, "RES", QFileInfo(out).fileName()),
            siblingCasePath(source, "res", QFileInfo(out).fileName()),
        });
    }
    return out;
}

SerpentCase loadCase(const QString &depPath, const QString &resPath, const QString &label)
{
    SerpentCase runCase;
    runCase.label = label;
    runCase.depPath = depPath;
    runCase.resPath = resPath;

    if (!depPath.trimmed().isEmpty()) {
        runCase.dep = parseDepFile(depPath);
    }
    if (!resPath.trimmed().isEmpty()) {
        runCase.res = parseResFile(resPath);
    }
    if (!runCase.dep && !runCase.res) {
        throw std::runtime_error("Case must contain at least one DEP or RES file.");
    }
    return runCase;
}

QString caseSummary(const SerpentCase &runCase)
{
    QString text = runCase.displayName();
    if (runCase.dep) {
        text += "\nDEP\n" + depSummary(*runCase.dep);
    } else {
        text += "\nDEP: not loaded";
    }
    if (runCase.res) {
        text += QString("\n\nRES\nPath: %1\nTime steps: %2\nParameters: %3")
                    .arg(runCase.res->path)
                    .arg(runCase.res->steps)
                    .arg(runCase.res->variablesForCurrentSteps().size());
    } else {
        text += "\n\nRES: not loaded";
    }
    return text;
}

} // namespace serpent
