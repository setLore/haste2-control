// SPDX-License-Identifier: MIT
#pragma once

#include <QMainWindow>
#include <QPushButton>
#include <QThread>

#include "device.h"

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QProgressBar;
class QRadioButton;
class QSpinBox;
class DeviceWorker;

// A square button that shows and edits a colour.
class ColorButton : public QPushButton {
    Q_OBJECT
public:
    explicit ColorButton(QWidget *parent = nullptr);
    haste2::Rgb rgb() const { return rgb_; }
    void setRgb(const haste2::Rgb &c);
signals:
    void edited();
private:
    void pick();
    haste2::Rgb rgb_;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    struct Row {
        QRadioButton *active;
        QCheckBox *enabled;
        QSpinBox *dpi;
        ColorButton *color;
    };

    void buildUi();
    void load(const haste2::Settings &s);
    haste2::Settings collect() const;
    void setDirty(bool dirty);
    void markDirty();
    void save();
    void revert();

    haste2::Settings state_;
    bool dirty_ = false;
    bool loading_ = false;
    bool saving_ = false;

    QLabel *status_ = nullptr;
    QProgressBar *battery_ = nullptr;
    QButtonGroup *activeGroup_ = nullptr;
    Row rows_[haste2::kLevels]{};
    QComboBox *poll_ = nullptr;
    QComboBox *lift_ = nullptr;
    QCheckBox *snap_ = nullptr;
    ColorButton *led_ = nullptr;
    QPushButton *saveBtn_ = nullptr;
    QPushButton *revertBtn_ = nullptr;

    QThread thread_;
    DeviceWorker *worker_ = nullptr;
};
