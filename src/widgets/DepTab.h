#pragma once

#include "core/DepParser.h"
#include "core/GeometryModel.h"
#include "core/ResParser.h"

#include <QWidget>

#include <functional>
#include <optional>

class QPixmap;

QT_BEGIN_NAMESPACE
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QSpinBox;
class QSplitter;
class QTableWidget;
class QTextEdit;
class QTimer;
QT_END_NAMESPACE

class QChartView;

class HeatmapWidget;

class DepTab : public QWidget
{
public:
    explicit DepTab(QWidget *parent = nullptr);
    void setCaseFiles(const QString &depA, const QString &resA, const QString &depB, const QString &resB, bool reload);
    void setFilesChangedCallback(std::function<void(const QString &, const QString &, const QString &, const QString &)> callback);

private:
    void buildUi();
    bool browseFile(QLineEdit *target);
    void autofillPair(QLineEdit *depEdit, QLineEdit *resEdit);
    void autofillResFromDep(QLineEdit *depEdit, QLineEdit *resEdit);
    void autofillDepFromRes(QLineEdit *depEdit, QLineEdit *resEdit);
    void saveUnifiedEvolution(QLineEdit *depEdit, QLineEdit *resEdit, const QString &label);
    void editFileSettings();
    void editGeometrySettings();
    void editGradientSettings();
    void editChartSettings();
    void editAnimationLayoutSettings();
    void loadFiles();
    void toggleAnimation();
    void advanceAnimation();
    void exportAnimation();
    int renderAnimationFrames(const QString &dir, const QString &prefix);
    void applyAnimationLayout();
    QPixmap grabAnimationExportFrame();
    void refreshOptions();
    void refreshViews();
    void refreshSummary();
    void refreshSnapshot();
    void refreshProfiles();
    void refreshHistory();
    void refreshMapping();
    void refreshAnimationResOptions();
    void refreshAnimationResColumns();
    void refreshAnimationResChart();
    void chooseGradientColor(int stopIndex);
    void updateGradientButtonStyles();
    QVector<QPair<double, QColor>> gradientStops() const;
    QString animationResColumnLabel(const QString &variable, int index) const;
    int selectedAnimationResColumn() const;
    serpent::GeometryConfig geometryConfig() const;
    std::optional<QPair<double, double>> profileYRange(const serpent::CubeData &cube, int timeIndex) const;
    int selectedZai() const;
    QString timeLabel(int index) const;
    static QPair<double, double> finiteRange(const QVector<double> &values, double fallbackMin = 0.0, double fallbackMax = 1.0);

    QLineEdit *m_fileAEdit = nullptr;
    QLineEdit *m_resAEdit = nullptr;
    QLineEdit *m_fileBEdit = nullptr;
    QLineEdit *m_resBEdit = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QComboBox *m_parameterCombo = nullptr;
    QComboBox *m_isotopeCombo = nullptr;
    QSlider *m_timeSlider = nullptr;
    QLabel *m_timeLabel = nullptr;
    QCheckBox *m_showGridCheck = nullptr;
    QCheckBox *m_fixedScaleCheck = nullptr;
    QDoubleSpinBox *m_scaleMinSpin = nullptr;
    QDoubleSpinBox *m_scaleMaxSpin = nullptr;
    QDoubleSpinBox *m_diffLimitSpin = nullptr;
    QComboBox *m_gradientModeCombo = nullptr;
    QDoubleSpinBox *m_gradientLowSpin = nullptr;
    QDoubleSpinBox *m_gradientMidSpin = nullptr;
    QDoubleSpinBox *m_gradientHighSpin = nullptr;
    QPushButton *m_gradientLowButton = nullptr;
    QPushButton *m_gradientMidButton = nullptr;
    QPushButton *m_gradientHighButton = nullptr;
    QSpinBox *m_historySliceSpin = nullptr;
    QComboBox *m_historySectionCombo = nullptr;
    QPushButton *m_playButton = nullptr;
    QSpinBox *m_animationIntervalSpin = nullptr;

    QDoubleSpinBox *m_brStartSpin = nullptr;
    QDoubleSpinBox *m_brEndSpin = nullptr;
    QSpinBox *m_brSubzonesSpin = nullptr;
    QDoubleSpinBox *m_igStartSpin = nullptr;
    QDoubleSpinBox *m_igEndSpin = nullptr;
    QSpinBox *m_igSubzonesSpin = nullptr;
    QSpinBox *m_icRadialSpin = nullptr;
    QDoubleSpinBox *m_icRadiusSpin = nullptr;
    QDoubleSpinBox *m_ocThicknessSpin = nullptr;

    QTextEdit *m_summaryText = nullptr;
    QLabel *m_statusLabel = nullptr;
    HeatmapWidget *m_heatmap = nullptr;
    HeatmapWidget *m_animationHeatmap = nullptr;
    QWidget *m_animationView = nullptr;
    QWidget *m_animationControls = nullptr;
    QSplitter *m_animationSplitter = nullptr;
    QSplitter *m_animationGraphsSplitter = nullptr;
    QChartView *m_profileChart = nullptr;
    QChartView *m_animationProfileChart = nullptr;
    QChartView *m_animationResChart = nullptr;
    QChartView *m_historyChart = nullptr;
    QTableWidget *m_mappingTable = nullptr;
    QLineEdit *m_animationResXSearchEdit = nullptr;
    QComboBox *m_animationResXCombo = nullptr;
    QLineEdit *m_animationResSearchEdit = nullptr;
    QComboBox *m_animationResYCombo = nullptr;
    QComboBox *m_animationResColumnCombo = nullptr;
    QStringList m_animationResVariables;
    QVector<QColor> m_gradientColors;
    QString m_geometryDescription;
    int m_profileYScaleMode = 0;
    double m_profileYMin = 0.0;
    double m_profileYMax = 1.0;
    double m_axialTickIntervalCm = 0.0;
    int m_animationLayoutMode = 0;
    bool m_showAnimationGeometry = true;
    bool m_showAnimationProfile = true;
    bool m_showAnimationRes = true;

    std::optional<serpent::DepFile> m_depA;
    std::optional<serpent::DepFile> m_depB;
    std::optional<serpent::ResData> m_resA;
    std::optional<serpent::ResData> m_resB;
    QList<QPair<QString, int>> m_isotopeOptions;
    QTimer *m_animationTimer = nullptr;
    std::function<void(const QString &, const QString &, const QString &, const QString &)> m_filesChangedCallback;
    bool m_suppressFileNotification = false;
};
