#pragma once

#include <QDialog>

class QCheckBox;
class QDoubleSpinBox;

struct ViewerPreferences {
    double mouseSensitivity = 1.0;
    bool inertia = false;
    double autoRotateSpeed = 6.0;
    bool autoRotateResume = true;
    bool startFullscreen = true;
    bool filmstripVisible = true;

    static ViewerPreferences defaults();
    static ViewerPreferences load();
    void save() const;
};

class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    explicit PreferencesDialog(const ViewerPreferences &current, QWidget *parent = nullptr);
    ViewerPreferences values() const;

private:
    void setValues(const ViewerPreferences &values);
    void restoreDefaults();

    QDoubleSpinBox *m_sensitivity = nullptr;
    QCheckBox *m_inertia = nullptr;
    QDoubleSpinBox *m_autoSpeed = nullptr;
    QCheckBox *m_autoResume = nullptr;
    QCheckBox *m_startFullscreen = nullptr;
    QCheckBox *m_filmstrip = nullptr;
};
