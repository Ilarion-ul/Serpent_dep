#include "GeometryModel.h"

#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>

namespace serpent {
namespace {

struct AxialDivision
{
    QString family;
    double startCm = 0.0;
    double endCm = 0.0;
    int subzones = 1;

    double stepCm() const { return (endCm - startCm) / static_cast<double>(subzones); }
    bool contains(double position) const { return position >= startCm && position <= endCm; }
    int indexAt(double position) const
    {
        if (position <= startCm) {
            return 1;
        }
        if (position >= endCm) {
            return subzones;
        }
        return static_cast<int>(std::floor((position - startCm) / stepCm())) + 1;
    }
    QVector<double> boundaries() const
    {
        QVector<double> out;
        out.reserve(subzones + 1);
        for (int i = 0; i <= subzones; ++i) {
            out.push_back(startCm + (endCm - startCm) * static_cast<double>(i) / static_cast<double>(subzones));
        }
        return out;
    }
};

AxialDivision brDivision(const GeometryConfig &config)
{
    return {"Br", config.brStartCm, config.brEndCm, std::max(1, config.brSubzones)};
}

AxialDivision igDivision(const GeometryConfig &config)
{
    return {"Ig", config.igStartCm, config.igEndCm, std::max(1, config.igSubzones)};
}

QVector<double> uniqueSortedEdges(QVector<double> edges, double startCm, double endCm)
{
    for (double &edge : edges) {
        edge = std::round(edge * 1.0e10) / 1.0e10;
    }
    std::sort(edges.begin(), edges.end());
    edges.erase(std::unique(edges.begin(), edges.end(), [](double a, double b) {
                    return std::abs(a - b) < 1.0e-9;
                }),
                edges.end());

    QVector<double> filtered;
    for (double edge : edges) {
        if (edge >= startCm - 1.0e-9 && edge <= endCm + 1.0e-9) {
            filtered.push_back(edge);
        }
    }
    return filtered;
}

QPair<QString, int> sourceForPosition(double position, const GeometryConfig &config)
{
    const auto ig = igDivision(config);
    if (ig.contains(position)) {
        return {ig.family, ig.indexAt(position)};
    }
    const auto br = brDivision(config);
    return {br.family, br.indexAt(position)};
}

int sourceMaterialIndex(const QString &family, int sourceAxialIndex, int radialLayer, const GeometryConfig &config)
{
    if (radialLayer < 1) {
        return sourceAxialIndex;
    }
    const int axialSubzones = family == "Ig" ? std::max(1, config.igSubzones) : std::max(1, config.brSubzones);
    return (radialLayer - 1) * axialSubzones + sourceAxialIndex;
}

} // namespace

QStringList GeometryConfig::sectionOrder() const
{
    QStringList sections;
    for (int layer = 1; layer <= std::max(1, icRadialSubzones); ++layer) {
        sections.push_back(QString("IC%1").arg(layer));
    }
    sections.push_back("OC");
    return sections;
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
    const auto br = brDivision(config);
    const auto ig = igDivision(config);
    const QVector<double> brEdges = br.boundaries();
    const QVector<double> igEdges = ig.boundaries();

    const double startCm = std::min(config.brStartCm, config.brEndCm);
    const double endCm = std::max(config.brStartCm, config.brEndCm);
    const double igStart = std::max(std::min(config.igStartCm, config.igEndCm), startCm);
    const double igEnd = std::min(std::max(config.igStartCm, config.igEndCm), endCm);

    if (igEnd <= igStart) {
        return uniqueSortedEdges(brEdges, startCm, endCm);
    }

    QVector<double> edges;
    edges.push_back(startCm);
    for (double edge : brEdges) {
        if (edge > startCm && edge < igStart) {
            edges.push_back(edge);
        }
    }
    edges.push_back(igStart);
    for (double edge : igEdges) {
        if (edge > igStart && edge < igEnd) {
            edges.push_back(edge);
        }
    }
    edges.push_back(igEnd);
    for (double edge : brEdges) {
        if (edge > igEnd && edge < endCm) {
            edges.push_back(edge);
        }
    }
    edges.push_back(endCm);
    return uniqueSortedEdges(edges, startCm, endCm);
}

QMap<QString, QVector<GeometrySlot>> buildGeometrySlots(const DepFile &depFile, const GeometryConfig &config)
{
    QMap<QString, QMap<QString, QMap<int, QString>>> available;
    for (const QString &ring : {"IC", "OC"}) {
        available[ring]["Br"] = {};
        available[ring]["Ig"] = {};
    }

    for (const MaterialRecord &material : depFile.materials) {
        const QString ring = material.key.ring;
        const QString family = material.key.family;
        if (!available.contains(ring) || !available[ring].contains(family)) {
            continue;
        }
        available[ring][family][material.key.axialIndex] = material.key.label();
    }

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
            const auto source = sourceForPosition(center, config);
            const int materialIndex = sourceMaterialIndex(source.first, source.second, radialLayer, config);
            const QString materialName = available.value(ring).value(source.first).value(materialIndex);

            sectionSlots.push_back({
                section,
                ring,
                radialLayer,
                i + 1,
                source.first,
                source.second,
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
