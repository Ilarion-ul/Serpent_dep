#include "DepParser.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace serpent {
namespace {

QVector<double> parseNumericBlock(QString block)
{
    QStringList cleanedLines;
    const auto lines = block.split('\n');
    cleanedLines.reserve(lines.size());
    for (QString line : lines) {
        const int commentAt = line.indexOf('%');
        if (commentAt >= 0) {
            line.truncate(commentAt);
        }
        cleanedLines.push_back(line);
    }

    const QString cleaned = cleanedLines.join(' ');
    if (cleaned.contains('\'')) {
        return {};
    }

    static const QRegularExpression numberRe(
        R"([-+]?\d*\.\d+(?:[EeDd][-+]?\d+)?|[-+]?\d+(?:[EeDd][-+]?\d+)?)");
    QVector<double> values;
    auto it = numberRe.globalMatch(cleaned);
    while (it.hasNext()) {
        QString token = it.next().captured(0);
        token.replace('D', 'E');
        token.replace('d', 'e');
        bool ok = false;
        const double value = token.toDouble(&ok);
        if (ok) {
            values.push_back(value);
        }
    }
    return values;
}

QHash<int, QString> parseNames(const QString &content, const QVector<int> &zai)
{
    QHash<int, QString> names;
    static const QRegularExpression namesRe(
        R"(NAMES\s*=\s*\[(?<body>[\s\S]*?)\];)",
        QRegularExpression::MultilineOption);
    const auto match = namesRe.match(content);
    if (!match.hasMatch()) {
        return names;
    }

    static const QRegularExpression labelRe(R"('([^']*)')");
    QStringList labels;
    auto it = labelRe.globalMatch(match.captured("body"));
    while (it.hasNext()) {
        labels.push_back(it.next().captured(1).trimmed());
    }

    const int count = std::min(static_cast<int>(zai.size()), static_cast<int>(labels.size()));
    for (int i = 0; i < count; ++i) {
        names.insert(zai[i], labels[i].isEmpty() ? QString::number(zai[i]) : labels[i]);
    }
    return names;
}

QPair<QString, QString> splitMaterialVariable(const QString &variableName)
{
    QString trimmed = variableName.mid(4);
    for (const QString &parameter : knownDepParams()) {
        const QString suffix = "_" + parameter;
        if (trimmed.endsWith(suffix)) {
            return {trimmed.left(trimmed.size() - suffix.size()), parameter};
        }
    }
    return {};
}

MaterialKey parseMaterialKey(const QString &materialName)
{
    static const QRegularExpression materialRe(
        R"(^(Br|Ig)_fuel_(IC|OC)z(\d+)$)",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = materialRe.match(materialName);
    if (!match.hasMatch()) {
        return {};
    }

    MaterialKey key;
    QString family = match.captured(1).toLower();
    key.family = family.left(1).toUpper() + family.mid(1);
    key.ring = match.captured(2).toUpper();
    key.axialIndex = match.captured(3).toInt();
    return key;
}

} // namespace

QString MaterialKey::label() const
{
    return QString("%1_fuel_%2z%3").arg(family, ring).arg(axialIndex);
}

QStringList knownDepParams()
{
    return {"ADENS", "MDENS", "BURNUP", "MASS", "ACT", "H", "ING_TOX", "INH_TOX"};
}

QStringList DepFile::materialNames() const
{
    return materials.keys();
}

QStringList DepFile::availableParams() const
{
    QSet<QString> found;
    for (const MaterialRecord &record : materials) {
        for (auto it = record.arrays.cbegin(); it != record.arrays.cend(); ++it) {
            found.insert(it.key());
        }
    }

    QStringList ordered;
    for (const QString &param : knownDepParams()) {
        if (found.contains(param)) {
            ordered.push_back(param);
            found.remove(param);
        }
    }

    QStringList extra = found.values();
    extra.sort();
    ordered.append(extra);
    return ordered;
}

QString DepFile::isotopeLabel(int zaiValue) const
{
    if (zaiValue < 0) {
        return "Sum of isotopes";
    }
    return QString("%1 (%2)").arg(isotopeNames.value(zaiValue, "Unknown")).arg(zaiValue);
}

QList<QPair<QString, int>> DepFile::availableIsotopes() const
{
    QList<QPair<QString, int>> result;
    for (const int value : zai) {
        if (value == 0 || value == 666) {
            continue;
        }
        result.push_back({isotopeLabel(value), value});
    }
    return result;
}

QVector<double> DepFile::extractSeries(const QString &materialName, const QString &parameter, int targetZai) const
{
    const int timeSteps = days.size();
    QVector<double> zeros(timeSteps, 0.0);
    const auto matIt = materials.constFind(materialName);
    if (matIt == materials.cend()) {
        return zeros;
    }
    const auto arrIt = matIt->arrays.constFind(parameter);
    if (arrIt == matIt->arrays.cend() || arrIt->isEmpty()) {
        return zeros;
    }

    const QVector<double> &flat = arrIt.value();
    if (flat.size() == timeSteps) {
        return flat;
    }

    if (!zai.isEmpty() && flat.size() % zai.size() == 0) {
        const int calcTime = flat.size() / zai.size();
        const int outTime = std::min(calcTime, timeSteps);
        QVector<double> out(outTime, 0.0);

        if (targetZai < 0) {
            for (int row = 0; row < zai.size(); ++row) {
                for (int t = 0; t < outTime; ++t) {
                    out[t] += flat[row * calcTime + t];
                }
            }
            return out;
        }

        const int row = zai.indexOf(targetZai);
        if (row < 0) {
            return QVector<double>(outTime, 0.0);
        }
        for (int t = 0; t < outTime; ++t) {
            out[t] = flat[row * calcTime + t];
        }
        return out;
    }

    if (timeSteps > 0 && flat.size() % timeSteps == 0) {
        const int rows = flat.size() / timeSteps;
        QVector<double> out(timeSteps, 0.0);
        if (targetZai < 0) {
            for (int row = 0; row < rows; ++row) {
                for (int t = 0; t < timeSteps; ++t) {
                    out[t] += flat[row * timeSteps + t];
                }
            }
            return out;
        }
        const int row = zai.indexOf(targetZai);
        if (row < 0 || row >= rows) {
            return out;
        }
        for (int t = 0; t < timeSteps; ++t) {
            out[t] = flat[row * timeSteps + t];
        }
        return out;
    }

    QVector<double> out;
    const int count = std::min(timeSteps, static_cast<int>(flat.size()));
    out.reserve(count);
    for (int i = 0; i < count; ++i) {
        out.push_back(flat[i]);
    }
    return out;
}

DepFile parseDepFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        throw std::runtime_error(QString("Cannot open DEP file: %1").arg(path).toStdString());
    }
    const QString content = QString::fromUtf8(file.readAll());

    static const QRegularExpression arrayRe(
        R"((?<name>[A-Za-z0-9_]+)\s*=\s*\[(?<body>[\s\S]*?)\];)",
        QRegularExpression::MultilineOption);

    QHash<QString, QVector<double>> arrays;
    auto it = arrayRe.globalMatch(content);
    while (it.hasNext()) {
        const auto match = it.next();
        const QString name = match.captured("name");
        QVector<double> values = parseNumericBlock(match.captured("body"));
        if (!values.isEmpty()) {
            arrays.insert(name, values);
        }
    }

    DepFile result;
    result.path = QFileInfo(path).absoluteFilePath();

    for (double v : arrays.value("DAYS")) {
        result.days.push_back(v);
    }
    for (double v : arrays.value("ZAI")) {
        result.zai.push_back(static_cast<int>(std::llround(v)));
    }
    result.isotopeNames = parseNames(content, result.zai);

    for (auto arr = arrays.cbegin(); arr != arrays.cend(); ++arr) {
        const QString variable = arr.key();
        if (!variable.startsWith("MAT_")) {
            continue;
        }

        const auto split = splitMaterialVariable(variable);
        if (split.first.isEmpty() || split.second.isEmpty()) {
            continue;
        }

        MaterialKey key = parseMaterialKey(split.first);
        if (key.family.isEmpty()) {
            continue;
        }

        MaterialRecord &record = result.materials[split.first];
        record.key = key;
        record.arrays.insert(split.second, arr.value());
    }

    return result;
}

QString depSummary(const DepFile &file)
{
    QSet<QString> families;
    QSet<QString> rings;
    int maxAxial = 0;
    for (const MaterialRecord &record : file.materials) {
        families.insert(record.key.family);
        rings.insert(record.key.ring);
        maxAxial = std::max(maxAxial, record.key.axialIndex);
    }

    QStringList familyList = families.values();
    familyList.sort();
    QStringList ringList = rings.values();
    ringList.sort();

    return QString("Path: %1\nTime steps: %2\nMaterials: %3\nFamilies: %4\nRings: %5\nMax axial index: %6")
        .arg(file.path)
        .arg(file.days.size())
        .arg(file.materials.size())
        .arg(familyList.isEmpty() ? "-" : familyList.join(", "))
        .arg(ringList.isEmpty() ? "-" : ringList.join(", "))
        .arg(maxAxial);
}

} // namespace serpent
