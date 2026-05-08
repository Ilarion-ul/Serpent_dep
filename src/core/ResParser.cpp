#include "ResParser.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace serpent {
namespace {

QVector<double> parseNumbers(QString rhs)
{
    rhs = rhs.trimmed();
    if (rhs.isEmpty() || rhs.startsWith('\'') || rhs.startsWith('"')) {
        return {};
    }

    static const QRegularExpression numberRe(
        R"([-+]?\d*\.\d+(?:[EeDd][-+]?\d+)?|[-+]?\d+(?:[EeDd][-+]?\d+)?)");
    QVector<double> values;
    auto it = numberRe.globalMatch(rhs);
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

bool finite(double value)
{
    return std::isfinite(value);
}

} // namespace

QStringList ResData::variablesForCurrentSteps() const
{
    QStringList names;
    for (auto it = data.cbegin(); it != data.cend(); ++it) {
        if (it.value().size() == steps) {
            names.push_back(it.key());
        }
    }
    names.sort();
    return names;
}

int ResData::maxColumns(const QString &variable) const
{
    int maxCols = 0;
    for (const QVector<double> &row : data.value(variable)) {
        maxCols = std::max(maxCols, static_cast<int>(row.size()));
    }
    return maxCols;
}

QVector<double> ResData::column(const QString &variable, int index) const
{
    QVector<double> out;
    for (const QVector<double> &row : data.value(variable)) {
        out.push_back(index >= 0 && index < row.size() ? row[index] : std::numeric_limits<double>::quiet_NaN());
    }
    return out;
}

QVector<int> ResData::defaultValueColumns(const QString &variable) const
{
    const int ncols = maxColumns(variable);
    QVector<int> cols;
    if (ncols <= 1) {
        cols.push_back(0);
        return cols;
    }
    for (int i = 0; i < ncols; i += 2) {
        cols.push_back(i);
    }
    return cols;
}

QVector<double> ResData::errorForColumn(const QString &variable, int valueColumn) const
{
    const int errorColumn = valueColumn + 1;
    if (errorColumn >= maxColumns(variable)) {
        return {};
    }

    const SeriesMeta m = meta.value(variable, {});
    const QVector<double> y = column(variable, valueColumn);
    const QVector<double> e = column(variable, errorColumn);
    QVector<double> out;
    out.reserve(std::min(static_cast<int>(y.size()), static_cast<int>(e.size())));
    for (int i = 0; i < y.size() && i < e.size(); ++i) {
        if (m.errorKind == "absolute") {
            out.push_back(finite(e[i]) ? std::abs(e[i]) : std::numeric_limits<double>::quiet_NaN());
        } else if (m.errorKind == "relative") {
            out.push_back(finite(y[i]) && finite(e[i]) ? std::abs(y[i] * e[i]) : std::numeric_limits<double>::quiet_NaN());
        }
    }
    return out;
}

ResData parseResFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        throw std::runtime_error(QString("Cannot open RES file: %1").arg(path).toStdString());
    }
    const QString text = QString::fromUtf8(file.readAll());

    static const QRegularExpression assignmentRe(
        R"(^\s*([A-Za-z][A-Za-z0-9_]*)\s*\([^\)]*idx[^\)]*\)\s*=\s*(.*?);\s*$)",
        QRegularExpression::MultilineOption);

    ResData result;
    result.path = QFileInfo(path).absoluteFilePath();

    auto it = assignmentRe.globalMatch(text);
    while (it.hasNext()) {
        const auto match = it.next();
        const QString name = match.captured(1).toUpper();
        const QVector<double> values = parseNumbers(match.captured(2));
        if (values.isEmpty()) {
            continue;
        }
        result.data[name].push_back(values);
        if (!result.meta.contains(name)) {
            result.meta.insert(name, {"relative", ""});
        }
    }

    if (result.data.contains("BURNUP")) {
        result.steps = result.data["BURNUP"].size();
    } else if (!result.data.isEmpty()) {
        for (const auto &rows : result.data) {
            result.steps = std::max(result.steps, static_cast<int>(rows.size()));
        }
    } else {
        throw std::runtime_error("No numeric Serpent result parameters were found.");
    }

    if (result.data.contains("ABS_KEFF")) {
        QVector<QVector<double>> rhoRows;
        for (const QVector<double> &row : result.data["ABS_KEFF"]) {
            if (row.isEmpty() || row[0] == 0.0) {
                rhoRows.push_back({std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()});
                continue;
            }
            const double kEff = row[0];
            const double relErr = row.size() > 1 ? row[1] : std::numeric_limits<double>::quiet_NaN();
            const double rhoPcm = (kEff - 1.0) / kEff * 1.0e5;
            double sigmaRho = std::numeric_limits<double>::quiet_NaN();
            if (finite(relErr)) {
                const double sigmaK = std::abs(kEff * relErr);
                sigmaRho = std::abs(sigmaK / (kEff * kEff) * 1.0e5);
            }
            rhoRows.push_back({rhoPcm, sigmaRho});
        }
        result.data["REACTIVITY_ABS_KEFF_PCM"] = rhoRows;
        result.meta["REACTIVITY_ABS_KEFF_PCM"] = {
            "absolute",
            "rho = (k_eff - 1) / k_eff, pcm; uncertainty column is absolute sigma in pcm",
        };
    }

    return result;
}

CleanSeries cleanSeries(const QVector<double> &x, const QVector<double> &y, const QVector<double> &yerr)
{
    CleanSeries out;
    const int count = std::min(static_cast<int>(x.size()), static_cast<int>(y.size()));
    for (int i = 0; i < count; ++i) {
        if (!finite(x[i]) || !finite(y[i])) {
            continue;
        }
        out.x.push_back(x[i]);
        out.y.push_back(y[i]);
        if (!yerr.isEmpty()) {
            const double e = i < yerr.size() && finite(yerr[i]) ? yerr[i] : 0.0;
            out.yerr.push_back(e);
        }
    }
    return out;
}

} // namespace serpent
