#pragma once

#include <QMainWindow>

class DepTab;
class ResTab;

class MainWindow : public QMainWindow
{
public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    DepTab *m_depTab = nullptr;
    ResTab *m_resTab = nullptr;
    bool m_syncingTabs = false;
};
