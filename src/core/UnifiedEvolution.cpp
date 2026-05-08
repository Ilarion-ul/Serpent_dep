#include "UnifiedEvolution.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace serpent {
namespace {

QString jsonString(const QString &text)
{
    QString out;
    out.reserve(text.size() + 2);
    out += '"';
    for (const QChar ch : text) {
        switch (ch.unicode()) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\b':
            out += "\\b";
            break;
        case '\f':
            out += "\\f";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (ch.unicode() < 0x20) {
                out += QString("\\u%1").arg(static_cast<uint>(ch.unicode()), 4, 16, QChar('0'));
            } else {
                out += ch;
            }
            break;
        }
    }
    out += '"';
    return out;
}

QString numberText(double value)
{
    return std::isfinite(value) ? QString::number(value, 'g', 17) : QStringLiteral("null");
}

void writeDoubleArray(QTextStream &out, const QVector<double> &values)
{
    out << '[';
    for (int i = 0; i < values.size(); ++i) {
        if (i > 0) {
            out << ',';
        }
        out << numberText(values[i]);
    }
    out << ']';
}

void writeIntArray(QTextStream &out, const QVector<int> &values)
{
    out << '[';
    for (int i = 0; i < values.size(); ++i) {
        if (i > 0) {
            out << ',';
        }
        out << values[i];
    }
    out << ']';
}

void writeDoubleRows(QTextStream &out, const QVector<QVector<double>> &rows)
{
    out << '[';
    for (int i = 0; i < rows.size(); ++i) {
        if (i > 0) {
            out << ',';
        }
        writeDoubleArray(out, rows[i]);
    }
    out << ']';
}

void writeDep(QTextStream &out, const DepFile &dep)
{
    out << "{\n\"path\":" << jsonString(dep.path) << ",\n\"days\":";
    writeDoubleArray(out, dep.days);
    out << ",\n\"zai\":";
    writeIntArray(out, dep.zai);

    out << ",\n\"isotopeNames\":{";
    QList<int> isotopeKeys = dep.isotopeNames.keys();
    std::sort(isotopeKeys.begin(), isotopeKeys.end());
    for (int i = 0; i < isotopeKeys.size(); ++i) {
        if (i > 0) {
            out << ',';
        }
        const int zai = isotopeKeys[i];
        out << jsonString(QString::number(zai)) << ':' << jsonString(dep.isotopeNames.value(zai));
    }
    out << "},\n\"materials\":{";

    QStringList materialNames = dep.materials.keys();
    materialNames.sort();
    for (int i = 0; i < materialNames.size(); ++i) {
        if (i > 0) {
            out << ',';
        }
        const QString &name = materialNames[i];
        const auto recordIt = dep.materials.constFind(name);
        if (recordIt == dep.materials.cend()) {
            continue;
        }
        const MaterialRecord &record = recordIt.value();
        out << '\n' << jsonString(name) << ":{";
        out << "\"family\":" << jsonString(record.key.family)
            << ",\"ring\":" << jsonString(record.key.ring)
            << ",\"axialIndex\":" << record.key.axialIndex
            << ",\"arrays\":{";
        QStringList params = record.arrays.keys();
        params.sort();
        for (int p = 0; p < params.size(); ++p) {
            if (p > 0) {
                out << ',';
            }
            const QString &param = params[p];
            out << jsonString(param) << ':';
            writeDoubleArray(out, record.arrays.value(param));
        }
        out << "}}";
    }
    out << "\n}\n}";
}

void writeRes(QTextStream &out, const ResData &res)
{
    out << "{\n\"path\":" << jsonString(res.path)
        << ",\n\"steps\":" << res.steps
        << ",\n\"variables\":{";

    QStringList names = res.data.keys();
    names.sort();
    for (int i = 0; i < names.size(); ++i) {
        if (i > 0) {
            out << ',';
        }
        const QString &name = names[i];
        const SeriesMeta meta = res.meta.value(name, {});
        out << '\n' << jsonString(name) << ":{";
        out << "\"meta\":{\"errorKind\":" << jsonString(meta.errorKind)
            << ",\"description\":" << jsonString(meta.description)
            << "},\"rows\":";
        writeDoubleRows(out, res.data.value(name));
        out << '}';
    }
    out << "\n}\n}";
}

} // namespace

QString defaultUnifiedEvolutionPath(const QString &depPath, const QString &resPath)
{
    const QString sourcePath = !depPath.trimmed().isEmpty() ? depPath : resPath;
    if (sourcePath.trimmed().isEmpty()) {
        return QDir::current().absoluteFilePath("serpent_evolution.sue.json");
    }

    QFileInfo info(sourcePath);
    QString base = info.completeBaseName();
    if (base.endsWith("_dep", Qt::CaseInsensitive) || base.endsWith("_res", Qt::CaseInsensitive)) {
        base.chop(4);
    }
    return info.dir().absoluteFilePath(base + ".sue.json");
}

void saveUnifiedEvolutionFile(const SerpentCase &runCase, const QString &path)
{
    if (!runCase.dep || !runCase.res) {
        throw std::runtime_error("Unified evolution file requires both DEP and RES data.");
    }
    if (path.trimmed().isEmpty()) {
        throw std::runtime_error("Unified evolution output path is empty.");
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        throw std::runtime_error(QString("Cannot write unified evolution file: %1").arg(path).toStdString());
    }

    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    out << "{\n";
    out << "\"format\":\"serpent-unified-evolution\",\n";
    out << "\"version\":1,\n";
    out << "\"createdAtUtc\":" << jsonString(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)) << ",\n";
    out << "\"label\":" << jsonString(runCase.displayName()) << ",\n";
    out << "\"source\":{\"depPath\":" << jsonString(runCase.depPath)
        << ",\"resPath\":" << jsonString(runCase.resPath) << "},\n";
    out << "\"time\":{\"depDays\":";
    writeDoubleArray(out, runCase.dep->days);
    out << ",\"resBurnDays\":";
    writeDoubleArray(out, runCase.res->column("BURN_DAYS", 0));
    out << ",\"resBurnup\":";
    writeDoubleArray(out, runCase.res->column("BURNUP", 0));
    out << "},\n\"dep\":";
    writeDep(out, *runCase.dep);
    out << ",\n\"res\":";
    writeRes(out, *runCase.res);
    out << "\n}\n";
}

} // namespace serpent
