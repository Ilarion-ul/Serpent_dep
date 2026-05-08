#include "MainWindow.h"

#include "widgets/DepTab.h"
#include "widgets/ResTab.h"

#include <QTabWidget>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("Serpent Unified Analyzer");

    auto *tabs = new QTabWidget(this);
    m_depTab = new DepTab(tabs);
    m_resTab = new ResTab(tabs);
    tabs->addTab(m_depTab, "DEP depletion");
    tabs->addTab(m_resTab, "RES global parameters");
    setCentralWidget(tabs);

    m_depTab->setFilesChangedCallback([this](const QString &depA, const QString &resA, const QString &depB, const QString &resB) {
        if (m_syncingTabs) {
            return;
        }
        m_syncingTabs = true;
        m_resTab->setCaseFiles(depA, resA, depB, resB, true);
        m_syncingTabs = false;
    });
    m_resTab->setFilesChangedCallback([this](const QString &depA, const QString &resA, const QString &depB, const QString &resB) {
        if (m_syncingTabs) {
            return;
        }
        m_syncingTabs = true;
        m_depTab->setCaseFiles(depA, resA, depB, resB, true);
        m_syncingTabs = false;
    });
}
