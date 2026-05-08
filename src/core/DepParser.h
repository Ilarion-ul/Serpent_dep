#pragma once

#include <QHash>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

namespace serpent {

struct MaterialKey
{
    QString family;
    QString ring;
    int axialIndex = 0;

    QString label() const;
};

struct MaterialRecord
{
    MaterialKey key;
    QHash<QString, QVector<double>> arrays;
};

struct DepFile
{
    QString path;
    QVector<double> days;
    QVector<int> zai;
    QHash<int, QString> isotopeNames;
    QMap<QString, MaterialRecord> materials;

    QStringList materialNames() const;
    QStringList availableParams() const;
    QString isotopeLabel(int zaiValue) const;
    QList<QPair<QString, int>> availableIsotopes() const;
    QVector<double> extractSeries(const QString &materialName, const QString &parameter, int targetZai) const;
};

QStringList knownDepParams();
DepFile parseDepFile(const QString &path);
QString depSummary(const DepFile &file);

} // namespace serpent
