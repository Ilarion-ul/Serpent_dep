#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

namespace serpent {

struct SeriesMeta
{
    QString errorKind = "relative";
    QString description;
};

struct ResData
{
    QString path;
    QHash<QString, QVector<QVector<double>>> data;
    QHash<QString, SeriesMeta> meta;
    int steps = 0;

    QStringList variablesForCurrentSteps() const;
    int maxColumns(const QString &variable) const;
    QVector<double> column(const QString &variable, int index) const;
    QVector<int> defaultValueColumns(const QString &variable) const;
    QVector<double> errorForColumn(const QString &variable, int valueColumn) const;
};

struct CleanSeries
{
    QVector<double> x;
    QVector<double> y;
    QVector<double> yerr;
};

ResData parseResFile(const QString &path);
CleanSeries cleanSeries(const QVector<double> &x, const QVector<double> &y, const QVector<double> &yerr = {});

} // namespace serpent
