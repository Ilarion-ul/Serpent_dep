#include "GeometryModel.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>

namespace serpent {
namespace {

constexpr double edgeEpsilon = 1.0e-9;

double normalizedStart(double a, double b)
{
    return std::min(a, b);
}

double normalizedEnd(double a, double b)
{
    return std::max(a, b);
}

QString formatCm(double value)
{
    return QString::number(value, 'f', 6);
}

MaterialDivision makeDivision(const QString &family, const QString &ring, int subzones, double startCm, double endCm)
{
    MaterialDivision division;
    division.family = family;
    division.ring = ring.toUpper();
    division.subzones = std::max(1, subzones);
    division.startCm = normalizedStart(startCm, endCm);
    division.endCm = normalizedEnd(startCm, endCm);
    division.materialBase = QString("%1_fuel_%2").arg(division.family, division.ring);
    return division;
}

QVector<MaterialDivision> legacyDivisions(const GeometryConfig &config)
{
    QVector<MaterialDivision> divisions;
    for (const QString &ring : {"IC", "OC"}) {
        divisions.push_back(makeDivision("Br", ring, config.brSubzones, config.brStartCm, config.brEndCm));
        divisions.push_back(makeDivision("Ig", ring, config.igSubzones, config.igStartCm, config.igEndCm));
    }
    return divisions;
}

QVector<MaterialDivision> effectiveDivisions(const GeometryConfig &config)
{
    return config.divisions.isEmpty() ? legacyDivisions(config) : config.divisions;
}

QVector<double> uniqueSortedEdges(QVector<double> edges, double startCm, double endCm)
{
    for (double &edge : edges) {
        edge = std::round(edge * 1.0e10) / 1.0e10;
    }
    std::sort(edges.begin(), edges.end());
    edges.erase(std::unique(edges.begin(), edges.end(), [](double a, double b) {
                    return std::abs(a - b) < edgeEpsilon;
                }),
                edges.end());

    QVector<double> filtered;
    for (double edge : edges) {
        if (edge >= startCm - edgeEpsilon && edge <= endCm + edgeEpsilon) {
            filtered.push_back(edge);
        }
    }
    return filtered;
}

const MaterialDivision *bestDivisionAt(const QVector<MaterialDivision> &divisions, double position, const QString &ring)
{
    const MaterialDivision *best = nullptr;
    double bestSpan = std::numeric_limits<double>::infinity();
    for (const MaterialDivision &division : divisions) {
        if (!ring.isEmpty() && division.ring != ring) {
            continue;
        }
        if (!division.contains(position)) {
            continue;
        }

        const double span = std::abs(division.endCm - division.startCm);
        if (!best || span < bestSpan - edgeEpsilon) {
            best = &division;
            bestSpan = span;
        }
    }
    return best;
}

QStringList ringsForDivisions(const QVector<MaterialDivision> &divisions)
{
    QStringList rings;
    for (const MaterialDivision &division : divisions) {
        if (!rings.contains(division.ring)) {
            rings.push_back(division.ring);
        }
    }
    if (rings.isEmpty()) {
        rings = {"IC", "OC"};
    }
    return rings;
}

int mappedMaterialIndex(const MaterialDivision &division,
                        int sourceAxialIndex,
                        int radialLayer,
                        const QMap<int, QString> &availableForDivision)
{
    if (radialLayer > 1) {
        const int radialIndex = (radialLayer - 1) * std::max(1, division.subzones) + sourceAxialIndex;
        if (availableForDivision.contains(radialIndex)) {
            return radialIndex;
        }
    }
    return sourceAxialIndex;
}

bool parseDivisionLine(const QString &rawLine, MaterialDivision *division, QString *error)
{
    QString line = rawLine.trimmed();
    const int hashComment = line.indexOf('#');
    if (hashComment >= 0) {
        line = line.left(hashComment).trimmed();
    }
    const int percentComment = line.indexOf('%');
    if (percentComment >= 0) {
        line = line.left(percentComment).trimmed();
    }
    if (line.isEmpty()) {
        return true;
    }

    const QStringList tokens = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    if (tokens.isEmpty()) {
        return true;
    }

    QString materialBase;
    QString subzoneToken;
    QString startToken;
    QString endToken;

    if (tokens.first().compare("div", Qt::CaseInsensitive) == 0) {
        if (tokens.size() < 8) {
            if (error) {
                *error = QString("Invalid geometry line: %1").arg(rawLine);
            }
            return false;
        }
        materialBase = tokens.value(1);
        int subzIndex = -1;
        for (int i = 0; i < tokens.size(); ++i) {
            if (tokens[i].compare("subz", Qt::CaseInsensitive) == 0) {
                subzIndex = i;
                break;
            }
        }
        if (subzIndex < 0 || subzIndex + 3 >= tokens.size()) {
            if (error) {
                *error = QString("Geometry line must contain 'subz N start end': %1").arg(rawLine);
            }
            return false;
        }
        subzoneToken = tokens.value(subzIndex + 1);
        startToken = tokens.value(subzIndex + 2);
        endToken = tokens.value(subzIndex + 3);
    } else {
        if (tokens.size() < 4) {
            if (error) {
                *error = QString("Invalid geometry line: %1").arg(rawLine);
            }
            return false;
        }
        materialBase = tokens.value(0);
        subzoneToken = tokens.value(1);
        startToken = tokens.value(2);
        endToken = tokens.value(3);
    }

    static const QRegularExpression materialBaseRe(
        R"(^(.+)_fuel_(IC|OC)$)",
        QRegularExpression::CaseInsensitiveOption);
    const auto materialMatch = materialBaseRe.match(materialBase);
    if (!materialMatch.hasMatch()) {
        if (error) {
            *error = QString("Material name must look like '<family>_fuel_IC' or '<family>_fuel_OC': %1").arg(materialBase);
        }
        return false;
    }

    bool subzonesOk = false;
    bool startOk = false;
    bool endOk = false;
    const int subzones = subzoneToken.toInt(&subzonesOk);
    const double startCm = startToken.toDouble(&startOk);
    const double endCm = endToken.toDouble(&endOk);
    if (!subzonesOk || subzones <= 0 || !startOk || !endOk || std::abs(endCm - startCm) < edgeEpsilon) {
        if (error) {
            *error = QString("Invalid subzone count or bounds in geometry line: %1").arg(rawLine);
        }
        return false;
    }

    if (division) {
        *division = makeDivision(materialMatch.captured(1), materialMatch.captured(2), subzones, startCm, endCm);
    }
    return true;
}

} // namespace

double MaterialDivision::stepCm() const
{
    return (endCm - startCm) / static_cast<double>(std::max(1, subzones));
}

bool MaterialDivision::contains(double position) const
{
    return position >= startCm - edgeEpsilon && position <= endCm + edgeEpsilon;
}

int MaterialDivision::indexAt(double position) const
{
    if (position <= startCm) {
        return 1;
    }
    if (position >= endCm) {
        return std::max(1, subzones);
    }
    return static_cast<int>(std::floor((position - startCm) / stepCm())) + 1;
}

QVector<double> MaterialDivision::boundaries() const
{
    QVector<double> out;
    const int safeSubzones = std::max(1, subzones);
    out.reserve(safeSubzones + 1);
    for (int i = 0; i <= safeSubzones; ++i) {
        out.push_back(startCm + (endCm - startCm) * static_cast<double>(i) / static_cast<double>(safeSubzones));
    }
    return out;
}

QString MaterialDivision::materialName(int axialIndex) const
{
    return QString("%1z%2").arg(materialBase).arg(axialIndex);
}

QStringList GeometryConfig::sectionOrder() const
{
    QStringList sections;
    for (int layer = 1; layer <= std::max(1, icRadialSubzones); ++layer) {
        sections.push_back(QString("IC%1").arg(layer));
    }
    sections.push_back("OC");
    return sections;
}

QString legacyGeometryDescription(const GeometryConfig &config)
{
    return QString("div Br_fuel_IC sep 0 subz %1 %2 %3\n"
                   "div Br_fuel_OC sep 0 subz %1 %2 %3\n"
                   "div Ig_fuel_IC sep 0 subz %4 %5 %6\n"
                   "div Ig_fuel_OC sep 0 subz %4 %5 %6")
        .arg(std::max(1, config.brSubzones))
        .arg(formatCm(config.brStartCm))
        .arg(formatCm(config.brEndCm))
        .arg(std::max(1, config.igSubzones))
        .arg(formatCm(config.igStartCm))
        .arg(formatCm(config.igEndCm));
}

QString g1G7GeometryDescription()
{
    return QStringLiteral(
        "div G1_fuel_IC sep 0 subz 38 151.740000 345.854286\n"
        "div G1_fuel_OC sep 0 subz 38 151.740000 345.854286\n"
        "div G2_fuel_IC sep 0 subz 3 345.854286 389.530000\n"
        "div G2_fuel_OC sep 0 subz 3 345.854286 389.530000\n"
        "div G3_fuel_IC sep 0 subz 8 389.530000 405.600000\n"
        "div G3_fuel_OC sep 0 subz 8 389.530000 405.600000\n"
        "div G4_fuel_IC sep 0 subz 7 405.600000 441.650000\n"
        "div G4_fuel_OC sep 0 subz 7 405.600000 441.650000\n"
        "div G5_fuel_IC sep 0 subz 8 441.650000 457.720000\n"
        "div G5_fuel_OC sep 0 subz 8 441.650000 457.720000\n"
        "div G6_fuel_IC sep 0 subz 3 457.720000 501.395714\n"
        "div G6_fuel_OC sep 0 subz 3 457.720000 501.395714\n"
        "div G7_fuel_IC sep 0 subz 38 501.395714 695.260000\n"
        "div G7_fuel_OC sep 0 subz 38 501.395714 695.260000");
}

QVector<MaterialDivision> parseGeometryDescription(const QString &text, QString *error)
{
    QVector<MaterialDivision> divisions;
    if (error) {
        error->clear();
    }

    const QStringList lines = text.split(QRegularExpression("[\r\n]+"));
    for (const QString &line : lines) {
        MaterialDivision division;
        QString lineError;
        if (!parseDivisionLine(line, &division, &lineError)) {
            if (error) {
                *error = lineError;
            }
            return {};
        }
        if (!division.materialBase.isEmpty()) {
            divisions.push_back(division);
        }
    }

    std::sort(divisions.begin(), divisions.end(), [](const MaterialDivision &a, const MaterialDivision &b) {
        if (std::abs(a.startCm - b.startCm) > edgeEpsilon) {
            return a.startCm < b.startCm;
        }
        if (std::abs(a.endCm - b.endCm) > edgeEpsilon) {
            return a.endCm < b.endCm;
        }
        if (a.family != b.family) {
            return a.family < b.family;
        }
        return a.ring < b.ring;
    });
    return divisions;
}

double CubeData::value(int section, int axial, int time) const
{
    const int idx = (section * axialCount + axial) * timeCount + time;
    if (idx < 0 || idx >= values.size()) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return values[idx];
}

void CubeData::setValue(int section, int axial, int time, double value)
{
    const int idx = (section * axialCount + axial) * timeCount + time;
    if (idx >= 0 && idx < values.size()) {
        values[idx] = value;
    }
}

QVector<double> globalAxialEdges(const GeometryConfig &config)
{
    const QVector<MaterialDivision> divisions = effectiveDivisions(config);
    if (divisions.isEmpty()) {
        return {};
    }

    double startCm = std::numeric_limits<double>::infinity();
    double endCm = -std::numeric_limits<double>::infinity();
    QVector<double> coarseEdges;
    for (const MaterialDivision &division : divisions) {
        startCm = std::min(startCm, division.startCm);
        endCm = std::max(endCm, division.endCm);
        coarseEdges.push_back(division.startCm);
        coarseEdges.push_back(division.endCm);
    }
    coarseEdges = uniqueSortedEdges(coarseEdges, startCm, endCm);

    QVector<double> edges;
    edges.push_back(startCm);
    const QStringList rings = ringsForDivisions(divisions);
    for (int i = 0; i + 1 < coarseEdges.size(); ++i) {
        const double segmentStart = coarseEdges[i];
        const double segmentEnd = coarseEdges[i + 1];
        if (segmentEnd <= segmentStart + edgeEpsilon) {
            continue;
        }
        const double center = 0.5 * (segmentStart + segmentEnd);
        for (const QString &ring : rings) {
            const MaterialDivision *division = bestDivisionAt(divisions, center, ring);
            if (!division) {
                continue;
            }
            for (double edge : division->boundaries()) {
                if (edge >= segmentStart - edgeEpsilon && edge <= segmentEnd + edgeEpsilon) {
                    edges.push_back(edge);
                }
            }
        }
    }
    edges.push_back(endCm);
    return uniqueSortedEdges(edges, startCm, endCm);
}

QMap<QString, QVector<GeometrySlot>> buildGeometrySlots(const DepFile &depFile, const GeometryConfig &config)
{
    QMap<QString, QMap<QString, QMap<int, QString>>> available;
    for (const MaterialRecord &material : depFile.materials) {
        const QString ring = material.key.ring.toUpper();
        const QString family = material.key.family;
        if (ring.isEmpty() || family.isEmpty() || material.key.axialIndex <= 0) {
            continue;
        }
        available[ring][family][material.key.axialIndex] = material.key.label();
    }

    const QVector<MaterialDivision> divisions = effectiveDivisions(config);
    const QVector<double> edges = globalAxialEdges(config);
    QMap<QString, QVector<GeometrySlot>> slotMap;
    for (const QString &section : config.sectionOrder()) {
        QVector<GeometrySlot> sectionSlots;
        const QString ring = section == "OC" ? "OC" : "IC";
        const int radialLayer = ring == "OC" ? -1 : section.mid(2).toInt();

        for (int i = 0; i + 1 < edges.size(); ++i) {
            const double start = edges[i];
            const double end = edges[i + 1];
            const double center = 0.5 * (start + end);
            const MaterialDivision *division = bestDivisionAt(divisions, center, ring);

            int sourceAxialIndex = 0;
            int materialIndex = 0;
            QString sourceFamily;
            QString materialName;
            if (division) {
                sourceFamily = division->family;
                sourceAxialIndex = division->indexAt(center);
                const QMap<int, QString> availableForDivision = available.value(ring).value(division->family);
                materialIndex = mappedMaterialIndex(*division, sourceAxialIndex, radialLayer, availableForDivision);
                materialName = availableForDivision.value(materialIndex);
            }

            sectionSlots.push_back({
                section,
                ring,
                radialLayer,
                i + 1,
                sourceFamily,
                sourceAxialIndex,
                materialIndex,
                materialName,
                start,
                end,
            });
        }
        slotMap.insert(section, sectionSlots);
    }
    return slotMap;
}

CubeData buildGeometryCube(const DepFile &depFile, const QString &parameter, int targetZai, const GeometryConfig &config)
{
    const auto slotMap = buildGeometrySlots(depFile, config);
    CubeData cube;
    cube.sections = config.sectionOrder();
    cube.sectionCount = cube.sections.size();
    cube.axialCount = 0;
    cube.timeCount = depFile.days.size();
    for (const QString &section : cube.sections) {
        cube.axialCount = std::max(cube.axialCount, static_cast<int>(slotMap.value(section).size()));
    }

    if (cube.sectionCount == 0 || cube.axialCount == 0 || cube.timeCount == 0) {
        return cube;
    }

    cube.values.fill(std::numeric_limits<double>::quiet_NaN(), cube.sectionCount * cube.axialCount * cube.timeCount);
    cube.axialPositions.fill(std::numeric_limits<double>::quiet_NaN(), cube.axialCount);

    for (int s = 0; s < cube.sections.size(); ++s) {
        const QVector<GeometrySlot> sectionSlots = slotMap.value(cube.sections[s]);
        for (int a = 0; a < sectionSlots.size(); ++a) {
            const GeometrySlot &slot = sectionSlots[a];
            cube.axialPositions[a] = slot.centerCm();
            if (slot.materialName.isEmpty()) {
                continue;
            }
            const QVector<double> series = depFile.extractSeries(slot.materialName, parameter, targetZai);
            const int count = std::min(static_cast<int>(series.size()), cube.timeCount);
            for (int t = 0; t < count; ++t) {
                cube.setValue(s, a, t, series[t]);
            }
        }
    }
    return cube;
}

QPair<QVector<double>, GeometrySlot> extractSlotHistory(const DepFile &depFile,
                                                        const QString &parameter,
                                                        int targetZai,
                                                        const GeometryConfig &config,
                                                        const QString &section,
                                                        int globalAxialIndex)
{
    const auto slotMap = buildGeometrySlots(depFile, config);
    for (const GeometrySlot &slot : slotMap.value(section)) {
        if (slot.globalAxialIndex == globalAxialIndex) {
            if (slot.materialName.isEmpty()) {
                return {QVector<double>(depFile.days.size(), 0.0), slot};
            }
            return {depFile.extractSeries(slot.materialName, parameter, targetZai), slot};
        }
    }
    return {QVector<double>(depFile.days.size(), 0.0), {}};
}

QVector<double> longitudinalSnapshot(const CubeData &cube, const GeometryConfig &config, int timeIndex, int *rows, int *cols)
{
    const int radialLayers = std::max(1, config.icRadialSubzones);
    const int rowCount = 2 * radialLayers + 1;
    const int colCount = cube.axialCount;
    if (rows) {
        *rows = rowCount;
    }
    if (cols) {
        *cols = colCount;
    }

    QVector<double> out(rowCount * colCount, std::numeric_limits<double>::quiet_NaN());
    if (cube.isEmpty()) {
        return out;
    }

    const int safeTime = std::max(0, std::min(timeIndex, cube.timeCount - 1));
    const int ocIndex = cube.sections.indexOf("OC");
    if (ocIndex >= 0) {
        for (int a = 0; a < colCount; ++a) {
            const double value = cube.value(ocIndex, a, safeTime);
            out[a] = value;
            out[(rowCount - 1) * colCount + a] = value;
        }
    }

    for (int layer = 1; layer <= radialLayers; ++layer) {
        const int sectionIndex = cube.sections.indexOf(QString("IC%1").arg(layer));
        if (sectionIndex < 0) {
            continue;
        }
        for (int a = 0; a < colCount; ++a) {
            const double value = cube.value(sectionIndex, a, safeTime);
            if (layer == 1) {
                out[radialLayers * colCount + a] = value;
            } else {
                const int lowerRow = radialLayers - layer + 1;
                const int upperRow = radialLayers + layer - 1;
                out[lowerRow * colCount + a] = value;
                out[upperRow * colCount + a] = value;
            }
        }
    }
    return out;
}

QStringList radialRowLabels(const GeometryConfig &config)
{
    const int radialLayers = std::max(1, config.icRadialSubzones);
    QStringList labels;
    labels.push_back("OC");
    for (int layer = radialLayers; layer > 1; --layer) {
        labels.push_back(QString("IC%1").arg(layer));
    }
    labels.push_back("IC1");
    for (int layer = 2; layer <= radialLayers; ++layer) {
        labels.push_back(QString("IC%1").arg(layer));
    }
    labels.push_back("OC");
    return labels;
}

QVector<double> radialYEdges(const GeometryConfig &config)
{
    const int radialLayers = std::max(1, config.icRadialSubzones);
    const double radialStep = std::max(1.0, config.innerCoreRadiusCm) / static_cast<double>(radialLayers);
    QVector<double> edges;
    edges.push_back(0.0);
    edges.push_back(std::max(1.0, config.outerCoreThicknessCm));
    for (int layer = radialLayers; layer > 1; --layer) {
        Q_UNUSED(layer);
        edges.push_back(edges.back() + radialStep);
    }
    edges.push_back(edges.back() + 2.0 * radialStep);
    for (int layer = 2; layer <= radialLayers; ++layer) {
        Q_UNUSED(layer);
        edges.push_back(edges.back() + radialStep);
    }
    edges.push_back(edges.back() + std::max(1.0, config.outerCoreThicknessCm));
    return edges;
}

} // namespace serpent
