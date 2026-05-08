#pragma once

#include "core/ResParser.h"
#include "core/SerpentCase.h"

#include <QWidget>

#include <functional>
#include <optional>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
QT_END_NAMESPACE

class QChartView;

class ResTab : public QWidget
{
public:
    explicit ResTab(QWidget *parent = nullptr);
    void setCaseFiles(const QString &depA, const QString &resA, const QString &depB, const QString &resB, bool reload);
    void setFilesChangedCallback(std::function<void(const QString &, const QString &, const QString &, const QString &)> callback);

private:
    void buildUi();
    bool browseFile(QLineEdit *target);
    void autofillPair(QLineEdit *depEdit, QLineEdit *resEdit);
    void autofillResFromDep(QLineEdit *depEdit, QLineEdit *resEdit);
    void autofillDepFromRes(QLineEdit *depEdit, QLineEdit *resEdit);
    void saveUnifiedEvolution(QLineEdit *depEdit, QLineEdit *resEdit, const QString &label);
    void loadCases();
    void updateVariableList();
    void updateXComponents();
    void updateYComponents();
    void plotSelected();
    void exportCsv();
    void saveImage();
    QString columnLabel(const QString &variable, int index) const;
    int selectedColumn(const QComboBox *combo) const;

    QLineEdit *m_fileEdit = nullptr;
    QLineEdit *m_depAEdit = nullptr;
    QLineEdit *m_resAEdit = nullptr;
    QLineEdit *m_depBEdit = nullptr;
    QLineEdit *m_resBEdit = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QComboBox *m_xAxisCombo = nullptr;
    QComboBox *m_xColumnCombo = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QListWidget *m_variableList = nullptr;
    QComboBox *m_yColumnCombo = nullptr;
    QCheckBox *m_errorBarsCheck = nullptr;
    QCheckBox *m_gridCheck = nullptr;
    QCheckBox *m_logYCheck = nullptr;
    QLabel *m_statusLabel = nullptr;
    QChartView *m_chartView = nullptr;

    std::optional<serpent::SerpentCase> m_caseA;
    std::optional<serpent::SerpentCase> m_caseB;
    serpent::CleanSeries m_current;
    std::function<void(const QString &, const QString &, const QString &, const QString &)> m_filesChangedCallback;
    bool m_suppressFileNotification = false;
};
