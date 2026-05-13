#include "ResTab.h"

#include "core/UnifiedEvolution.h"

#include <QtCharts/QAbstractAxis>
#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QLegendMarker>
#include <QtCharts/QLineSeries>
#include <QtCharts/QLogValueAxis>
#include <QtCharts/QValueAxis>

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSplitter>
#include <QTextStream>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace serpent;

namespace {

QString defaultDepPath()
{
    const QString runPath = QDir::current().absoluteFilePath("data/DEP/RUN_STEP25_CURRENT_BURN_dep.m");
    if (QFileInfo::exists(runPath)) {
        return runPath;
    }
    const QString dataPath = QDir::current().absoluteFilePath("data/02.05_RUN_dep.m");
    return QFileInfo::exists(dataPath) ? dataPath : QString();
}

QPair<double, double> rangeOf(const QVector<double> &values, double fallbackMin = 0.0, double fallbackMax = 1.0)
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

QStringList commonVariables(const ResData &a, const std::optional<SerpentCase> &caseB)
{
    QStringList variables = a.variablesForCurrentSteps();
    if (caseB && caseB->res) {
        const QStringList bVariableList = caseB->res->variablesForCurrentSteps();
        const QSet<QString> bVariables(bVariableList.begin(), bVariableList.end());
        QStringList common;
        for (const QString &variable : variables) {
            if (bVariables.contains(variable)) {
                common.push_back(variable);
            }
        }
        return common;
    }
    return variables;
}

bool variableLooksLikeKeffOrKinf(const QString &variable)
{
    const QString upper = variable.toUpper();
    return upper.contains("KEFF") || upper.contains("KINF");
}

} // namespace

ResTab::ResTab(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
    if (QFileInfo::exists(m_resAEdit->text())) {
        loadCases();
    }
}

void ResTab::setCaseFiles(const QString &depA, const QString &resA, const QString &depB, const QString &resB, bool reload)
{
    m_depAEdit->setText(depA);
    m_resAEdit->setText(resA);
    m_depBEdit->setText(depB);
    m_resBEdit->setText(resB);
    if (reload && (!depA.trimmed().isEmpty() || !resA.trimmed().isEmpty())) {
        const bool previous = m_suppressFileNotification;
        m_suppressFileNotification = true;
        loadCases();
        m_suppressFileNotification = previous;
    }
}

void ResTab::setFilesChangedCallback(std::function<void(const QString &, const QString &, const QString &, const QString &)> callback)
{
    m_filesChangedCallback = std::move(callback);
}

void ResTab::buildUi()
{
    auto *rootLayout = new QHBoxLayout(this);
    auto *splitter = new QSplitter(this);
    rootLayout->addWidget(splitter);

    auto *scroll = new QScrollArea(splitter);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *controls = new QWidget(scroll);
    controls->setMinimumWidth(520);
    scroll->setWidget(controls);
    auto *controlLayout = new QVBoxLayout(controls);
    controlLayout->setContentsMargins(8, 8, 8, 8);

    auto *fileBox = new QGroupBox("Cases", controls);
    auto *fileLayout = new QGridLayout(fileBox);
    m_modeCombo = new QComboBox(fileBox);
    m_modeCombo->addItems({"Visualization", "Comparison"});
    m_depAEdit = new QLineEdit(defaultDepPath(), fileBox);
    m_resAEdit = new QLineEdit(pairedResPath(m_depAEdit->text()), fileBox);
    m_depBEdit = new QLineEdit(fileBox);
    m_resBEdit = new QLineEdit(fileBox);
    auto *browseDepA = new QPushButton("Browse", fileBox);
    auto *browseResA = new QPushButton("Browse", fileBox);
    auto *pairA = new QPushButton("Pair", fileBox);
    auto *saveUnifiedA = new QPushButton("Save unified file", fileBox);
    auto *browseDepB = new QPushButton("Browse", fileBox);
    auto *browseResB = new QPushButton("Browse", fileBox);
    auto *pairB = new QPushButton("Pair", fileBox);
    auto *saveUnifiedB = new QPushButton("Save unified file", fileBox);
    auto *load = new QPushButton("Load cases", fileBox);

    fileLayout->addWidget(new QLabel("Mode"), 0, 0, 1, 3);
    fileLayout->addWidget(m_modeCombo, 1, 0, 1, 3);
    fileLayout->addWidget(new QLabel("Case A"), 2, 0, 1, 3);
    fileLayout->addWidget(new QLabel("DEP"), 3, 0);
    fileLayout->addWidget(m_depAEdit, 3, 1);
    fileLayout->addWidget(browseDepA, 3, 2);
    fileLayout->addWidget(new QLabel("RES"), 4, 0);
    fileLayout->addWidget(m_resAEdit, 4, 1);
    fileLayout->addWidget(browseResA, 4, 2);
    fileLayout->addWidget(pairA, 5, 1, 1, 2);
    fileLayout->addWidget(saveUnifiedA, 6, 1, 1, 2);
    fileLayout->addWidget(new QLabel("Case B"), 7, 0, 1, 3);
    fileLayout->addWidget(new QLabel("DEP"), 8, 0);
    fileLayout->addWidget(m_depBEdit, 8, 1);
    fileLayout->addWidget(browseDepB, 8, 2);
    fileLayout->addWidget(new QLabel("RES"), 9, 0);
    fileLayout->addWidget(m_resBEdit, 9, 1);
    fileLayout->addWidget(browseResB, 9, 2);
    fileLayout->addWidget(pairB, 10, 1, 1, 2);
    fileLayout->addWidget(saveUnifiedB, 11, 1, 1, 2);
    fileLayout->addWidget(load, 12, 0, 1, 3);
    fileLayout->setColumnStretch(0, 0);
    fileLayout->setColumnStretch(1, 1);
    controlLayout->addWidget(fileBox);

    auto *xBox = new QGroupBox("X axis", controls);
    auto *xLayout = new QGridLayout(xBox);
    m_xAxisCombo = new QComboBox(xBox);
    m_xColumnCombo = new QComboBox(xBox);
    xLayout->addWidget(new QLabel("Parameter X"), 0, 0);
    xLayout->addWidget(m_xAxisCombo, 1, 0);
    xLayout->addWidget(new QLabel("Column X"), 2, 0);
    xLayout->addWidget(m_xColumnCombo, 3, 0);
    controlLayout->addWidget(xBox);

    auto *yBox = new QGroupBox("Y parameter", controls);
    auto *yLayout = new QVBoxLayout(yBox);
    m_searchEdit = new QLineEdit(yBox);
    m_variableList = new QListWidget(yBox);
    m_yColumnCombo = new QComboBox(yBox);
    yLayout->addWidget(new QLabel("Search"));
    yLayout->addWidget(m_searchEdit);
    yLayout->addWidget(m_variableList, 1);
    yLayout->addWidget(new QLabel("Column Y"));
    yLayout->addWidget(m_yColumnCombo);
    controlLayout->addWidget(yBox, 1);

    auto *optionsBox = new QGroupBox("Options", controls);
    auto *optionsLayout = new QVBoxLayout(optionsBox);
    m_errorBarsCheck = new QCheckBox("Show uncertainty band and export errors", optionsBox);
    m_errorBarsCheck->setChecked(true);
    m_gridCheck = new QCheckBox("Grid", optionsBox);
    m_gridCheck->setChecked(true);
    m_logYCheck = new QCheckBox("Logarithmic Y", optionsBox);
    optionsLayout->addWidget(m_errorBarsCheck);
    optionsLayout->addWidget(m_gridCheck);
    optionsLayout->addWidget(m_logYCheck);
    controlLayout->addWidget(optionsBox);

    auto *plotButton = new QPushButton("Plot", controls);
    auto *csvButton = new QPushButton("Export CSV", controls);
    auto *imageButton = new QPushButton("Save image", controls);
    controlLayout->addWidget(plotButton);
    controlLayout->addWidget(csvButton);
    controlLayout->addWidget(imageButton);

    auto *plotArea = new QWidget(splitter);
    auto *plotLayout = new QVBoxLayout(plotArea);
    plotLayout->setContentsMargins(8, 8, 8, 8);
    m_statusLabel = new QLabel("Load paired Serpent DEP/RES files.", plotArea);
    m_chartView = new QChartView(plotArea);
    m_chartView->setRenderHint(QPainter::Antialiasing);
    plotLayout->addWidget(m_statusLabel);
    plotLayout->addWidget(m_chartView, 1);

    splitter->addWidget(scroll);
    splitter->addWidget(plotArea);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({560, 1040});

    connect(browseDepA, &QPushButton::clicked, this, [this] {
        if (browseFile(m_depAEdit)) {
            autofillResFromDep(m_depAEdit, m_resAEdit);
        }
    });
    connect(browseResA, &QPushButton::clicked, this, [this] {
        if (browseFile(m_resAEdit)) {
            autofillDepFromRes(m_depAEdit, m_resAEdit);
        }
    });
    connect(pairA, &QPushButton::clicked, this, [this] { autofillPair(m_depAEdit, m_resAEdit); });
    connect(saveUnifiedA, &QPushButton::clicked, this, [this] { saveUnifiedEvolution(m_depAEdit, m_resAEdit, "Case A"); });
    connect(browseDepB, &QPushButton::clicked, this, [this] {
        if (browseFile(m_depBEdit)) {
            autofillResFromDep(m_depBEdit, m_resBEdit);
        }
    });
    connect(browseResB, &QPushButton::clicked, this, [this] {
        if (browseFile(m_resBEdit)) {
            autofillDepFromRes(m_depBEdit, m_resBEdit);
        }
    });
    connect(pairB, &QPushButton::clicked, this, [this] { autofillPair(m_depBEdit, m_resBEdit); });
    connect(saveUnifiedB, &QPushButton::clicked, this, [this] { saveUnifiedEvolution(m_depBEdit, m_resBEdit, "Case B"); });
    connect(load, &QPushButton::clicked, this, &ResTab::loadCases);
    connect(plotButton, &QPushButton::clicked, this, &ResTab::plotSelected);
    connect(csvButton, &QPushButton::clicked, this, &ResTab::exportCsv);
    connect(imageButton, &QPushButton::clicked, this, &ResTab::saveImage);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &ResTab::updateVariableList);
    connect(m_xAxisCombo, &QComboBox::currentTextChanged, this, &ResTab::updateXComponents);
    connect(m_variableList, &QListWidget::currentTextChanged, this, &ResTab::updateYComponents);
    connect(m_gridCheck, &QCheckBox::toggled, this, &ResTab::plotSelected);
    connect(m_logYCheck, &QCheckBox::toggled, this, &ResTab::plotSelected);
    connect(m_errorBarsCheck, &QCheckBox::toggled, this, &ResTab::plotSelected);
}

bool ResTab::browseFile(QLineEdit *target)
{
    const QString path = QFileDialog::getOpenFileName(this, "Select Serpent file", target->text(), "Serpent files (*.m);;All files (*.*)");
    if (!path.isEmpty()) {
        target->setText(QFileInfo(path).absoluteFilePath());
        return true;
    }
    return false;
}

void ResTab::autofillPair(QLineEdit *depEdit, QLineEdit *resEdit)
{
    autofillResFromDep(depEdit, resEdit);
    if (depEdit->text().trimmed().isEmpty()) {
        autofillDepFromRes(depEdit, resEdit);
    }
}

void ResTab::autofillResFromDep(QLineEdit *depEdit, QLineEdit *resEdit)
{
    if (!depEdit->text().trimmed().isEmpty()) {
        const QString paired = pairedResPath(depEdit->text());
        resEdit->setText(QFileInfo::exists(paired) ? paired : QString());
    }
}

void ResTab::autofillDepFromRes(QLineEdit *depEdit, QLineEdit *resEdit)
{
    if (!resEdit->text().trimmed().isEmpty()) {
        const QString paired = pairedDepPath(resEdit->text());
        depEdit->setText(QFileInfo::exists(paired) ? paired : QString());
    }
}

void ResTab::saveUnifiedEvolution(QLineEdit *depEdit, QLineEdit *resEdit, const QString &label)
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

void ResTab::loadCases()
{
    try {
        m_caseA = loadCase(m_depAEdit->text(), m_resAEdit->text(), "Case A");
        m_caseB.reset();
        if (m_modeCombo->currentText() == "Comparison"
            && (!m_depBEdit->text().trimmed().isEmpty() || !m_resBEdit->text().trimmed().isEmpty())) {
            m_caseB = loadCase(m_depBEdit->text(), m_resBEdit->text(), "Case B");
        }
    } catch (const std::exception &exc) {
        QMessageBox::critical(this, "Case load error", exc.what());
        return;
    }
    if (!m_caseA->res) {
        QMessageBox::critical(this, "RES load error", "Case A has no RES file.");
        return;
    }

    QStringList variables = commonVariables(*m_caseA->res, m_caseB);
    const QString defaultX = variables.contains("BURNUP") ? "BURNUP" : (variables.contains("BURN_DAYS") ? "BURN_DAYS" : (variables.isEmpty() ? QString() : variables.first()));
    m_xAxisCombo->clear();
    m_xAxisCombo->addItems(variables);
    m_xAxisCombo->setCurrentText(defaultX);
    updateXComponents();
    updateVariableList();

    const QList<QListWidgetItem *> keff = m_variableList->findItems("ABS_KEFF", Qt::MatchExactly);
    if (!keff.isEmpty()) {
        m_variableList->setCurrentItem(keff.first());
    } else if (m_variableList->count() > 0) {
        m_variableList->setCurrentRow(0);
    }
    m_statusLabel->setText(QString("Loaded %1 common RES parameters. Case A steps: %2%3")
                               .arg(variables.size())
                               .arg(m_caseA->res->steps)
                               .arg(m_caseB && m_caseB->res ? QString(", Case B steps: %1").arg(m_caseB->res->steps) : QString()));
    plotSelected();
    if (!m_suppressFileNotification && m_filesChangedCallback) {
        m_filesChangedCallback(m_depAEdit->text(), m_resAEdit->text(), m_depBEdit->text(), m_resBEdit->text());
    }
}

void ResTab::updateVariableList()
{
    if (!m_caseA || !m_caseA->res) {
        return;
    }
    const QString query = m_searchEdit->text().trimmed().toUpper();
    m_variableList->clear();
    for (const QString &name : commonVariables(*m_caseA->res, m_caseB)) {
        if (query.isEmpty() || name.contains(query)) {
            m_variableList->addItem(name);
        }
    }
}

void ResTab::updateXComponents()
{
    if (!m_caseA || !m_caseA->res) {
        return;
    }
    const QString variable = m_xAxisCombo->currentText();
    m_xColumnCombo->clear();
    for (int i = 0; i < m_caseA->res->maxColumns(variable); ++i) {
        m_xColumnCombo->addItem(columnLabel(variable, i));
    }
}

void ResTab::updateYComponents()
{
    if (!m_caseA || !m_caseA->res || !m_variableList->currentItem()) {
        return;
    }
    const QString variable = m_variableList->currentItem()->text();
    m_yColumnCombo->clear();
    for (int i = 0; i < m_caseA->res->maxColumns(variable); ++i) {
        m_yColumnCombo->addItem(columnLabel(variable, i));
    }
}

void ResTab::plotSelected()
{
    if (!m_caseA || !m_caseA->res || !m_variableList->currentItem()) {
        return;
    }

    const QString xVar = m_xAxisCombo->currentText();
    const QString yVar = m_variableList->currentItem()->text();
    const int xCol = selectedColumn(m_xColumnCombo);
    const int yCol = selectedColumn(m_yColumnCombo);

    auto *chart = new QChart();
    chart->setTitle(QString("%1 vs %2").arg(yVar, xVar));
    chart->legend()->setVisible(true);

    QVector<double> allX;
    QVector<double> allY;
    struct ErrorBar {
        double x = 0.0;
        double y = 0.0;
        double err = 0.0;
        QColor color;
    };
    QVector<ErrorBar> errorBars;
    auto addCase = [&](const SerpentCase &runCase, const QString &name, const QColor &color) {
        if (!runCase.res) {
            return CleanSeries{};
        }
        QVector<double> yerr;
        if (m_errorBarsCheck->isChecked() && yCol % 2 == 0) {
            yerr = runCase.res->errorForColumn(yVar, yCol);
        }
        CleanSeries cleaned = cleanSeries(runCase.res->column(xVar, xCol), runCase.res->column(yVar, yCol), yerr);

        auto *series = new QLineSeries();
        series->setName(name);
        series->setColor(color);
        for (int i = 0; i < cleaned.x.size() && i < cleaned.y.size(); ++i) {
            if (!m_logYCheck->isChecked() || cleaned.y[i] > 0.0) {
                series->append(cleaned.x[i], cleaned.y[i]);
                allX.push_back(cleaned.x[i]);
                allY.push_back(cleaned.y[i]);
                if (!cleaned.yerr.isEmpty()) {
                    const double err = cleaned.yerr.value(i, 0.0);
                    allY.push_back(cleaned.y[i] - err);
                    allY.push_back(cleaned.y[i] + err);
                    errorBars.push_back({cleaned.x[i], cleaned.y[i], err, color});
                }
            }
        }
        series->setPointsVisible(true);
        chart->addSeries(series);
        return cleaned;
    };

    m_current = addCase(*m_caseA, "Case A", QColor("#1f77b4"));
    if (m_caseB && m_caseB->res) {
        addCase(*m_caseB, "Case B", QColor("#d62728"));
    }

    const bool showCriticalLine = variableLooksLikeKeffOrKinf(yVar);
    if (showCriticalLine) {
        allY.push_back(1.0);
    }
    const auto xRange = rangeOf(allX);
    auto yRange = rangeOf(allY);
    if (m_logYCheck->isChecked()) {
        QVector<double> positive;
        for (double value : allY) {
            if (value > 0.0) {
                positive.push_back(value);
            }
        }
        yRange = rangeOf(positive, 1.0e-12, 1.0);
    }

    auto *axisX = new QValueAxis();
    axisX->setTitleText(QString("%1, column %2").arg(xVar).arg(xCol + 1));
    axisX->setRange(xRange.first, xRange.second);
    chart->addAxis(axisX, Qt::AlignBottom);

    QAbstractAxis *axisY = nullptr;
    if (m_logYCheck->isChecked()) {
        auto *logAxis = new QLogValueAxis();
        logAxis->setBase(10.0);
        logAxis->setTitleText(QString("%1, column %2").arg(yVar).arg(yCol + 1));
        logAxis->setRange(std::max(1.0e-30, yRange.first), std::max(1.0e-29, yRange.second));
        axisY = logAxis;
    } else {
        auto *valueAxis = new QValueAxis();
        const double pad = (yRange.second - yRange.first) * 0.06;
        valueAxis->setTitleText(QString("%1, column %2").arg(yVar).arg(yCol + 1));
        valueAxis->setRange(yRange.first - pad, yRange.second + pad);
        axisY = valueAxis;
    }
    chart->addAxis(axisY, Qt::AlignLeft);

    if (showCriticalLine) {
        auto *criticalLine = new QLineSeries();
        criticalLine->setName("k = 1");
        QPen pen(QColor("#5b6472"));
        pen.setStyle(Qt::DashLine);
        pen.setWidthF(1.2);
        criticalLine->setPen(pen);
        criticalLine->append(xRange.first, 1.0);
        criticalLine->append(xRange.second, 1.0);
        chart->addSeries(criticalLine);
    }

    const double capWidth = std::max((xRange.second - xRange.first) * 0.006, 1.0e-12);
    for (const ErrorBar &bar : errorBars) {
        const double low = bar.y - bar.err;
        const double high = bar.y + bar.err;
        if (bar.err <= 0.0 || (m_logYCheck->isChecked() && (low <= 0.0 || high <= 0.0))) {
            continue;
        }
        const QList<QPair<QPointF, QPointF>> segments = {
            {QPointF(bar.x, low), QPointF(bar.x, high)},
            {QPointF(bar.x - capWidth, low), QPointF(bar.x + capWidth, low)},
            {QPointF(bar.x - capWidth, high), QPointF(bar.x + capWidth, high)},
        };
        for (const auto &segment : segments) {
            auto *errSeries = new QLineSeries();
            errSeries->setName("__errorbar");
            QColor color = bar.color;
            color.setAlpha(170);
            errSeries->setColor(color);
            errSeries->append(segment.first);
            errSeries->append(segment.second);
            chart->addSeries(errSeries);
        }
    }

    for (QAbstractSeries *series : chart->series()) {
        series->attachAxis(axisX);
        series->attachAxis(axisY);
    }
    m_chartView->setChart(chart);
    m_chartView->chart()->axes(Qt::Horizontal).first()->setGridLineVisible(m_gridCheck->isChecked());
    m_chartView->chart()->axes(Qt::Vertical).first()->setGridLineVisible(m_gridCheck->isChecked());
    for (QLegendMarker *marker : m_chartView->chart()->legend()->markers()) {
        if (marker->series() && marker->series()->name() == "__errorbar") {
            marker->setVisible(false);
        }
    }

    m_statusLabel->setText(QString("Plotted %1 Case A points%2. Y = %3[%4], X = %5[%6].")
                               .arg(m_current.x.size())
                               .arg(m_caseB && m_caseB->res ? ", with Case B comparison" : "")
                               .arg(yVar)
                               .arg(yCol + 1)
                               .arg(xVar)
                               .arg(xCol + 1));
}

void ResTab::exportCsv()
{
    if (m_current.x.isEmpty() || m_current.y.isEmpty()) {
        QMessageBox::information(this, "CSV export", "Build a plot first.");
        return;
    }
    const QString path = QFileDialog::getSaveFileName(this, "Save CSV", QString(), "CSV (*.csv);;All files (*.*)");
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(this, "CSV export", "Cannot write selected file.");
        return;
    }
    QTextStream out(&file);
    out << (m_current.yerr.isEmpty() ? "x_A,y_A\n" : "x_A,y_A,yerr_A\n");
    for (int i = 0; i < m_current.x.size() && i < m_current.y.size(); ++i) {
        out << QString::number(m_current.x[i], 'g', 16) << "," << QString::number(m_current.y[i], 'g', 16);
        if (!m_current.yerr.isEmpty()) {
            out << "," << QString::number(m_current.yerr.value(i, 0.0), 'g', 16);
        }
        out << "\n";
    }
    m_statusLabel->setText("CSV saved: " + path);
}

void ResTab::saveImage()
{
    const QString path = QFileDialog::getSaveFileName(this, "Save plot image", QString(), "PNG (*.png);;All files (*.*)");
    if (path.isEmpty()) {
        return;
    }
    const QPixmap pixmap = m_chartView->grab();
    if (!pixmap.save(path)) {
        QMessageBox::critical(this, "Save image", "Cannot save image.");
        return;
    }
    m_statusLabel->setText("Image saved: " + path);
}

QString ResTab::columnLabel(const QString &variable, int index) const
{
    const SeriesMeta meta = (m_caseA && m_caseA->res) ? m_caseA->res->meta.value(variable, {}) : SeriesMeta{};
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

int ResTab::selectedColumn(const QComboBox *combo) const
{
    const QString text = combo->currentText();
    bool ok = false;
    const int value = text.section(':', 0, 0).toInt(&ok);
    return ok ? value - 1 : 0;
}
