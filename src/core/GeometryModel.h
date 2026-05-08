#pragma once

#include "DepParser.h"

#include <QMap>
#include <QString>
#include <QVector>

namespace serpent {

struct MaterialDivision
{
    QString materialBase;
    QString family;
    QString ring;
    int subzones = 1;
    double startCm = 0.0;
    double endCm = 0.0;

    double stepCm() const;
    bool contains(double position) const;
    int indexAt(double position) const;
    QVector<double> boundaries() const;
    QString materialName(int axialIndex) const;
};

struct GeometryConfig
{
    double brStartCm = 151.74;
    double brEndCm = 695.26;
    int brSubzones = 112;
    double igStartCm = 405.6;
    double igEndCm = 441.65;
    int igSubzones = 8;
    int icRadialSubzones = 1;
    double innerCoreRadiusCm = 169.0;
    double outerCoreThicknessCm = 80.0;
    QVector<MaterialDivision> divisions;

    QStringList sectionOrder() const;
};

struct GeometrySlot
{
    QString section;
    QString ring;
    int radialLayer = -1;
    int globalAxialIndex = 0;
    QString sourceFamily;
    int sourceAxialIndex = 0;
    int sourceMaterialIndex = 0;
    QString materialName;
    double startCm = 0.0;
    double endCm = 0.0;

    double centerCm() const { return 0.5 * (startCm + endCm); }
};

struct CubeData
{
    QVector<double> values;
    QVector<double> axialPositions;
    QStringList sections;
    int sectionCount = 0;
    int axialCount = 0;
    int timeCount = 0;

    bool isEmpty() const { return values.isEmpty() || sectionCount == 0 || axialCount == 0 || timeCount == 0; }
    double value(int section, int axial, int time) const;
    void setValue(int section, int axial, int time, double value);
};

QString legacyGeometryDescription(const GeometryConfig &config);
QString g1G7GeometryDescription();
QVector<MaterialDivision> parseGeometryDescription(const QString &text, QString *error = nullptr);
QVector<double> globalAxialEdges(const GeometryConfig &config);
QMap<QString, QVector<GeometrySlot>> buildGeometrySlots(const DepFile &depFile, const GeometryConfig &config);
CubeData buildGeometryCube(const DepFile &depFile, const QString &parameter, int targetZai, const GeometryConfig &config);
QPair<QVector<double>, GeometrySlot> extractSlotHistory(const DepFile &depFile,
                                                        const QString &parameter,
                                                        int targetZai,
                                                        const GeometryConfig &config,
                                                        const QString &section,
                                                        int globalAxialIndex);
QVector<double> longitudinalSnapshot(const CubeData &cube, const GeometryConfig &config, int timeIndex, int *rows, int *cols);
QStringList radialRowLabels(const GeometryConfig &config);
QVector<double> radialYEdges(const GeometryConfig &config);

} // namespace serpent
