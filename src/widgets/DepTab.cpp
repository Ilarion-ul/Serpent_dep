#include "DepTab.h"

#include "HeatmapWidget.h"
#include "core/SerpentCase.h"
#include "core/UnifiedEvolution.h"

#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QAbstractSeries>
#include <QtCharts/QLegendMarker>
#include <QtCharts/QLineSeries>
#include <QtCharts/QScatterSeries>
#include <QtCharts/QValueAxis>

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QFont>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTextEdit>
#include <QTemporaryDir>
#include <QTimer>
#include <QVBoxLayout>
#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace serpent;
namespace {

QString defaultDepPath()
{
    const QString runExamplePath = QDir::current().absoluteFilePath("data/DEP/RUN_STEP25_CURRENT_BURN_dep.m");
    if (QFileInfo::exists(runExamplePath)) {
        return runExamplePath;
    }
    const QString dataPath = QDir::current().absoluteFilePath("data/02.05_RUN_dep.m");
    if (QFileInfo::exists(dataPath)) {
        return dataPath;
    }
    return QDir::current().absoluteFilePath("../Dep_viz/30.04_RUN_dep.m");
}

bool depUsesGSeriesGeometry(const DepFile &dep)
{
    static const QRegularExpression familyRe(R"(^G\d+$)", QRegularExpression::CaseInsensitiveOption);
    for (const MaterialRecord &material : dep.materials) {
        if (familyRe.match(material.key.family).hasMatch()) {
            return true;
        }
    }
    return false;
}

void addDoubleSpin(QFormLayout *form, const QString &label, QDoubleSpinBox *spin, double min, double max, double value)
{
    spin->setRange(min, max);
    spin->setDecimals(3);
    spin->setSingleStep(1.0);
    spin->setValue(value);
    form->addRow(label, spin);
}

void addIntSpin(QFormLayout *form, const QString &label, QSpinBox *spin, int min, int max, int value)
{
    spin->setRange(min, max);
    spin->setValue(value);
    form->addRow(label, spin);
}

QVector<double> allFinite(const QVector<double> &values)
{
    QVector<double> out;
    for (double value : values) {
        if (std::isfinite(value)) {
            out.push_back(value);
        }
    }
    return out;
}

QChart *chartWithLineSeries(const QString &title,
                            const QString &xTitle,
                            const QString &yTitle,
                            const QVector<QLineSeries *> &seriesList,
                            const std::optional<QPair<double, double>> &fixedYRange = std::nullopt,
                            double xTickInterval = 0.0)
{
    auto *chart = new QChart();
    chart->setTitle(title);
    chart->legend()->setVisible(true);

    double minX = std::numeric_limits<double>::infinity();
    double maxX = -std::numeric_limits<double>::infinity();
    double minY = std::numeric_limits<double>::infinity();
    double maxY = -std::numeric_limits<double>::infinity();

    for (QLineSeries *series : seriesList) {
        chart->addSeries(series);
        for (const QPointF &point : series->points()) {
            minX = std::min(minX, point.x());
            maxX = std::max(maxX, point.x());
            minY = std::min(minY, point.y());
            maxY = std::max(maxY, point.y());
        }
    }

    if (!std::isfinite(minX) || std::abs(maxX - minX) < 1.0e-20) {
        minX = 0.0;
        maxX = 1.0;
    }
    if (fixedYRange) {
        minY = fixedYRange->first;
        maxY = fixedYRange->second;
    }
    if (!std::isfinite(minY) || std::abs(maxY - minY) < 1.0e-20) {
        minY = 0.0;
        maxY = 1.0;
    }

    const double yPad = fixedYRange ? 0.0 : (maxY - minY) * 0.06;
    auto *axisX = new QValueAxis();
    auto *axisY = new QValueAxis();
    axisX->setTitleText(xTitle);
    axisY->setTitleText(yTitle);
    axisX->setRange(minX, maxX);
    if (xTickInterval > 0.0) {
        axisX->setTickType(QValueAxis::TicksDynamic);
        axisX->setTickAnchor(std::ceil(minX / xTickInterval) * xTickInterval);
        axisX->setTickInterval(xTickInterval);
    }
    axisY->setRange(minY - yPad, maxY + yPad);
    chart->addAxis(axisX, Qt::AlignBottom);
    chart->addAxis(axisY, Qt::AlignLeft);

    for (QLineSeries *series : seriesList) {
        series->attachAxis(axisX);
        series->attachAxis(axisY);
        series->setPointsVisible(true);
    }
    return chart;
}

QPair<double, double> finiteRangeForChart(const QVector<double> &values, double fallbackMin = 0.0, double fallbackMax = 1.0)
{
    bool found = false;
    double minValue = std::numeric_limits<double>::infinity();
    double maxValue = -std::numeric_limits<double>::infinity();
    for (double value : values) {
        if (!std::isfinite(value)) {
            continue;
        }
        found = true;
        minValue = std::min(minValue, value);
        maxValue = std::max(maxValue, value);
    }
    if (!found) {
        return {fallbackMin, fallbackMax};
    }
    if (std::abs(maxValue - minValue) < 1.0e-30) {
        maxValue = minValue + 1.0;
    }
    return {minValue, maxValue};
}

using DivisionPreset = QPair<QString, QString>;

QVector<DivisionPreset> loadSavedDivisionPresets()
{
    QSettings settings;
    QVector<DivisionPreset> presets;
    const int count = settings.beginReadArray("geometry/divisionPresets");
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        const QString name = settings.value("name").toString();
        const QString description = settings.value("description").toString();
        if (!name.trimmed().isEmpty() && !description.trimmed().isEmpty()) {
            presets.push_back({name, description});
        }
    }
    settings.endArray();
    return presets;
}

void saveDivisionPresets(const QVector<DivisionPreset> &presets)
{
    QSettings settings;
    settings.beginWriteArray("geometry/divisionPresets");
    for (int i = 0; i < presets.size(); ++i) {
        settings.setArrayIndex(i);
        settings.setValue("name", presets[i].first);
        settings.setValue("description", presets[i].second);
    }
    settings.endArray();
}

bool variableLooksLikeKeffOrKinf(const QString &variable)
{
    const QString upper = variable.toUpper();
    return upper.contains("KEFF") || upper.contains("KINF");
}

} // namespace

DepTab::DepTab(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
    if (QFileInfo::exists(m_fileAEdit->text())) {
        loadFiles();
    }
}

void DepTab::setCaseFiles(const QString &depA, const QString &resA, const QString &depB, const QString &resB, bool reload)
{
    m_fileAEdit->setText(depA);
    m_resAEdit->setText(resA);
    m_fileBEdit->setText(depB);
    m_resBEdit->setText(resB);
    if (reload && !depA.trimmed().isEmpty()) {
        const bool previous = m_suppressFileNotification;
        m_suppressFileNotification = true;
        loadFiles();
        m_suppressFileNotification = previous;
    }
}

void DepTab::setFilesChangedCallback(std::function<void(const QString &, const QString &, const QString &, const QString &)> callback)
{
    m_filesChangedCallback = std::move(callback);
}

void DepTab::buildUi()
{
    auto *rootLayout = new QHBoxLayout(this);
    auto *splitter = new QSplitter(this);
    rootLayout->addWidget(splitter);

    auto *scroll = new QScrollArea(splitter);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *controlHost = new QWidget(scroll);
    controlHost->setMinimumWidth(540);
    scroll->setWidget(controlHost);
    auto *controlLayout = new QVBoxLayout(controlHost);
    controlLayout->setContentsMargins(8, 8, 8, 8);

    auto *fileBox = new QGroupBox("Files", controlHost);
    auto *fileLayout = new QGridLayout(fileBox);
    m_fileAEdit = new QLineEdit(defaultDepPath(), fileBox);
    m_resAEdit = new QLineEdit(pairedResPath(m_fileAEdit->text()), fileBox);
    m_fileBEdit = new QLineEdit(fileBox);
    m_resBEdit = new QLineEdit(fileBox);
    auto *browseA = new QPushButton("Browse", fileBox);
    auto *browseResA = new QPushButton("Browse", fileBox);
    auto *pairA = new QPushButton("Pair", fileBox);
    auto *saveUnifiedA = new QPushButton("Save unified file", fileBox);
    auto *browseB = new QPushButton("Browse", fileBox);
    auto *browseResB = new QPushButton("Browse", fileBox);
    auto *pairB = new QPushButton("Pair", fileBox);
    auto *saveUnifiedB = new QPushButton("Save unified file", fileBox);
    auto *load = new QPushButton("Load / Reload", fileBox);
    fileLayout->addWidget(new QLabel("Case A"), 0, 0, 1, 3);
    fileLayout->addWidget(new QLabel("DEP"), 1, 0);
    fileLayout->addWidget(m_fileAEdit, 1, 1);
    fileLayout->addWidget(browseA, 1, 2);
    fileLayout->addWidget(new QLabel("RES"), 2, 0);
    fileLayout->addWidget(m_resAEdit, 2, 1);
    fileLayout->addWidget(browseResA, 2, 2);
    fileLayout->addWidget(pairA, 3, 1, 1, 2);
    fileLayout->addWidget(saveUnifiedA, 4, 1, 1, 2);
    fileLayout->addWidget(new QLabel("Case B"), 5, 0, 1, 3);
    fileLayout->addWidget(new QLabel("DEP"), 6, 0);
    fileLayout->addWidget(m_fileBEdit, 6, 1);
    fileLayout->addWidget(browseB, 6, 2);
    fileLayout->addWidget(new QLabel("RES"), 7, 0);
    fileLayout->addWidget(m_resBEdit, 7, 1);
    fileLayout->addWidget(browseResB, 7, 2);
    fileLayout->addWidget(pairB, 8, 1, 1, 2);
    fileLayout->addWidget(saveUnifiedB, 9, 1, 1, 2);
    fileLayout->addWidget(load, 10, 0, 1, 3);
    fileLayout->setColumnStretch(0, 0);
    fileLayout->setColumnStretch(1, 1);
    fileBox->hide();

    auto *settingsBox = new QGroupBox("Setup", controlHost);
    auto *settingsLayout = new QGridLayout(settingsBox);
    auto *fileSettingsButton = new QPushButton("Files...", settingsBox);
    auto *geometrySettingsButton = new QPushButton("Geometry...", settingsBox);
    auto *gradientSettingsButton = new QPushButton("Gradient...", settingsBox);
    auto *chartSettingsButton = new QPushButton("Charts...", settingsBox);
    auto *animationLayoutButton = new QPushButton("Animation layout...", settingsBox);
    auto *exportAnimationButton = new QPushButton("Export animation...", settingsBox);
    auto *loadMainButton = new QPushButton("Load / Reload", settingsBox);
    settingsLayout->addWidget(fileSettingsButton, 0, 0);
    settingsLayout->addWidget(geometrySettingsButton, 0, 1);
    settingsLayout->addWidget(gradientSettingsButton, 1, 0);
    settingsLayout->addWidget(chartSettingsButton, 1, 1);
    settingsLayout->addWidget(animationLayoutButton, 2, 0);
    settingsLayout->addWidget(exportAnimationButton, 2, 1);
    settingsLayout->addWidget(loadMainButton, 3, 0, 1, 2);
    controlLayout->addWidget(settingsBox);

    auto *geometryBox = new QGroupBox("Geometry", controlHost);
    auto *geometryForm = new QFormLayout(geometryBox);
    m_brStartSpin = new QDoubleSpinBox(geometryBox);
    m_brEndSpin = new QDoubleSpinBox(geometryBox);
    m_brSubzonesSpin = new QSpinBox(geometryBox);
    m_igStartSpin = new QDoubleSpinBox(geometryBox);
    m_igEndSpin = new QDoubleSpinBox(geometryBox);
    m_igSubzonesSpin = new QSpinBox(geometryBox);
    m_icRadialSpin = new QSpinBox(geometryBox);
    m_icRadiusSpin = new QDoubleSpinBox(geometryBox);
    m_ocThicknessSpin = new QDoubleSpinBox(geometryBox);
    addDoubleSpin(geometryForm, "Br start, cm", m_brStartSpin, 0.0, 10000.0, 151.74);
    addDoubleSpin(geometryForm, "Br end, cm", m_brEndSpin, 0.0, 10000.0, 695.26);
    addIntSpin(geometryForm, "Br subzones", m_brSubzonesSpin, 1, 9999, 112);
    addDoubleSpin(geometryForm, "Ig start, cm", m_igStartSpin, 0.0, 10000.0, 405.6);
    addDoubleSpin(geometryForm, "Ig end, cm", m_igEndSpin, 0.0, 10000.0, 441.65);
    addIntSpin(geometryForm, "Ig subzones", m_igSubzonesSpin, 1, 9999, 8);
    addIntSpin(geometryForm, "IC radial subzones", m_icRadialSpin, 1, 99, 1);
    addDoubleSpin(geometryForm, "IC radius, cm", m_icRadiusSpin, 1.0, 5000.0, 169.0);
    addDoubleSpin(geometryForm, "OC thickness, cm", m_ocThicknessSpin, 1.0, 5000.0, 80.0);
    m_geometryDescription = legacyGeometryDescription(geometryConfig());
    geometryBox->hide();

    auto *selectionBox = new QGroupBox("Selection", controlHost);
    auto *selectionForm = new QFormLayout(selectionBox);
    m_modeCombo = new QComboBox(selectionBox);
    m_modeCombo->addItems({"Visualization", "Comparison"});
    m_parameterCombo = new QComboBox(selectionBox);
    m_isotopeCombo = new QComboBox(selectionBox);
    m_timeSlider = new QSlider(Qt::Horizontal, selectionBox);
    m_timeLabel = new QLabel("Step: -", selectionBox);
    m_showGridCheck = new QCheckBox("Show grid", selectionBox);
    m_showGridCheck->setChecked(true);
    m_fixedScaleCheck = new QCheckBox("Fixed color scale", selectionBox);
    m_scaleMinSpin = new QDoubleSpinBox(selectionBox);
    m_scaleMaxSpin = new QDoubleSpinBox(selectionBox);
    m_diffLimitSpin = new QDoubleSpinBox(selectionBox);
    m_gradientLowSpin = new QDoubleSpinBox(selectionBox);
    m_gradientMidSpin = new QDoubleSpinBox(selectionBox);
    m_gradientHighSpin = new QDoubleSpinBox(selectionBox);
    for (QDoubleSpinBox *spin : {m_scaleMinSpin, m_scaleMaxSpin, m_diffLimitSpin, m_gradientLowSpin, m_gradientMidSpin, m_gradientHighSpin}) {
        spin->setRange(-1.0e30, 1.0e30);
        spin->setDecimals(8);
    }
    m_scaleMaxSpin->setValue(10.0);
    m_diffLimitSpin->setValue(1.0);
    m_gradientLowSpin->setValue(0.0);
    m_gradientMidSpin->setValue(0.5);
    m_gradientHighSpin->setValue(1.0);
    m_gradientColors = {QColor("#1b0c59"), QColor("#2fbf71"), QColor("#ffd84d")};
    m_gradientModeCombo = new QComboBox(selectionBox);
    m_gradientModeCombo->addItems({"Auto", "Fixed 2 points", "Fixed 3 points"});
    m_gradientLowButton = new QPushButton("Low", selectionBox);
    m_gradientMidButton = new QPushButton("Mid", selectionBox);
    m_gradientHighButton = new QPushButton("High", selectionBox);
    selectionForm->addRow("Mode", m_modeCombo);
    selectionForm->addRow("Parameter", m_parameterCombo);
    selectionForm->addRow("Isotope", m_isotopeCombo);
    selectionForm->addRow("Time step", m_timeSlider);
    selectionForm->addRow("", m_timeLabel);
    selectionForm->addRow("", m_showGridCheck);
    updateGradientButtonStyles();
    const QVector<QWidget *> hiddenGradientWidgets = {
        m_fixedScaleCheck, m_scaleMinSpin, m_scaleMaxSpin, m_diffLimitSpin,
        m_gradientModeCombo, m_gradientLowSpin, m_gradientMidSpin, m_gradientHighSpin,
        m_gradientLowButton, m_gradientMidButton, m_gradientHighButton,
    };
    for (QWidget *hiddenGradientWidget : hiddenGradientWidgets) {
        hiddenGradientWidget->hide();
    }
    auto *animationRow = new QWidget(selectionBox);
    auto *animationLayout = new QHBoxLayout(animationRow);
    animationLayout->setContentsMargins(0, 0, 0, 0);
    m_playButton = new QPushButton("Play", animationRow);
    m_animationIntervalSpin = new QSpinBox(animationRow);
    m_animationIntervalSpin->setRange(20, 5000);
    m_animationIntervalSpin->setSingleStep(50);
    m_animationIntervalSpin->setValue(400);
    auto *exportFramesButton = new QPushButton("Export animation...", animationRow);
    animationLayout->addWidget(m_playButton);
    animationLayout->addWidget(new QLabel("ms"));
    animationLayout->addWidget(m_animationIntervalSpin);
    animationLayout->addWidget(exportFramesButton);
    selectionForm->addRow("Animation", animationRow);
    controlLayout->addWidget(selectionBox);

    auto *historyBox = new QGroupBox("History Probe", controlHost);
    auto *historyForm = new QFormLayout(historyBox);
    m_historySectionCombo = new QComboBox(historyBox);
    m_historySectionCombo->addItems({"IC1", "IC2", "IC3", "OC"});
    m_historySliceSpin = new QSpinBox(historyBox);
    m_historySliceSpin->setRange(1, 9999);
    m_historySliceSpin->setValue(15);
    historyForm->addRow("Section", m_historySectionCombo);
    historyForm->addRow("Global axial slice", m_historySliceSpin);
    controlLayout->addWidget(historyBox);
    controlLayout->addStretch(1);

    auto *content = new QWidget(splitter);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(8, 8, 8, 8);
    m_statusLabel = new QLabel("Load one or two DEP files to begin.", content);
    contentLayout->addWidget(m_statusLabel);
    m_summaryText = new QTextEdit(content);
    m_summaryText->setReadOnly(true);
    m_summaryText->setMaximumHeight(118);
    contentLayout->addWidget(m_summaryText);

    auto *tabs = new QTabWidget(content);
    m_heatmap = new HeatmapWidget(tabs);
    m_profileChart = new QChartView(tabs);
    m_profileChart->setRenderHint(QPainter::Antialiasing);
    m_historyChart = new QChartView(tabs);
    m_historyChart->setRenderHint(QPainter::Antialiasing);
    m_animationView = new QWidget(tabs);
    auto *animationViewLayout = new QVBoxLayout(m_animationView);
    animationViewLayout->setContentsMargins(4, 4, 4, 4);

    m_animationControls = new QWidget(m_animationView);
    auto *animationControlsLayout = new QHBoxLayout(m_animationControls);
    animationControlsLayout->setContentsMargins(0, 0, 0, 0);
    m_animationResXSearchEdit = new QLineEdit(m_animationControls);
    m_animationResXSearchEdit->setPlaceholderText("Search RES X");
    m_animationResXCombo = new QComboBox(m_animationControls);
    m_animationResSearchEdit = new QLineEdit(m_animationControls);
    m_animationResSearchEdit->setPlaceholderText("Search RES Y");
    m_animationResYCombo = new QComboBox(m_animationControls);
    m_animationResColumnCombo = new QComboBox(m_animationControls);
    animationControlsLayout->addWidget(new QLabel("RES X"));
    animationControlsLayout->addWidget(m_animationResXSearchEdit, 1);
    animationControlsLayout->addWidget(m_animationResXCombo, 1);
    animationControlsLayout->addWidget(new QLabel("RES Y"));
    animationControlsLayout->addWidget(m_animationResSearchEdit, 1);
    animationControlsLayout->addWidget(m_animationResYCombo, 2);
    animationControlsLayout->addWidget(new QLabel("Column"));
    animationControlsLayout->addWidget(m_animationResColumnCombo, 1);
    animationViewLayout->addWidget(m_animationControls);

    m_animationSplitter = new QSplitter(Qt::Horizontal, m_animationView);
    m_animationHeatmap = new HeatmapWidget();
    m_animationHeatmap->setMinimumSize(260, 160);
    m_animationGraphsSplitter = new QSplitter(Qt::Vertical);
    m_animationProfileChart = new QChartView();
    m_animationProfileChart->setMinimumHeight(120);
    m_animationProfileChart->setRenderHint(QPainter::Antialiasing);
    m_animationResChart = new QChartView();
    m_animationResChart->setMinimumHeight(120);
    m_animationResChart->setRenderHint(QPainter::Antialiasing);
    m_animationSplitter->addWidget(m_animationHeatmap);
    m_animationGraphsSplitter->addWidget(m_animationProfileChart);
    m_animationGraphsSplitter->addWidget(m_animationResChart);
    m_animationGraphsSplitter->setChildrenCollapsible(false);
    m_animationGraphsSplitter->setHandleWidth(10);
    m_animationGraphsSplitter->setOpaqueResize(true);
    m_animationSplitter->addWidget(m_animationGraphsSplitter);
    m_animationSplitter->setChildrenCollapsible(false);
    m_animationSplitter->setHandleWidth(10);
    m_animationSplitter->setOpaqueResize(true);
    animationViewLayout->addWidget(m_animationSplitter, 1);
    m_mappingTable = new QTableWidget(tabs);
    tabs->addTab(m_heatmap, "Geometry Snapshot");
    tabs->addTab(m_profileChart, "Axial Profiles");
    tabs->addTab(m_historyChart, "Time History");
    tabs->addTab(m_animationView, "Animation");
    tabs->addTab(m_mappingTable, "Material Mapping");
    contentLayout->addWidget(tabs, 1);

    splitter->addWidget(scroll);
    splitter->addWidget(content);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({580, 1020});

    connect(browseA, &QPushButton::clicked, this, [this] {
        if (browseFile(m_fileAEdit)) {
            autofillResFromDep(m_fileAEdit, m_resAEdit);
        }
    });
    connect(browseResA, &QPushButton::clicked, this, [this] {
        if (browseFile(m_resAEdit)) {
            autofillDepFromRes(m_fileAEdit, m_resAEdit);
        }
    });
    connect(pairA, &QPushButton::clicked, this, [this] { autofillPair(m_fileAEdit, m_resAEdit); });
    connect(saveUnifiedA, &QPushButton::clicked, this, [this] { saveUnifiedEvolution(m_fileAEdit, m_resAEdit, "Case A"); });
    connect(browseB, &QPushButton::clicked, this, [this] {
        if (browseFile(m_fileBEdit)) {
            autofillResFromDep(m_fileBEdit, m_resBEdit);
        }
    });
    connect(browseResB, &QPushButton::clicked, this, [this] {
        if (browseFile(m_resBEdit)) {
            autofillDepFromRes(m_fileBEdit, m_resBEdit);
        }
    });
    connect(pairB, &QPushButton::clicked, this, [this] { autofillPair(m_fileBEdit, m_resBEdit); });
    connect(saveUnifiedB, &QPushButton::clicked, this, [this] { saveUnifiedEvolution(m_fileBEdit, m_resBEdit, "Case B"); });
    connect(load, &QPushButton::clicked, this, &DepTab::loadFiles);
    connect(loadMainButton, &QPushButton::clicked, this, &DepTab::loadFiles);
    connect(fileSettingsButton, &QPushButton::clicked, this, &DepTab::editFileSettings);
    connect(geometrySettingsButton, &QPushButton::clicked, this, &DepTab::editGeometrySettings);
    connect(gradientSettingsButton, &QPushButton::clicked, this, &DepTab::editGradientSettings);
    connect(chartSettingsButton, &QPushButton::clicked, this, &DepTab::editChartSettings);
    connect(animationLayoutButton, &QPushButton::clicked, this, &DepTab::editAnimationLayoutSettings);
    connect(exportAnimationButton, &QPushButton::clicked, this, &DepTab::exportAnimation);
    connect(m_playButton, &QPushButton::clicked, this, &DepTab::toggleAnimation);
    connect(exportFramesButton, &QPushButton::clicked, this, &DepTab::exportAnimation);

    m_animationTimer = new QTimer(this);
    connect(m_animationTimer, &QTimer::timeout, this, [this] { advanceAnimation(); });

    const auto refresh = [this] { refreshViews(); };
    for (auto *spin : {m_brStartSpin, m_brEndSpin, m_igStartSpin, m_igEndSpin, m_icRadiusSpin, m_ocThicknessSpin, m_scaleMinSpin, m_scaleMaxSpin, m_diffLimitSpin, m_gradientLowSpin, m_gradientMidSpin, m_gradientHighSpin}) {
        connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, refresh);
    }
    for (auto *spin : {m_brSubzonesSpin, m_igSubzonesSpin, m_icRadialSpin, m_historySliceSpin}) {
        connect(spin, qOverload<int>(&QSpinBox::valueChanged), this, refresh);
    }
    connect(m_modeCombo, &QComboBox::currentTextChanged, this, [this] { loadFiles(); });
    connect(m_parameterCombo, &QComboBox::currentTextChanged, this, refresh);
    connect(m_isotopeCombo, &QComboBox::currentTextChanged, this, refresh);
    connect(m_historySectionCombo, &QComboBox::currentTextChanged, this, refresh);
    connect(m_showGridCheck, &QCheckBox::toggled, this, refresh);
    connect(m_fixedScaleCheck, &QCheckBox::toggled, this, refresh);
    connect(m_timeSlider, &QSlider::valueChanged, this, refresh);
    connect(m_gradientModeCombo, &QComboBox::currentTextChanged, this, refresh);
    connect(m_gradientLowButton, &QPushButton::clicked, this, [this] { chooseGradientColor(0); });
    connect(m_gradientMidButton, &QPushButton::clicked, this, [this] { chooseGradientColor(1); });
    connect(m_gradientHighButton, &QPushButton::clicked, this, [this] { chooseGradientColor(2); });
    connect(m_animationResXSearchEdit, &QLineEdit::textChanged, this, [this] { refreshAnimationResOptions(); });
    connect(m_animationResXCombo, &QComboBox::currentTextChanged, this, [this] { refreshAnimationResChart(); });
    connect(m_animationResSearchEdit, &QLineEdit::textChanged, this, [this] { refreshAnimationResOptions(); });
    connect(m_animationResYCombo, &QComboBox::currentTextChanged, this, [this] {
        refreshAnimationResColumns();
        refreshAnimationResChart();
    });
    connect(m_animationResColumnCombo, &QComboBox::currentTextChanged, this, [this] { refreshAnimationResChart(); });

    m_mappingTable->setColumnCount(6);
    m_mappingTable->setHorizontalHeaderLabels({"Section", "Global slice", "Family", "Source slice", "Material z-index", "Material"});
    m_mappingTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    applyAnimationLayout();
}

bool DepTab::browseFile(QLineEdit *target)
{
    const QString path = QFileDialog::getOpenFileName(this, "Select Serpent file", target->text(), "Serpent files (*.m);;All files (*.*)");
    if (!path.isEmpty()) {
        target->setText(QFileInfo(path).absoluteFilePath());
        return true;
    }
    return false;
}

void DepTab::autofillPair(QLineEdit *depEdit, QLineEdit *resEdit)
{
    autofillResFromDep(depEdit, resEdit);
    if (depEdit->text().trimmed().isEmpty()) {
        autofillDepFromRes(depEdit, resEdit);
    }
}

void DepTab::autofillResFromDep(QLineEdit *depEdit, QLineEdit *resEdit)
{
    if (!depEdit->text().trimmed().isEmpty()) {
        const QString paired = pairedResPath(depEdit->text());
        resEdit->setText(QFileInfo::exists(paired) ? paired : QString());
    }
}

void DepTab::autofillDepFromRes(QLineEdit *depEdit, QLineEdit *resEdit)
{
    if (!resEdit->text().trimmed().isEmpty()) {
        const QString paired = pairedDepPath(resEdit->text());
        depEdit->setText(QFileInfo::exists(paired) ? paired : QString());
    }
}

void DepTab::saveUnifiedEvolution(QLineEdit *depEdit, QLineEdit *resEdit, const QString &label)
{
    const QString depPath = depEdit->text().trimmed();
    const QString resPath = resEdit->text().trimmed();
    if (depPath.isEmpty() || resPath.isEmpty()) {
        QMessageBox::information(this, "Unified evolution", "Select both DEP and RES files for this case first.");
        return;
    }

    QString path = QFileDialog::getSaveFileName(
        this,
        "Save unified evolution file",
        defaultUnifiedEvolutionPath(depPath, resPath),
        "Serpent unified evolution (*.sue.json *.json);;JSON (*.json);;All files (*.*)");
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += ".sue.json";
    }

    try {
        const SerpentCase runCase = loadCase(depPath, resPath, label);
        saveUnifiedEvolutionFile(runCase, path);
    } catch (const std::exception &exc) {
        QMessageBox::critical(this, "Unified evolution", exc.what());
        return;
    }
    m_statusLabel->setText(QString("Saved unified evolution file: %1").arg(path));
}

void DepTab::editFileSettings()
{
    QDialog dialog(this);
    dialog.setWindowTitle("File Selection");
    auto *layout = new QGridLayout(&dialog);

    auto *depA = new QLineEdit(m_fileAEdit->text(), &dialog);
    auto *resA = new QLineEdit(m_resAEdit->text(), &dialog);
    auto *depB = new QLineEdit(m_fileBEdit->text(), &dialog);
    auto *resB = new QLineEdit(m_resBEdit->text(), &dialog);
    auto *browseDepA = new QPushButton("Browse", &dialog);
    auto *browseResA = new QPushButton("Browse", &dialog);
    auto *pairA = new QPushButton("Pair", &dialog);
    auto *saveUnifiedA = new QPushButton("Save unified file", &dialog);
    auto *browseDepB = new QPushButton("Browse", &dialog);
    auto *browseResB = new QPushButton("Browse", &dialog);
    auto *pairB = new QPushButton("Pair", &dialog);
    auto *saveUnifiedB = new QPushButton("Save unified file", &dialog);

    layout->addWidget(new QLabel("Case A"), 0, 0, 1, 4);
    layout->addWidget(new QLabel("DEP"), 1, 0);
    layout->addWidget(depA, 1, 1);
    layout->addWidget(browseDepA, 1, 2);
    layout->addWidget(new QLabel("RES"), 2, 0);
    layout->addWidget(resA, 2, 1);
    layout->addWidget(browseResA, 2, 2);
    layout->addWidget(pairA, 3, 1);
    layout->addWidget(saveUnifiedA, 3, 2);
    layout->addWidget(new QLabel("Case B"), 4, 0, 1, 4);
    layout->addWidget(new QLabel("DEP"), 5, 0);
    layout->addWidget(depB, 5, 1);
    layout->addWidget(browseDepB, 5, 2);
    layout->addWidget(new QLabel("RES"), 6, 0);
    layout->addWidget(resB, 6, 1);
    layout->addWidget(browseResB, 6, 2);
    layout->addWidget(pairB, 7, 1);
    layout->addWidget(saveUnifiedB, 7, 2);
    layout->setColumnStretch(1, 1);

    auto browseLocal = [&dialog](QLineEdit *target) {
        const QString path = QFileDialog::getOpenFileName(&dialog, "Select Serpent file", target->text(), "Serpent files (*.m);;All files (*.*)");
        if (!path.isEmpty()) {
            target->setText(QFileInfo(path).absoluteFilePath());
            return true;
        }
        return false;
    };
    auto pairResFromDep = [](QLineEdit *depEdit, QLineEdit *resEdit) {
        if (!depEdit->text().trimmed().isEmpty()) {
            const QString paired = pairedResPath(depEdit->text());
            resEdit->setText(QFileInfo::exists(paired) ? paired : QString());
        }
    };
    auto pairDepFromRes = [](QLineEdit *depEdit, QLineEdit *resEdit) {
        if (!resEdit->text().trimmed().isEmpty()) {
            const QString paired = pairedDepPath(resEdit->text());
            depEdit->setText(QFileInfo::exists(paired) ? paired : QString());
        }
    };
    auto pairLocal = [=](QLineEdit *depEdit, QLineEdit *resEdit) {
        if (!depEdit->text().trimmed().isEmpty()) {
            pairResFromDep(depEdit, resEdit);
        } else {
            pairDepFromRes(depEdit, resEdit);
        }
    };
    connect(browseDepA, &QPushButton::clicked, &dialog, [=] {
        if (browseLocal(depA)) {
            pairResFromDep(depA, resA);
        }
    });
    connect(browseResA, &QPushButton::clicked, &dialog, [=] {
        if (browseLocal(resA)) {
            pairDepFromRes(depA, resA);
        }
    });
    connect(pairA, &QPushButton::clicked, &dialog, [=] { pairLocal(depA, resA); });
    connect(saveUnifiedA, &QPushButton::clicked, &dialog, [=] { saveUnifiedEvolution(depA, resA, "Case A"); });
    connect(browseDepB, &QPushButton::clicked, &dialog, [=] {
        if (browseLocal(depB)) {
            pairResFromDep(depB, resB);
        }
    });
    connect(browseResB, &QPushButton::clicked, &dialog, [=] {
        if (browseLocal(resB)) {
            pairDepFromRes(depB, resB);
        }
    });
    connect(pairB, &QPushButton::clicked, &dialog, [=] { pairLocal(depB, resB); });
    connect(saveUnifiedB, &QPushButton::clicked, &dialog, [=] { saveUnifiedEvolution(depB, resB, "Case B"); });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Apply / Load");
    layout->addWidget(buttons, 8, 0, 1, 3);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    m_fileAEdit->setText(depA->text());
    m_resAEdit->setText(resA->text());
    m_fileBEdit->setText(depB->text());
    m_resBEdit->setText(resB->text());
    loadFiles();
}

void DepTab::editGeometrySettings()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Geometry Settings");
    auto *layout = new QFormLayout(&dialog);

    auto *brStart = new QDoubleSpinBox(&dialog);
    auto *brEnd = new QDoubleSpinBox(&dialog);
    auto *brSubzones = new QSpinBox(&dialog);
    auto *igStart = new QDoubleSpinBox(&dialog);
    auto *igEnd = new QDoubleSpinBox(&dialog);
    auto *igSubzones = new QSpinBox(&dialog);
    auto *icRadial = new QSpinBox(&dialog);
    auto *icRadius = new QDoubleSpinBox(&dialog);
    auto *ocThickness = new QDoubleSpinBox(&dialog);
    auto *divisionText = new QTextEdit(&dialog);
    divisionText->setAcceptRichText(false);
    divisionText->setPlainText(m_geometryDescription.trimmed().isEmpty() ? legacyGeometryDescription(geometryConfig()) : m_geometryDescription);
    divisionText->setMinimumHeight(210);
    divisionText->setLineWrapMode(QTextEdit::NoWrap);
    auto *presetRow = new QWidget(&dialog);
    auto *presetLayout = new QHBoxLayout(presetRow);
    presetLayout->setContentsMargins(0, 0, 0, 0);
    auto *legacyPreset = new QPushButton("Br/Ig preset", presetRow);
    auto *gPreset = new QPushButton("G1-G7 preset", presetRow);
    presetLayout->addWidget(legacyPreset);
    presetLayout->addWidget(gPreset);
    presetLayout->addStretch(1);
    auto *savedPresetRow = new QWidget(&dialog);
    auto *savedPresetLayout = new QHBoxLayout(savedPresetRow);
    savedPresetLayout->setContentsMargins(0, 0, 0, 0);
    auto *savedPresetCombo = new QComboBox(savedPresetRow);
    auto *applySavedPreset = new QPushButton("Apply", savedPresetRow);
    auto *savePreset = new QPushButton("Save current", savedPresetRow);
    auto *deletePreset = new QPushButton("Delete", savedPresetRow);
    QVector<DivisionPreset> savedPresets = loadSavedDivisionPresets();
    for (const DivisionPreset &preset : savedPresets) {
        savedPresetCombo->addItem(preset.first);
    }
    savedPresetLayout->addWidget(savedPresetCombo, 1);
    savedPresetLayout->addWidget(applySavedPreset);
    savedPresetLayout->addWidget(savePreset);
    savedPresetLayout->addWidget(deletePreset);

    auto setupDouble = [](QDoubleSpinBox *spin, double min, double max, double value) {
        spin->setRange(min, max);
        spin->setDecimals(3);
        spin->setSingleStep(1.0);
        spin->setValue(value);
    };
    auto setupInt = [](QSpinBox *spin, int min, int max, int value) {
        spin->setRange(min, max);
        spin->setValue(value);
    };

    setupDouble(brStart, 0.0, 10000.0, m_brStartSpin->value());
    setupDouble(brEnd, 0.0, 10000.0, m_brEndSpin->value());
    setupInt(brSubzones, 1, 9999, m_brSubzonesSpin->value());
    setupDouble(igStart, 0.0, 10000.0, m_igStartSpin->value());
    setupDouble(igEnd, 0.0, 10000.0, m_igEndSpin->value());
    setupInt(igSubzones, 1, 9999, m_igSubzonesSpin->value());
    setupInt(icRadial, 1, 99, m_icRadialSpin->value());
    setupDouble(icRadius, 1.0, 5000.0, m_icRadiusSpin->value());
    setupDouble(ocThickness, 1.0, 5000.0, m_ocThicknessSpin->value());

    layout->addRow("Br start, cm", brStart);
    layout->addRow("Br end, cm", brEnd);
    layout->addRow("Br subzones", brSubzones);
    layout->addRow("Ig start, cm", igStart);
    layout->addRow("Ig end, cm", igEnd);
    layout->addRow("Ig subzones", igSubzones);
    layout->addRow("IC radial subzones", icRadial);
    layout->addRow("IC radius, cm", icRadius);
    layout->addRow("OC thickness, cm", ocThickness);
    layout->addRow("Division presets", presetRow);
    layout->addRow("Saved presets", savedPresetRow);
    layout->addRow("Material divisions", divisionText);

    connect(legacyPreset, &QPushButton::clicked, &dialog, [=] {
        GeometryConfig config;
        config.brStartCm = brStart->value();
        config.brEndCm = brEnd->value();
        config.brSubzones = brSubzones->value();
        config.igStartCm = igStart->value();
        config.igEndCm = igEnd->value();
        config.igSubzones = igSubzones->value();
        divisionText->setPlainText(legacyGeometryDescription(config));
    });
    connect(gPreset, &QPushButton::clicked, &dialog, [=] {
        icRadial->setValue(1);
        divisionText->setPlainText(g1G7GeometryDescription());
    });
    connect(applySavedPreset, &QPushButton::clicked, &dialog, [&] {
        const int index = savedPresetCombo->currentIndex();
        if (index >= 0 && index < savedPresets.size()) {
            divisionText->setPlainText(savedPresets[index].second);
        }
    });
    connect(savePreset, &QPushButton::clicked, &dialog, [&] {
        const QString description = divisionText->toPlainText().trimmed();
        QString parseError;
        if (parseGeometryDescription(description, &parseError).isEmpty()) {
            QMessageBox::warning(&dialog,
                                 "Geometry Settings",
                                 parseError.isEmpty() ? QString("No valid material divisions were found.") : parseError);
            return;
        }
        bool ok = false;
        const QString name = QInputDialog::getText(&dialog, "Save Division Preset", "Preset name", QLineEdit::Normal, savedPresetCombo->currentText(), &ok).trimmed();
        if (!ok || name.isEmpty()) {
            return;
        }
        int existing = -1;
        for (int i = 0; i < savedPresets.size(); ++i) {
            if (savedPresets[i].first.compare(name, Qt::CaseInsensitive) == 0) {
                existing = i;
                break;
            }
        }
        if (existing >= 0) {
            savedPresets[existing].second = description;
        } else {
            savedPresets.push_back({name, description});
            savedPresetCombo->addItem(name);
            existing = savedPresetCombo->count() - 1;
        }
        savedPresetCombo->setCurrentIndex(existing);
        saveDivisionPresets(savedPresets);
    });
    connect(deletePreset, &QPushButton::clicked, &dialog, [&] {
        const int index = savedPresetCombo->currentIndex();
        if (index < 0 || index >= savedPresets.size()) {
            return;
        }
        savedPresets.removeAt(index);
        savedPresetCombo->removeItem(index);
        saveDivisionPresets(savedPresets);
    });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addRow(buttons);
    connect(buttons->button(QDialogButtonBox::Ok), &QPushButton::clicked, &dialog, [&] {
        const QString description = divisionText->toPlainText().trimmed();
        QString parseError;
        const QVector<MaterialDivision> divisions = parseGeometryDescription(description, &parseError);
        if (!description.isEmpty() && divisions.isEmpty()) {
            QMessageBox::warning(&dialog,
                                 "Geometry Settings",
                                 parseError.isEmpty() ? QString("No valid material divisions were found.") : parseError);
            return;
        }
        dialog.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    m_brStartSpin->setValue(brStart->value());
    m_brEndSpin->setValue(brEnd->value());
    m_brSubzonesSpin->setValue(brSubzones->value());
    m_igStartSpin->setValue(igStart->value());
    m_igEndSpin->setValue(igEnd->value());
    m_igSubzonesSpin->setValue(igSubzones->value());
    m_icRadialSpin->setValue(icRadial->value());
    m_icRadiusSpin->setValue(icRadius->value());
    m_ocThicknessSpin->setValue(ocThickness->value());
    m_geometryDescription = divisionText->toPlainText().trimmed();
    refreshViews();
}

void DepTab::editGradientSettings()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Gradient Settings");
    auto *layout = new QFormLayout(&dialog);

    auto *modeCombo = new QComboBox(&dialog);
    modeCombo->addItem("3-color");
    modeCombo->addItem("2-color");
    modeCombo->setCurrentIndex(m_gradientModeCombo->currentText() == "Fixed 2 points" ? 1 : 0);

    auto *rangeCombo = new QComboBox(&dialog);
    rangeCombo->addItem("Dynamic");
    rangeCombo->addItem("Fixed");
    const bool fixedRange = m_fixedScaleCheck->isChecked() || m_gradientModeCombo->currentText() != "Auto";
    rangeCombo->setCurrentIndex(fixedRange ? 1 : 0);

    auto *minSpin = new QDoubleSpinBox(&dialog);
    auto *midSpin = new QDoubleSpinBox(&dialog);
    auto *maxSpin = new QDoubleSpinBox(&dialog);
    auto *diffSpin = new QDoubleSpinBox(&dialog);
    for (QDoubleSpinBox *spin : {minSpin, midSpin, maxSpin, diffSpin}) {
        spin->setRange(-1.0e30, 1.0e30);
        spin->setDecimals(8);
    }
    minSpin->setValue(m_gradientLowSpin->value());
    midSpin->setValue(m_gradientMidSpin->value());
    maxSpin->setValue(m_gradientHighSpin->value());
    diffSpin->setRange(0.0, 1.0e30);
    diffSpin->setValue(m_diffLimitSpin->value());
    minSpin->setEnabled(fixedRange);
    midSpin->setEnabled(fixedRange && modeCombo->currentIndex() == 0);
    maxSpin->setEnabled(fixedRange);

    auto *lowColorButton = new QPushButton(&dialog);
    auto *midColorButton = new QPushButton(&dialog);
    auto *highColorButton = new QPushButton(&dialog);
    auto updateColorButton = [](QPushButton *button, const QColor &color) {
        button->setText(color.name().toUpper());
        button->setStyleSheet(QString("background:%1; color:%2;")
                                  .arg(color.name(), color.lightnessF() < 0.55 ? "#ffffff" : "#1f2430"));
    };

    QColor lowColor = m_gradientColors.value(0, QColor("#1b0c59"));
    QColor midColor = m_gradientColors.value(1, QColor("#2fbf71"));
    QColor highColor = m_gradientColors.value(2, QColor("#ffd84d"));
    updateColorButton(lowColorButton, lowColor);
    updateColorButton(midColorButton, midColor);
    updateColorButton(highColorButton, highColor);
    midColorButton->setEnabled(modeCombo->currentIndex() == 0);

    layout->addRow("Gradient mode", modeCombo);
    layout->addRow("Range mode", rangeCombo);
    layout->addRow("Fixed min", minSpin);
    layout->addRow("Fixed mid", midSpin);
    layout->addRow("Fixed max", maxSpin);
    layout->addRow("Diff limit", diffSpin);
    layout->addRow("Low color", lowColorButton);
    layout->addRow("Mid color", midColorButton);
    layout->addRow("High color", highColorButton);

    connect(rangeCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [minSpin, midSpin, maxSpin, modeCombo](int index) {
        const bool fixed = index == 1;
        minSpin->setEnabled(fixed);
        midSpin->setEnabled(fixed && modeCombo->currentIndex() == 0);
        maxSpin->setEnabled(fixed);
    });
    connect(modeCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [midColorButton, midSpin, rangeCombo](int index) {
        midColorButton->setEnabled(index == 0);
        midSpin->setEnabled(index == 0 && rangeCombo->currentIndex() == 1);
    });
    connect(lowColorButton, &QPushButton::clicked, &dialog, [this, lowColorButton, &lowColor, updateColorButton]() mutable {
        const QColor selected = QColorDialog::getColor(lowColor, this, "Select low gradient color");
        if (selected.isValid()) {
            lowColor = selected;
            updateColorButton(lowColorButton, lowColor);
        }
    });
    connect(midColorButton, &QPushButton::clicked, &dialog, [this, midColorButton, &midColor, updateColorButton]() mutable {
        const QColor selected = QColorDialog::getColor(midColor, this, "Select mid gradient color");
        if (selected.isValid()) {
            midColor = selected;
            updateColorButton(midColorButton, midColor);
        }
    });
    connect(highColorButton, &QPushButton::clicked, &dialog, [this, highColorButton, &highColor, updateColorButton]() mutable {
        const QColor selected = QColorDialog::getColor(highColor, this, "Select high gradient color");
        if (selected.isValid()) {
            highColor = selected;
            updateColorButton(highColorButton, highColor);
        }
    });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const bool fixed = rangeCombo->currentIndex() == 1;
    m_fixedScaleCheck->setChecked(fixed);
    m_gradientModeCombo->setCurrentText(fixed ? (modeCombo->currentIndex() == 0 ? "Fixed 3 points" : "Fixed 2 points") : "Auto");
    m_scaleMinSpin->setValue(minSpin->value());
    m_scaleMaxSpin->setValue(maxSpin->value());
    m_diffLimitSpin->setValue(diffSpin->value());
    m_gradientLowSpin->setValue(minSpin->value());
    m_gradientMidSpin->setValue(midSpin->value());
    m_gradientHighSpin->setValue(maxSpin->value());
    m_gradientColors = {lowColor, midColor, highColor};
    updateGradientButtonStyles();
    refreshViews();
}

void DepTab::editChartSettings()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Chart Settings");
    auto *layout = new QFormLayout(&dialog);

    auto *scaleMode = new QComboBox(&dialog);
    scaleMode->addItem("Current step auto scale");
    scaleMode->addItem("All steps auto scale");
    scaleMode->addItem("Fixed Y range");
    scaleMode->setCurrentIndex(std::clamp(m_profileYScaleMode, 0, scaleMode->count() - 1));

    auto *minSpin = new QDoubleSpinBox(&dialog);
    auto *maxSpin = new QDoubleSpinBox(&dialog);
    for (QDoubleSpinBox *spin : {minSpin, maxSpin}) {
        spin->setRange(-1.0e30, 1.0e30);
        spin->setDecimals(8);
    }
    minSpin->setValue(m_profileYMin);
    maxSpin->setValue(m_profileYMax);
    minSpin->setEnabled(scaleMode->currentIndex() == 2);
    maxSpin->setEnabled(scaleMode->currentIndex() == 2);

    auto *xTickSpin = new QDoubleSpinBox(&dialog);
    xTickSpin->setRange(0.0, 10000.0);
    xTickSpin->setDecimals(3);
    xTickSpin->setSingleStep(10.0);
    xTickSpin->setSpecialValueText("Auto");
    xTickSpin->setValue(m_axialTickIntervalCm);

    layout->addRow("Axial profile Y scale", scaleMode);
    layout->addRow("Fixed Y min", minSpin);
    layout->addRow("Fixed Y max", maxSpin);
    layout->addRow("Axial tick step, cm", xTickSpin);

    connect(scaleMode, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [=](int index) {
        minSpin->setEnabled(index == 2);
        maxSpin->setEnabled(index == 2);
    });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addRow(buttons);
    connect(buttons->button(QDialogButtonBox::Ok), &QPushButton::clicked, &dialog, [&] {
        if (scaleMode->currentIndex() == 2 && maxSpin->value() <= minSpin->value()) {
            QMessageBox::warning(&dialog, "Chart Settings", "Fixed Y max must be greater than Fixed Y min.");
            return;
        }
        dialog.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    m_profileYScaleMode = scaleMode->currentIndex();
    m_profileYMin = minSpin->value();
    m_profileYMax = maxSpin->value();
    m_axialTickIntervalCm = xTickSpin->value();
    refreshViews();
}

void DepTab::editAnimationLayoutSettings()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Animation Layout");
    auto *layout = new QFormLayout(&dialog);

    auto *layoutCombo = new QComboBox(&dialog);
    layoutCombo->addItem("Geometry left, graphs stacked");
    layoutCombo->addItem("Geometry right, graphs stacked");
    layoutCombo->addItem("Geometry top, graphs side-by-side");
    layoutCombo->addItem("Geometry bottom, graphs side-by-side");
    layoutCombo->setCurrentIndex(std::clamp(m_animationLayoutMode, 0, layoutCombo->count() - 1));

    auto *showGeometry = new QCheckBox("Geometry", &dialog);
    auto *showProfile = new QCheckBox("Axial profile graph", &dialog);
    auto *showRes = new QCheckBox("RES graph", &dialog);
    showGeometry->setChecked(m_showAnimationGeometry);
    showProfile->setChecked(m_showAnimationProfile);
    showRes->setChecked(m_showAnimationRes);

    layout->addRow("Layout", layoutCombo);
    layout->addRow("Show", showGeometry);
    layout->addRow("", showProfile);
    layout->addRow("", showRes);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addRow(buttons);
    connect(buttons->button(QDialogButtonBox::Ok), &QPushButton::clicked, &dialog, [&] {
        if (!showGeometry->isChecked() && !showProfile->isChecked() && !showRes->isChecked()) {
            QMessageBox::warning(&dialog, "Animation Layout", "Leave at least one animation window visible.");
            return;
        }
        dialog.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    m_animationLayoutMode = layoutCombo->currentIndex();
    m_showAnimationGeometry = showGeometry->isChecked();
    m_showAnimationProfile = showProfile->isChecked();
    m_showAnimationRes = showRes->isChecked();
    applyAnimationLayout();
}

void DepTab::loadFiles()
{
    try {
        m_depA = parseDepFile(m_fileAEdit->text());
        m_resA.reset();
        if (!m_resAEdit->text().trimmed().isEmpty() && QFileInfo::exists(m_resAEdit->text())) {
            m_resA = parseResFile(m_resAEdit->text());
        }
        m_depB.reset();
        m_resB.reset();
        if (m_modeCombo->currentText() == "Comparison" && !m_fileBEdit->text().trimmed().isEmpty() && QFileInfo::exists(m_fileBEdit->text())) {
            m_depB = parseDepFile(m_fileBEdit->text());
        }
        if (m_modeCombo->currentText() == "Comparison" && !m_resBEdit->text().trimmed().isEmpty() && QFileInfo::exists(m_resBEdit->text())) {
            m_resB = parseResFile(m_resBEdit->text());
        }
    } catch (const std::exception &exc) {
        QMessageBox::critical(this, "Case load error", exc.what());
        return;
    }

    if (m_depA && depUsesGSeriesGeometry(*m_depA) && !m_geometryDescription.contains("G1_fuel", Qt::CaseInsensitive)) {
        m_geometryDescription = g1G7GeometryDescription();
        m_icRadialSpin->setValue(1);
    }

    refreshOptions();
    refreshAnimationResOptions();
    refreshViews();
    if (!m_suppressFileNotification && m_filesChangedCallback) {
        m_filesChangedCallback(m_fileAEdit->text(), m_resAEdit->text(), m_fileBEdit->text(), m_resBEdit->text());
    }
}

void DepTab::refreshOptions()
{
    if (!m_depA) {
        return;
    }

    QStringList params = m_depA->availableParams();
    if (m_modeCombo->currentText() == "Comparison" && m_depB) {
        const QStringList bParamList = m_depB->availableParams();
        const QSet<QString> bParams(bParamList.begin(), bParamList.end());
        QStringList common;
        for (const QString &param : params) {
            if (bParams.contains(param)) {
                common.push_back(param);
            }
        }
        params = common;
    }
    if (params.isEmpty()) {
        params.push_back("MDENS");
    }
    const QString oldParam = m_parameterCombo->currentText();
    m_parameterCombo->blockSignals(true);
    m_parameterCombo->clear();
    m_parameterCombo->addItems(params);
    m_parameterCombo->setCurrentText(params.contains(oldParam) ? oldParam : params.first());
    m_parameterCombo->blockSignals(false);

    m_isotopeOptions.clear();
    m_isotopeOptions.push_back({"Sum of isotopes", -1});
    m_isotopeOptions.append(m_depA->availableIsotopes());
    const QString oldIso = m_isotopeCombo->currentText();
    m_isotopeCombo->blockSignals(true);
    m_isotopeCombo->clear();
    for (const auto &option : m_isotopeOptions) {
        m_isotopeCombo->addItem(option.first, option.second);
    }
    const int oldIsoIndex = m_isotopeCombo->findText(oldIso);
    m_isotopeCombo->setCurrentIndex(oldIsoIndex >= 0 ? oldIsoIndex : 0);
    m_isotopeCombo->blockSignals(false);

    const int steps = std::max(static_cast<int>(m_depA->days.size()), m_depB ? static_cast<int>(m_depB->days.size()) : 0);
    m_timeSlider->setRange(0, std::max(0, steps - 1));

    const QStringList sections = geometryConfig().sectionOrder();
    const QString oldSection = m_historySectionCombo->currentText();
    m_historySectionCombo->blockSignals(true);
    m_historySectionCombo->clear();
    m_historySectionCombo->addItems(sections);
    m_historySectionCombo->setCurrentText(sections.contains(oldSection) ? oldSection : sections.first());
    m_historySectionCombo->blockSignals(false);

    refreshAnimationResOptions();
}

void DepTab::refreshViews()
{
    if (!m_depA) {
        return;
    }
    refreshSummary();
    refreshSnapshot();
    refreshProfiles();
    refreshHistory();
    refreshMapping();
    refreshAnimationResChart();
}

void DepTab::refreshSummary()
{
    QString text = "File A\n" + depSummary(*m_depA);
    if (m_resA) {
        text += QString("\n\nRES A\nPath: %1\nTime steps: %2\nParameters: %3")
                    .arg(m_resA->path)
                    .arg(m_resA->steps)
                    .arg(m_resA->variablesForCurrentSteps().size());
    }
    if (m_depB) {
        text += "\n\nFile B\n" + depSummary(*m_depB);
    }
    if (m_resB) {
        text += QString("\n\nRES B\nPath: %1\nTime steps: %2\nParameters: %3")
                    .arg(m_resB->path)
                    .arg(m_resB->steps)
                    .arg(m_resB->variablesForCurrentSteps().size());
    }
    m_summaryText->setPlainText(text);
    m_timeLabel->setText(timeLabel(m_timeSlider->value()));
    m_statusLabel->setText(QString("%1: %2 for %3")
                               .arg(m_modeCombo->currentText(), m_parameterCombo->currentText(), m_isotopeCombo->currentText()));
}

void DepTab::toggleAnimation()
{
    if (!m_depA) {
        return;
    }
    if (m_animationTimer->isActive()) {
        m_animationTimer->stop();
        m_playButton->setText("Play");
        return;
    }
    m_animationTimer->start(m_animationIntervalSpin->value());
    m_playButton->setText("Pause");
}

void DepTab::advanceAnimation()
{
    const int next = m_timeSlider->value() >= m_timeSlider->maximum() ? m_timeSlider->minimum() : m_timeSlider->value() + 1;
    m_timeSlider->setValue(next);
    m_animationTimer->setInterval(m_animationIntervalSpin->value());
}

QPixmap DepTab::grabAnimationExportFrame()
{
    const bool controlsWereVisible = m_animationControls && m_animationControls->isVisible();
    if (m_animationControls) {
        m_animationControls->hide();
    }
    QCoreApplication::processEvents();
    QPixmap frame = m_animationView->grab();
    if (m_animationControls) {
        m_animationControls->setVisible(controlsWereVisible);
    }
    QCoreApplication::processEvents();
    return frame;
}

int DepTab::renderAnimationFrames(const QString &dir, const QString &prefix)
{
    QDir outDir(dir);
    if (!outDir.exists() && !outDir.mkpath(".")) {
        return -1;
    }

    const bool wasPlaying = m_animationTimer->isActive();
    const int previousStep = m_timeSlider->value();
    m_animationTimer->stop();
    int written = 0;
    for (int frame = m_timeSlider->minimum(); frame <= m_timeSlider->maximum(); ++frame) {
        m_timeSlider->setValue(frame);
        QCoreApplication::processEvents();
        const QString path = outDir.absoluteFilePath(QString("%1_%2.png").arg(prefix).arg(written, 4, 10, QChar('0')));
        if (!grabAnimationExportFrame().save(path, "PNG")) {
            written = -1;
            break;
        }
        ++written;
    }
    m_timeSlider->setValue(previousStep);
    QCoreApplication::processEvents();
    if (wasPlaying) {
        m_animationTimer->start(m_animationIntervalSpin->value());
    }
    return written;
}

void DepTab::exportAnimation()
{
    if (!m_depA) {
        QMessageBox::information(this, "Export animation", "Load Case A first.");
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle("Export Animation");
    auto *layout = new QFormLayout(&dialog);
    auto *formatCombo = new QComboBox(&dialog);
    formatCombo->addItem("Current frame PNG", "current-png");
    formatCombo->addItem("PNG frame sequence", "png-sequence");
    formatCombo->addItem("MP4 video (ffmpeg)", "mp4");
    formatCombo->addItem("Animated GIF (ffmpeg)", "gif");
    formatCombo->addItem("WebM video (ffmpeg)", "webm");
    auto *fpsSpin = new QSpinBox(&dialog);
    fpsSpin->setRange(1, 60);
    fpsSpin->setValue(std::clamp(1000 / std::max(1, m_animationIntervalSpin->value()), 1, 60));
    layout->addRow("Format", formatCombo);
    layout->addRow("FPS", fpsSpin);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Export");
    layout->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const QString format = formatCombo->currentData().toString();
    const QFileInfo depInfo(m_depA->path);
    QString baseName = depInfo.completeBaseName();
    if (baseName.endsWith("_dep", Qt::CaseInsensitive)) {
        baseName.chop(4);
    }
    const QString outputDir = depInfo.exists() ? depInfo.dir().absolutePath() : QDir::currentPath();

    if (format == "current-png") {
        QString path = QFileDialog::getSaveFileName(
            this,
            "Save current animation frame",
            QDir(outputDir).absoluteFilePath(QString("%1_step_%2.png").arg(baseName).arg(m_timeSlider->value(), 4, 10, QChar('0'))),
            "PNG image (*.png);;All files (*.*)");
        if (path.isEmpty()) {
            return;
        }
        if (QFileInfo(path).suffix().isEmpty()) {
            path += ".png";
        }
        if (!grabAnimationExportFrame().save(path, "PNG")) {
            QMessageBox::critical(this, "Export animation", "Cannot save selected PNG file.");
            return;
        }
        m_statusLabel->setText(QString("Saved animation frame: %1").arg(path));
        return;
    }

    if (format == "png-sequence") {
        const QString dir = QFileDialog::getExistingDirectory(this, "Select output folder", outputDir);
        if (dir.isEmpty()) {
            return;
        }
        m_statusLabel->setText("Rendering PNG frame sequence...");
        QCoreApplication::processEvents();
        const int frames = renderAnimationFrames(dir, "animation_frame");
        if (frames < 0) {
            QMessageBox::critical(this, "Export animation", "Cannot write one or more PNG frames.");
            return;
        }
        m_statusLabel->setText(QString("Exported %1 PNG frames to %2").arg(frames).arg(dir));
        return;
    }

    const QString extension = format;
    const QString filter = format == "mp4"
        ? "MP4 video (*.mp4);;All files (*.*)"
        : (format == "gif" ? "GIF animation (*.gif);;All files (*.*)" : "WebM video (*.webm);;All files (*.*)");
    QString path = QFileDialog::getSaveFileName(
        this,
        "Save animation",
        QDir(outputDir).absoluteFilePath(QString("%1_animation.%2").arg(baseName, extension)),
        filter);
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += "." + extension;
    }

    const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) {
        QMessageBox::critical(this, "Export animation", "ffmpeg was not found in PATH. PNG sequence export is still available.");
        return;
    }

    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        QMessageBox::critical(this, "Export animation", "Cannot create a temporary folder for animation frames.");
        return;
    }

    m_statusLabel->setText("Rendering temporary animation frames...");
    QCoreApplication::processEvents();
    const int frames = renderAnimationFrames(tempDir.path(), "frame");
    if (frames < 0) {
        QMessageBox::critical(this, "Export animation", "Cannot write temporary animation frames.");
        return;
    }

    const QString inputPattern = QDir(tempDir.path()).absoluteFilePath("frame_%04d.png");
    QStringList args = {"-y", "-framerate", QString::number(fpsSpin->value()), "-i", inputPattern};
    if (format == "mp4") {
        args << "-vf" << "scale=trunc(iw/2)*2:trunc(ih/2)*2" << "-c:v" << "libx264" << "-pix_fmt" << "yuv420p";
    } else if (format == "gif") {
        args << "-loop" << "0";
    } else if (format == "webm") {
        args << "-c:v" << "libvpx-vp9" << "-pix_fmt" << "yuv420p";
    }
    args << path;

    m_statusLabel->setText(QString("Encoding %1 with ffmpeg...").arg(extension.toUpper()));
    QCoreApplication::processEvents();
    QProcess process;
    process.start(ffmpeg, args);
    if (!process.waitForStarted()) {
        QMessageBox::critical(this, "Export animation", "Cannot start ffmpeg.");
        return;
    }
    process.waitForFinished(-1);
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString errorText = QString::fromLocal8Bit(process.readAllStandardError());
        QMessageBox::critical(this, "Export animation", "ffmpeg failed:\n" + errorText.left(4000));
        return;
    }
    m_statusLabel->setText(QString("Exported animation: %1").arg(path));
}

void DepTab::applyAnimationLayout()
{
    if (!m_animationSplitter || !m_animationGraphsSplitter || !m_animationHeatmap || !m_animationProfileChart || !m_animationResChart) {
        return;
    }

    const int mode = std::clamp(m_animationLayoutMode, 0, 3);
    const bool geometryFirst = mode == 0 || mode == 2;
    const bool horizontalMain = mode == 0 || mode == 1;
    const bool showGeometry = m_showAnimationGeometry;
    const bool showGraphs = m_showAnimationProfile || m_showAnimationRes;
    m_animationSplitter->setOrientation(horizontalMain ? Qt::Horizontal : Qt::Vertical);
    m_animationGraphsSplitter->setOrientation(horizontalMain ? Qt::Vertical : Qt::Horizontal);

    m_animationGraphsSplitter->insertWidget(0, m_animationProfileChart);
    m_animationGraphsSplitter->insertWidget(1, m_animationResChart);
    if (geometryFirst) {
        m_animationSplitter->insertWidget(0, m_animationHeatmap);
        m_animationSplitter->insertWidget(1, m_animationGraphsSplitter);
    } else {
        m_animationSplitter->insertWidget(0, m_animationGraphsSplitter);
        m_animationSplitter->insertWidget(1, m_animationHeatmap);
    }

    m_animationHeatmap->setVisible(showGeometry);
    m_animationGraphsSplitter->setVisible(showGraphs);
    m_animationProfileChart->setVisible(m_showAnimationProfile);
    m_animationResChart->setVisible(m_showAnimationRes);

    if (showGeometry && showGraphs) {
        m_animationSplitter->setSizes({1, 1});
    } else if (geometryFirst) {
        m_animationSplitter->setSizes(showGeometry ? QList<int>{1, 0} : QList<int>{0, 1});
    } else {
        m_animationSplitter->setSizes(showGeometry ? QList<int>{0, 1} : QList<int>{1, 0});
    }

    if (m_showAnimationProfile && m_showAnimationRes) {
        m_animationGraphsSplitter->setSizes({1, 1});
    } else {
        m_animationGraphsSplitter->setSizes(m_showAnimationProfile ? QList<int>{1, 0} : QList<int>{0, 1});
    }
}

void DepTab::refreshSnapshot()
{
    const GeometryConfig config = geometryConfig();
    const QString parameter = m_parameterCombo->currentText();
    const int zai = selectedZai();
    const int timeIndex = m_timeSlider->value();

    const CubeData cubeA = buildGeometryCube(*m_depA, parameter, zai, config);
    int rows = 0;
    int cols = 0;
    QVector<double> snapA = longitudinalSnapshot(cubeA, config, timeIndex, &rows, &cols);
    QVector<double> scaleValues = allFinite(snapA);

    QVector<double> snapB;
    int rowsB = 0;
    int colsB = 0;
    if (m_depB) {
        const CubeData cubeB = buildGeometryCube(*m_depB, parameter, zai, config);
        snapB = longitudinalSnapshot(cubeB, config, timeIndex, &rowsB, &colsB);
        scaleValues.append(allFinite(snapB));
    }

    auto range = finiteRange(scaleValues);
    if (m_fixedScaleCheck->isChecked()) {
        range = {m_scaleMinSpin->value(), m_scaleMaxSpin->value()};
        if (range.second <= range.first) {
            range.second = range.first + 1.0;
        }
    }
    const QVector<QPair<double, QColor>> customStops = gradientStops();
    if (!customStops.isEmpty()) {
        range = {customStops.first().first, customStops.last().first};
    }

    QVector<HeatmapWidget::Panel> panels;
    panels.push_back({QFileInfo(m_depA->path).fileName(), snapA, rows, cols, range.first, range.second, false});

    if (m_depB && rowsB == rows && colsB == cols) {
        panels.push_back({QFileInfo(m_depB->path).fileName(), snapB, rowsB, colsB, range.first, range.second, false});
        QVector<double> diff(snapA.size(), std::numeric_limits<double>::quiet_NaN());
        double maxAbs = 0.0;
        for (int i = 0; i < diff.size() && i < snapB.size(); ++i) {
            if (std::isfinite(snapA[i]) && std::isfinite(snapB[i])) {
                diff[i] = snapA[i] - snapB[i];
                maxAbs = std::max(maxAbs, std::abs(diff[i]));
            }
        }
        double limit = m_diffLimitSpin->value() > 0.0 ? m_diffLimitSpin->value() : maxAbs;
        if (limit <= 0.0) {
            limit = 1.0;
        }
        panels.push_back({"A - B", diff, rows, cols, -limit, limit, true});
    }

    m_heatmap->setShowGrid(m_showGridCheck->isChecked());
    m_heatmap->setGradientStops(customStops);
    m_heatmap->setXTickIntervalCm(m_axialTickIntervalCm);
    m_heatmap->setPanels(panels, globalAxialEdges(config), radialYEdges(config), radialRowLabels(config));
    m_animationHeatmap->setShowGrid(m_showGridCheck->isChecked());
    m_animationHeatmap->setGradientStops(customStops);
    m_animationHeatmap->setXTickIntervalCm(m_axialTickIntervalCm);
    m_animationHeatmap->setPanels(panels, globalAxialEdges(config), radialYEdges(config), radialRowLabels(config));
}

void DepTab::refreshProfiles()
{
    const GeometryConfig config = geometryConfig();
    const QString parameter = m_parameterCombo->currentText();
    const int zai = selectedZai();
    const int timeIndex = m_timeSlider->value();
    const CubeData cube = buildGeometryCube(*m_depA, parameter, zai, config);
    const std::optional<QPair<double, double>> yRange = profileYRange(cube, timeIndex);

    QVector<QLineSeries *> seriesList;
    for (int s = 0; s < cube.sectionCount; ++s) {
        auto *series = new QLineSeries();
        series->setName(cube.sections.value(s));
        for (int a = 0; a < cube.axialCount; ++a) {
            const double y = cube.value(s, a, std::min(timeIndex, std::max(0, cube.timeCount - 1)));
            if (std::isfinite(y)) {
                series->append(cube.axialPositions.value(a, a), y);
            }
        }
        seriesList.push_back(series);
    }
    m_profileChart->setChart(chartWithLineSeries("Axial profiles: File A",
                                                 "Axial position, cm",
                                                 parameter,
                                                 seriesList,
                                                 yRange,
                                                 m_axialTickIntervalCm));

    QVector<QLineSeries *> animationSeries;
    for (int s = 0; s < cube.sectionCount; ++s) {
        auto *series = new QLineSeries();
        series->setName(cube.sections.value(s));
        for (int a = 0; a < cube.axialCount; ++a) {
            const double y = cube.value(s, a, std::min(timeIndex, std::max(0, cube.timeCount - 1)));
            if (std::isfinite(y)) {
                series->append(cube.axialPositions.value(a, a), y);
            }
        }
        animationSeries.push_back(series);
    }
    m_animationProfileChart->setChart(chartWithLineSeries(QString("Axial profiles at %1").arg(timeLabel(timeIndex)),
                                                          "Axial position, cm",
                                                          parameter,
                                                          animationSeries,
                                                          yRange,
                                                          m_axialTickIntervalCm));
}

void DepTab::refreshHistory()
{
    const GeometryConfig config = geometryConfig();
    const QString parameter = m_parameterCombo->currentText();
    const int zai = selectedZai();
    const QString section = m_historySectionCombo->currentText();
    const int slice = m_historySliceSpin->value();

    QVector<QLineSeries *> seriesList;
    auto historyA = extractSlotHistory(*m_depA, parameter, zai, config, section, slice).first;
    auto *seriesA = new QLineSeries();
    seriesA->setName("A");
    for (int i = 0; i < historyA.size() && i < m_depA->days.size(); ++i) {
        if (std::isfinite(historyA[i])) {
            seriesA->append(m_depA->days[i], historyA[i]);
        }
    }
    seriesList.push_back(seriesA);

    if (m_depB) {
        auto historyB = extractSlotHistory(*m_depB, parameter, zai, config, section, slice).first;
        auto *seriesB = new QLineSeries();
        seriesB->setName("B");
        for (int i = 0; i < historyB.size() && i < m_depB->days.size(); ++i) {
            if (std::isfinite(historyB[i])) {
                seriesB->append(m_depB->days[i], historyB[i]);
            }
        }
        seriesList.push_back(seriesB);
    }

    m_historyChart->setChart(chartWithLineSeries(QString("Time history for %1 slice %2").arg(section).arg(slice), "Days", parameter, seriesList));
}

void DepTab::refreshMapping()
{
    const auto slotMap = buildGeometrySlots(*m_depA, geometryConfig());
    int rowCount = 0;
    for (const QVector<GeometrySlot> &sectionSlots : slotMap) {
        rowCount += sectionSlots.size();
    }
    m_mappingTable->setRowCount(rowCount);
    int row = 0;
    for (const QString &section : slotMap.keys()) {
        for (const GeometrySlot &slot : slotMap.value(section)) {
            const QStringList values = {
                slot.section,
                QString::number(slot.globalAxialIndex),
                slot.sourceFamily,
                QString::number(slot.sourceAxialIndex),
                QString::number(slot.sourceMaterialIndex),
                slot.materialName.isEmpty() ? "-" : slot.materialName,
            };
            for (int col = 0; col < values.size(); ++col) {
                m_mappingTable->setItem(row, col, new QTableWidgetItem(values[col]));
            }
            ++row;
        }
    }
}

void DepTab::refreshAnimationResOptions()
{
    if (!m_resA || m_animationResXCombo == nullptr || m_animationResYCombo == nullptr) {
        return;
    }

    const QString oldX = m_animationResXCombo->currentText();
    const QString oldY = m_animationResYCombo->currentText();
    m_animationResVariables = m_resA->variablesForCurrentSteps();
    const QStringList variables = m_animationResVariables;
    const QString xQuery = m_animationResXSearchEdit ? m_animationResXSearchEdit->text().trimmed().toUpper() : QString();
    const QString yQuery = m_animationResSearchEdit ? m_animationResSearchEdit->text().trimmed().toUpper() : QString();
    QStringList filteredX;
    QStringList filteredY;
    for (const QString &variable : variables) {
        if (xQuery.isEmpty() || variable.contains(xQuery)) {
            filteredX.push_back(variable);
        }
        if (yQuery.isEmpty() || variable.contains(yQuery)) {
            filteredY.push_back(variable);
        }
    }

    m_animationResXCombo->blockSignals(true);
    m_animationResYCombo->blockSignals(true);
    m_animationResXCombo->clear();
    m_animationResYCombo->clear();
    m_animationResXCombo->addItems(filteredX);
    m_animationResYCombo->addItems(filteredY);

    const QString defaultX = variables.contains("BURNUP") ? "BURNUP" : (variables.contains("BURN_DAYS") ? "BURN_DAYS" : (variables.isEmpty() ? QString() : variables.first()));
    const QString defaultY = variables.contains("ABS_KEFF") ? "ABS_KEFF" : (variables.contains("ANA_KEFF") ? "ANA_KEFF" : (variables.isEmpty() ? QString() : variables.first()));
    if (filteredX.contains(oldX)) {
        m_animationResXCombo->setCurrentText(oldX);
    } else if (filteredX.contains(defaultX)) {
        m_animationResXCombo->setCurrentText(defaultX);
    } else if (!filteredX.isEmpty()) {
        m_animationResXCombo->setCurrentText(filteredX.first());
    }
    if (filteredY.contains(oldY)) {
        m_animationResYCombo->setCurrentText(oldY);
    } else if (filteredY.contains(defaultY)) {
        m_animationResYCombo->setCurrentText(defaultY);
    } else if (!filteredY.isEmpty()) {
        m_animationResYCombo->setCurrentText(filteredY.first());
    }
    m_animationResYCombo->blockSignals(false);
    m_animationResXCombo->blockSignals(false);

    refreshAnimationResColumns();
}

void DepTab::refreshAnimationResColumns()
{
    if (!m_resA || m_animationResYCombo == nullptr || m_animationResColumnCombo == nullptr) {
        return;
    }

    const QString variable = m_animationResYCombo->currentText();
    const QString oldColumn = m_animationResColumnCombo->currentText();
    m_animationResColumnCombo->blockSignals(true);
    m_animationResColumnCombo->clear();
    for (int i = 0; i < m_resA->maxColumns(variable); ++i) {
        m_animationResColumnCombo->addItem(animationResColumnLabel(variable, i));
    }
    const int oldIndex = m_animationResColumnCombo->findText(oldColumn);
    m_animationResColumnCombo->setCurrentIndex(oldIndex >= 0 ? oldIndex : 0);
    m_animationResColumnCombo->blockSignals(false);
}

void DepTab::refreshAnimationResChart()
{
    if (!m_animationResChart) {
        return;
    }

    auto *chart = new QChart();
    chart->legend()->setVisible(true);

    if (!m_resA || m_animationResXCombo->currentText().isEmpty() || m_animationResYCombo->currentText().isEmpty()) {
        chart->setTitle("RES parameter at selected burnup step");
        m_animationResChart->setChart(chart);
        return;
    }

    const QString xVar = m_animationResXCombo->currentText();
    const QString yVar = m_animationResYCombo->currentText();
    const int yCol = selectedAnimationResColumn();
    const QVector<double> x = m_resA->column(xVar, 0);
    const QVector<double> y = m_resA->column(yVar, yCol);
    const QVector<double> yerr = (yCol % 2 == 0) ? m_resA->errorForColumn(yVar, yCol) : QVector<double>{};
    const int count = std::min(static_cast<int>(x.size()), static_cast<int>(y.size()));
    const int currentIndex = std::clamp(m_timeSlider->value(), 0, std::max(0, count - 1));

    auto *series = new QLineSeries();
    series->setName(QString("%1[%2]").arg(yVar).arg(yCol + 1));
    QVector<double> cleanX;
    QVector<double> cleanY;
    struct ErrorBar {
        double x = 0.0;
        double y = 0.0;
        double err = 0.0;
    };
    QVector<ErrorBar> errorBars;
    for (int i = 0; i < count; ++i) {
        if (std::isfinite(x[i]) && std::isfinite(y[i])) {
            series->append(x[i], y[i]);
            cleanX.push_back(x[i]);
            cleanY.push_back(y[i]);
            const double err = yerr.value(i, 0.0);
            if (std::isfinite(err) && err > 0.0) {
                cleanY.push_back(y[i] - err);
                cleanY.push_back(y[i] + err);
                errorBars.push_back({x[i], y[i], err});
            }
        }
    }
    chart->addSeries(series);

    auto *highlight = new QScatterSeries();
    highlight->setName("Current step");
    highlight->setMarkerShape(QScatterSeries::MarkerShapeCircle);
    highlight->setMarkerSize(8.0);
    highlight->setColor(QColor("#f59e0b"));
    highlight->setBorderColor(QColor("#7c2d12"));
    if (currentIndex < count && std::isfinite(x[currentIndex]) && std::isfinite(y[currentIndex])) {
        highlight->append(x[currentIndex], y[currentIndex]);
        highlight->setPointLabelsVisible(true);
        highlight->setPointLabelsFormat(QString("step %1: @yPoint").arg(currentIndex));
        QFont labelFont = highlight->pointLabelsFont();
        labelFont.setPointSize(8);
        highlight->setPointLabelsFont(labelFont);
        highlight->setPointLabelsColor(QColor("#333333"));
        cleanX.push_back(x[currentIndex]);
        cleanY.push_back(y[currentIndex]);
    }
    chart->addSeries(highlight);

    const bool showCriticalLine = variableLooksLikeKeffOrKinf(yVar);
    if (showCriticalLine) {
        cleanY.push_back(1.0);
    }
    const auto xRange = finiteRangeForChart(cleanX);
    const auto yRange = finiteRangeForChart(cleanY);
    const double xPad = (xRange.second - xRange.first) * 0.03;
    const double yPad = (yRange.second - yRange.first) * 0.08;

    auto *axisX = new QValueAxis();
    auto *axisY = new QValueAxis();
    axisX->setTitleText(xVar);
    axisY->setTitleText(QString("%1, column %2").arg(yVar).arg(yCol + 1));
    axisX->setRange(xRange.first - xPad, xRange.second + xPad);
    axisY->setRange(yRange.first - yPad, yRange.second + yPad);
    chart->addAxis(axisX, Qt::AlignBottom);
    chart->addAxis(axisY, Qt::AlignLeft);

    if (showCriticalLine) {
        auto *criticalLine = new QLineSeries();
        criticalLine->setName("k = 1");
        QPen pen(QColor("#5b6472"));
        pen.setStyle(Qt::DashLine);
        pen.setWidthF(1.2);
        criticalLine->setPen(pen);
        criticalLine->append(xRange.first - xPad, 1.0);
        criticalLine->append(xRange.second + xPad, 1.0);
        chart->addSeries(criticalLine);
    }

    const double capWidth = std::max((xRange.second - xRange.first) * 0.006, 1.0e-12);
    for (const ErrorBar &bar : errorBars) {
        const double low = bar.y - bar.err;
        const double high = bar.y + bar.err;
        const QList<QPair<QPointF, QPointF>> segments = {
            {QPointF(bar.x, low), QPointF(bar.x, high)},
            {QPointF(bar.x - capWidth, low), QPointF(bar.x + capWidth, low)},
            {QPointF(bar.x - capWidth, high), QPointF(bar.x + capWidth, high)},
        };
        for (const auto &segment : segments) {
            auto *errSeries = new QLineSeries();
            errSeries->setName("__errorbar");
            QColor color("#1f77b4");
            color.setAlpha(155);
            errSeries->setColor(color);
            errSeries->append(segment.first);
            errSeries->append(segment.second);
            chart->addSeries(errSeries);
        }
    }

    for (QAbstractSeries *chartSeries : chart->series()) {
        chartSeries->attachAxis(axisX);
        chartSeries->attachAxis(axisY);
    }
    for (QLegendMarker *marker : chart->legend()->markers()) {
        if (marker->series() && marker->series()->name() == "__errorbar") {
            marker->setVisible(false);
        }
    }
    chart->setTitle(QString("RES: %1 at %2").arg(yVar, timeLabel(currentIndex)));
    m_animationResChart->setChart(chart);
}

void DepTab::chooseGradientColor(int stopIndex)
{
    if (stopIndex < 0 || stopIndex >= m_gradientColors.size()) {
        return;
    }
    const QColor chosen = QColorDialog::getColor(m_gradientColors[stopIndex], this, "Select gradient color");
    if (!chosen.isValid()) {
        return;
    }
    m_gradientColors[stopIndex] = chosen;
    updateGradientButtonStyles();
    refreshViews();
}

void DepTab::updateGradientButtonStyles()
{
    const QVector<QPushButton *> buttons = {m_gradientLowButton, m_gradientMidButton, m_gradientHighButton};
    for (int i = 0; i < buttons.size() && i < m_gradientColors.size(); ++i) {
        if (!buttons[i]) {
            continue;
        }
        const QColor color = m_gradientColors[i];
        const QColor text = color.lightness() < 120 ? Qt::white : Qt::black;
        buttons[i]->setStyleSheet(QString("background-color:%1;color:%2;").arg(color.name(), text.name()));
    }
}

QVector<QPair<double, QColor>> DepTab::gradientStops() const
{
    if (!m_gradientModeCombo || m_gradientModeCombo->currentText() == "Auto") {
        return {};
    }
    QVector<QPair<double, QColor>> stops;
    stops.push_back({m_gradientLowSpin->value(), m_gradientColors.value(0, QColor("#1b0c59"))});
    if (m_gradientModeCombo->currentText() == "Fixed 3 points") {
        stops.push_back({m_gradientMidSpin->value(), m_gradientColors.value(1, QColor("#2fbf71"))});
    }
    stops.push_back({m_gradientHighSpin->value(), m_gradientColors.value(2, QColor("#ffd84d"))});
    std::sort(stops.begin(), stops.end(), [](const auto &a, const auto &b) {
        return a.first < b.first;
    });
    return stops;
}

QString DepTab::animationResColumnLabel(const QString &variable, int index) const
{
    const SeriesMeta meta = m_resA ? m_resA->meta.value(variable, {}) : SeriesMeta{};
    const int n = index + 1;
    if (index % 2 == 0) {
        return QString("%1: value %2").arg(n).arg(index / 2 + 1);
    }
    if (meta.errorKind == "absolute") {
        return QString("%1: abs.err %2").arg(n).arg(index / 2 + 1);
    }
    if (meta.errorKind == "relative") {
        return QString("%1: rel.err %2").arg(n).arg(index / 2 + 1);
    }
    return QString("%1: column %1").arg(n);
}

int DepTab::selectedAnimationResColumn() const
{
    const QString text = m_animationResColumnCombo ? m_animationResColumnCombo->currentText() : QString();
    bool ok = false;
    const int value = text.section(':', 0, 0).toInt(&ok);
    return ok ? value - 1 : 0;
}

GeometryConfig DepTab::geometryConfig() const
{
    GeometryConfig config;
    config.brStartCm = m_brStartSpin->value();
    config.brEndCm = m_brEndSpin->value();
    config.brSubzones = m_brSubzonesSpin->value();
    config.igStartCm = m_igStartSpin->value();
    config.igEndCm = m_igEndSpin->value();
    config.igSubzones = m_igSubzonesSpin->value();
    config.icRadialSubzones = m_icRadialSpin->value();
    config.innerCoreRadiusCm = m_icRadiusSpin->value();
    config.outerCoreThicknessCm = m_ocThicknessSpin->value();
    QString parseError;
    config.divisions = parseGeometryDescription(m_geometryDescription, &parseError);
    return config;
}

std::optional<QPair<double, double>> DepTab::profileYRange(const CubeData &cube, int timeIndex) const
{
    if (m_profileYScaleMode == 0) {
        return std::nullopt;
    }
    if (m_profileYScaleMode == 2) {
        if (m_profileYMax > m_profileYMin) {
            return QPair<double, double>{m_profileYMin, m_profileYMax};
        }
        return QPair<double, double>{m_profileYMin, m_profileYMin + 1.0};
    }

    QVector<double> values;
    if (m_profileYScaleMode == 1) {
        values.reserve(cube.values.size());
        for (double value : cube.values) {
            if (std::isfinite(value)) {
                values.push_back(value);
            }
        }
    } else {
        const int safeTime = std::clamp(timeIndex, 0, std::max(0, cube.timeCount - 1));
        for (int s = 0; s < cube.sectionCount; ++s) {
            for (int a = 0; a < cube.axialCount; ++a) {
                const double value = cube.value(s, a, safeTime);
                if (std::isfinite(value)) {
                    values.push_back(value);
                }
            }
        }
    }

    if (values.isEmpty()) {
        return std::nullopt;
    }
    auto range = finiteRange(values);
    const double pad = (range.second - range.first) * 0.06;
    return QPair<double, double>{range.first - pad, range.second + pad};
}

int DepTab::selectedZai() const
{
    return m_isotopeCombo->currentData().toInt();
}

QString DepTab::timeLabel(int index) const
{
    if (!m_depA || m_depA->days.isEmpty()) {
        return "Step: -";
    }
    const int safe = std::clamp(index, 0, static_cast<int>(m_depA->days.size()) - 1);
    return QString("Step: %1 | Day: %2").arg(safe).arg(m_depA->days[safe], 0, 'f', 1);
}

QPair<double, double> DepTab::finiteRange(const QVector<double> &values, double fallbackMin, double fallbackMax)
{
    if (values.isEmpty()) {
        return {fallbackMin, fallbackMax};
    }
    double minValue = values.first();
    double maxValue = values.first();
    for (double value : values) {
        minValue = std::min(minValue, value);
        maxValue = std::max(maxValue, value);
    }
    if (std::abs(maxValue - minValue) < 1.0e-30) {
        maxValue = minValue + 1.0;
    }
    return {minValue, maxValue};
}
