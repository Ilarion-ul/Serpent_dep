#include "MainWindow.h"
#include "core/DepParser.h"
#include "core/GeometryModel.h"
#include "core/ResParser.h"
#include "core/SerpentCase.h"
#include "core/UnifiedEvolution.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QTextStream>

#include <iostream>

namespace {

int runSelfTest(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);

    QString depPath = QDir::current().absoluteFilePath("data/DEP/RUN_STEP25_CURRENT_BURN_dep.m");
    if (!QFileInfo::exists(depPath)) {
        depPath = QDir::current().absoluteFilePath("data/02.05_RUN_dep.m");
    }
    if (!QFileInfo::exists(depPath)) {
        depPath = QDir::current().absoluteFilePath("../Dep_viz/30.04_RUN_dep.m");
    }
    if (!QFileInfo::exists(depPath)) {
        out << "DEP sample not found: " << depPath << "\n";
        return 2;
    }

    const serpent::DepFile dep = serpent::parseDepFile(depPath);
    out << "DEP ok: days=" << dep.days.size()
        << ", isotopes=" << dep.zai.size()
        << ", materials=" << dep.materials.size()
        << ", params=" << dep.availableParams().join("|") << "\n";

    QString geometryError;
    serpent::GeometryConfig geometryConfig;
    geometryConfig.icRadialSubzones = 1;
    geometryConfig.divisions = serpent::parseGeometryDescription(serpent::g1G7GeometryDescription(), &geometryError);
    if (geometryConfig.divisions.isEmpty()) {
        out << "Geometry parse failed: " << geometryError << "\n";
        return 3;
    }
    out << "Geometry ok: divisions=" << geometryConfig.divisions.size()
        << ", axial edges=" << serpent::globalAxialEdges(geometryConfig).size() << "\n";

    QString resPath = QDir::current().absoluteFilePath("data/RES/RUN_STEP25_CURRENT_BURN_res.m");
    if (!QFileInfo::exists(resPath)) {
        resPath = QDir::current().absoluteFilePath("data/02.05_RUN_res.m");
    }
    QTemporaryFile resFile;
    if (!QFileInfo::exists(resPath)) {
        if (!resFile.open()) {
            out << "Cannot create temporary RES file.\n";
            return 4;
        }
        QTextStream resOut(&resFile);
        resOut << "BURNUP(idx, [1: 2]) = [ 0.0 0.0 ];\n";
        resOut << "BURNUP(idx, [1: 2]) = [ 1.0 0.0 ];\n";
        resOut << "ABS_KEFF(idx, [1: 2]) = [ 1.01000 0.00020 ];\n";
        resOut << "ABS_KEFF(idx, [1: 2]) = [ 1.02000 0.00020 ];\n";
        resOut.flush();
        resPath = resFile.fileName();
    }

    const serpent::ResData res = serpent::parseResFile(resPath);
    out << "RES ok: steps=" << res.steps
        << ", variables=" << res.variablesForCurrentSteps().join("|")
        << ", rho0=" << res.column("REACTIVITY_ABS_KEFF_PCM", 0).value(0) << "\n";

    const QString siblingResPath = QDir::current().absoluteFilePath("data/RES/RUN_res.m");
    if (QFileInfo::exists(siblingResPath)) {
        const serpent::ResData siblingRes = serpent::parseResFile(siblingResPath);
        out << "Sibling RES ok: steps=" << siblingRes.steps
            << ", paired DEP=" << serpent::pairedDepPath(siblingResPath) << "\n";
    }

    QTemporaryFile unifiedFile;
    if (!unifiedFile.open()) {
        out << "Cannot create temporary unified evolution file.\n";
        return 5;
    }
    const QString unifiedPath = unifiedFile.fileName();
    unifiedFile.close();
    const serpent::SerpentCase selfTestCase = serpent::loadCase(depPath, resPath, "Self test");
    serpent::saveUnifiedEvolutionFile(selfTestCase, unifiedPath);
    out << "Unified evolution ok: bytes=" << QFileInfo(unifiedPath).size() << "\n";

    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == "--self-test") {
            return runSelfTest(argc, argv);
        }
    }

    QApplication app(argc, argv);
    QApplication::setApplicationName("Serpent Unified Analyzer");
    QApplication::setOrganizationName("Master Thesis");

    MainWindow window;
    window.resize(1500, 920);
    window.show();

    return app.exec();
}
