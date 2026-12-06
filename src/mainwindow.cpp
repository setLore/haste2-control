// SPDX-License-Identifier: MIT
#include "mainwindow.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QRadioButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QVBoxLayout>

#include "settings_store.h"
#include "worker.h"

using namespace haste2;

namespace {
QColor toQColor(const Rgb &c) { return QColor(c.r, c.g, c.b); }
Rgb fromQColor(const QColor &c) { return {uint8_t(c.red()), uint8_t(c.green()), uint8_t(c.blue())}; }
}  // namespace

// ---------------------------------------------------------------- ColorButton

ColorButton::ColorButton(QWidget *parent) : QPushButton(parent) {
    setFixedSize(44, 26);
    setToolTip(tr("Choose colour"));
    connect(this, &QPushButton::clicked, this, &ColorButton::pick);
}

void ColorButton::setRgb(const Rgb &c) {
    rgb_ = c;
    setStyleSheet(QString("background-color: #%1; border: 1px solid palette(mid); border-radius: 4px;")
                      .arg(hex(c)));
}

void ColorButton::pick() {
    const QColor c = QColorDialog::getColor(toQColor(rgb_), this, tr("Choose colour"));
    if (c.isValid()) {
        setRgb(fromQColor(c));
        emit edited();
    }
}

// ---------------------------------------------------------------- MainWindow

MainWindow::MainWindow() {
    setWindowTitle(tr("Haste 2 Control"));
    setWindowIcon(QIcon::fromTheme("haste2-control", QIcon(":/haste2-control.png")));
    state_ = loadSettings();
    buildUi();
    load(state_);
    setDirty(false);

    qRegisterMetaType<Settings>();
    worker_ = new DeviceWorker;
    worker_->moveToThread(&thread_);
    connect(&thread_, &QThread::started, worker_, &DeviceWorker::start);
    connect(&thread_, &QThread::finished, worker_, &QObject::deleteLater);

    connect(worker_, &DeviceWorker::receiverChanged, this, [this](bool present, const QString &msg) {
        if (!present) {
            status_->setText("⚠ " + msg);
            battery_->setEnabled(false);
        } else {
            status_->setText(tr("Receiver found, waiting for the mouse…"));
        }
    });
    connect(worker_, &DeviceWorker::linkChanged, this, [this](bool up) {
        status_->setText(up ? tr("🟢 Mouse connected") : tr("🟡 Mouse asleep. Move it to wake it."));
        battery_->setEnabled(up);
    });
    connect(worker_, &DeviceWorker::batteryChanged, this, [this](int pct, bool charging, int mv) {
        battery_->setValue(pct);
        battery_->setFormat(tr("Battery %p%") + (charging ? " ⚡" : ""));
        battery_->setToolTip(tr("%1 mV%2").arg(mv).arg(charging ? tr(", charging") : QString()));
    });
    connect(worker_, &DeviceWorker::settingsRead, this, [this](const Settings &s) {
        // The LED and sensor options can't be read back, keep our remembered values for those.
        Settings merged = state_;
        merged.pollHz = s.pollHz;
        merged.active = s.active;
        merged.levels = s.levels;
        state_ = merged;
        if (!dirty_) load(state_);
        statusBar()->showMessage(tr("Loaded the settings stored on the mouse."), 4000);
    });
    connect(worker_, &DeviceWorker::activeLevelChanged, this, [this](int level) {
        state_.active = level;
        loading_ = true;
        rows_[level].active->setChecked(true);
        loading_ = false;
        statusBar()->showMessage(
            tr("DPI button: level %1 (%2 DPI)").arg(level + 1).arg(state_.levels[level].dpi), 4000);
    });
    connect(worker_, &DeviceWorker::saveFinished, this, [this](bool ok, const QString &msg) {
        saving_ = false;
        if (ok) {
            state_ = collect();
            setDirty(false);
        } else {
            setDirty(true);
        }
        statusBar()->showMessage(msg, 6000);
    });
    thread_.start();
}

MainWindow::~MainWindow() {
    thread_.quit();
    thread_.wait(3000);
}

void MainWindow::buildUi() {
    auto *root = new QWidget;
    setCentralWidget(root);
    auto *lay = new QVBoxLayout(root);

    // Status row
    auto *top = new QHBoxLayout;
    status_ = new QLabel(tr("Looking for the receiver…"));
    battery_ = new QProgressBar;
    battery_->setRange(0, 100);
    battery_->setValue(0);
    battery_->setFormat(tr("Battery %p%"));
    battery_->setFixedWidth(170);
    battery_->setEnabled(false);
    top->addWidget(status_, 1);
    top->addWidget(battery_);
    lay->addLayout(top);

    // DPI levels
    auto *dpiBox = new QGroupBox(tr("DPI levels"));
    auto *g = new QGridLayout(dpiBox);
    const QStringList heads{tr("Active"), tr("On"), tr("DPI"), tr("Colour")};
    for (int c = 0; c < heads.size(); ++c) g->addWidget(new QLabel("<b>" + heads[c] + "</b>"), 0, c);
    activeGroup_ = new QButtonGroup(this);
    for (int i = 0; i < kLevels; ++i) {
        Row &r = rows_[i];
        r.active = new QRadioButton(QString::number(i + 1));
        r.enabled = new QCheckBox;
        r.dpi = new QSpinBox;
        r.dpi->setRange(200, 26000);
        r.dpi->setSingleStep(50);
        r.dpi->setSuffix(tr(" DPI"));
        r.dpi->setKeyboardTracking(false);
        r.dpi->setMinimumWidth(120);
        r.color = new ColorButton;
        activeGroup_->addButton(r.active, i);
        g->addWidget(r.active, i + 1, 0);
        g->addWidget(r.enabled, i + 1, 1);
        g->addWidget(r.dpi, i + 1, 2);
        g->addWidget(r.color, i + 1, 3);
        connect(r.active, &QRadioButton::toggled, this, &MainWindow::markDirty);
        connect(r.enabled, &QCheckBox::toggled, this, &MainWindow::markDirty);
        connect(r.dpi, &QSpinBox::valueChanged, this, &MainWindow::markDirty);
        connect(r.color, &ColorButton::edited, this, &MainWindow::markDirty);
    }
    auto *dpiHint = new QLabel(tr("The DPI button cycles through the levels that are on; the LED flashes the level's colour."));
    dpiHint->setStyleSheet("color: palette(placeholder-text);");
    dpiHint->setWordWrap(true);
    g->addWidget(dpiHint, kLevels + 1, 0, 1, 5);
    g->setColumnStretch(4, 1);
    lay->addWidget(dpiBox);

    // Performance + LED
    auto *mid = new QHBoxLayout;
    auto *perf = new QGroupBox(tr("Performance"));
    auto *f = new QFormLayout(perf);
    poll_ = new QComboBox;
    for (int hz : {1000, 500, 250, 125}) poll_->addItem(tr("%1 Hz").arg(hz), hz);
    lift_ = new QComboBox;
    lift_->addItem(tr("1 mm"), 1);
    lift_->addItem(tr("2 mm"), 2);
    snap_ = new QCheckBox(tr("Angle snapping"));
    f->addRow(tr("Polling rate"), poll_);
    f->addRow(tr("Lift-off distance"), lift_);
    f->addRow(snap_);
    connect(poll_, &QComboBox::currentIndexChanged, this, &MainWindow::markDirty);
    connect(lift_, &QComboBox::currentIndexChanged, this, &MainWindow::markDirty);
    connect(snap_, &QCheckBox::toggled, this, &MainWindow::markDirty);
    mid->addWidget(perf);

    auto *light = new QGroupBox(tr("LED"));
    auto *f2 = new QFormLayout(light);
    led_ = new ColorButton;
    connect(led_, &ColorButton::edited, this, &MainWindow::markDirty);
    auto *off = new QPushButton(tr("Off"));
    connect(off, &QPushButton::clicked, this, [this] {
        led_->setRgb({});
        markDirty();
    });
    auto *row = new QHBoxLayout;
    row->addWidget(led_);
    row->addWidget(off);
    row->addStretch();
    f2->addRow(tr("Colour"), row);
    auto *hint = new QLabel(tr("Shown all the time. A DPI press\nbriefly shows the level colour."));
    hint->setStyleSheet("color: palette(placeholder-text);");
    f2->addRow(hint);
    mid->addWidget(light);
    mid->addStretch();
    lay->addLayout(mid);

    // Buttons
    auto *btns = new QHBoxLayout;
    auto *note = new QLabel(tr("Everything is stored on the mouse and works on any PC."));
    note->setStyleSheet("color: palette(placeholder-text);");
    revertBtn_ = new QPushButton(tr("Revert"));
    saveBtn_ = new QPushButton(tr("Save to mouse"));
    saveBtn_->setDefault(true);
    connect(revertBtn_, &QPushButton::clicked, this, &MainWindow::revert);
    connect(saveBtn_, &QPushButton::clicked, this, &MainWindow::save);
    btns->addWidget(note, 1);
    btns->addWidget(revertBtn_);
    btns->addWidget(saveBtn_);
    lay->addLayout(btns);

    setStatusBar(new QStatusBar);
}

void MainWindow::load(const Settings &s) {
    loading_ = true;
    for (int i = 0; i < kLevels; ++i) {
        rows_[i].dpi->setValue(s.levels[i].dpi);
        rows_[i].enabled->setChecked(s.levels[i].enabled);
        rows_[i].color->setRgb(s.levels[i].color);
        rows_[i].active->setChecked(i == s.active);
    }
    poll_->setCurrentIndex(poll_->findData(s.pollHz));
    lift_->setCurrentIndex(lift_->findData(s.liftMm));
    snap_->setChecked(s.angleSnap);
    led_->setRgb(s.led);
    loading_ = false;
}

Settings MainWindow::collect() const {
    Settings s = state_;
    for (int i = 0; i < kLevels; ++i)
        s.levels[i] = {rows_[i].dpi->value() / 50 * 50, rows_[i].color->rgb(), rows_[i].enabled->isChecked()};
    s.active = qMax(0, activeGroup_->checkedId());
    s.pollHz = poll_->currentData().toInt();
    s.liftMm = lift_->currentData().toInt();
    s.angleSnap = snap_->isChecked();
    s.led = led_->rgb();
    return s;
}

void MainWindow::markDirty() {
    if (!loading_) setDirty(true);
}

void MainWindow::setDirty(bool dirty) {
    dirty_ = dirty;
    saveBtn_->setEnabled(dirty && !saving_);
    revertBtn_->setEnabled(dirty && !saving_);
    setWindowTitle(tr("Haste 2 Control") + (dirty ? " •" : ""));
}

void MainWindow::save() {
    const Settings s = collect();
    bool any = false;
    for (const Level &l : s.levels) any |= l.enabled;
    if (!any) return void(QMessageBox::warning(this, windowTitle(), tr("At least one DPI level must be on.")));
    if (!s.levels[s.active].enabled)
        return void(QMessageBox::warning(this, windowTitle(), tr("The active DPI level must be switched on.")));
    saving_ = true;
    setDirty(true);
    statusBar()->showMessage(tr("Saving to the mouse… (move it if it's asleep)"));
    QMetaObject::invokeMethod(worker_, [w = worker_, s] { w->save(s); }, Qt::QueuedConnection);
}

void MainWindow::revert() {
    load(state_);
    setDirty(false);
}

void MainWindow::closeEvent(QCloseEvent *e) {
    if (dirty_ && !saving_ &&
        QMessageBox::question(this, windowTitle(), tr("You have unsaved changes. Quit anyway?")) !=
            QMessageBox::Yes) {
        e->ignore();
        return;
    }
    e->accept();
}
