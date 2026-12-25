#include "preferencesdialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QStyle>
#include <QVBoxLayout>
#include <algorithm>

ViewerPreferences ViewerPreferences::defaults()
{
    return ViewerPreferences();
}

ViewerPreferences ViewerPreferences::load()
{
    ViewerPreferences values;
    QSettings settings;
    values.mouseSensitivity = std::clamp(
        settings.value(QStringLiteral("viewer/mouseSensitivity"), values.mouseSensitivity).toDouble(),
        0.2, 3.0);
    values.inertia = settings.value(QStringLiteral("viewer/inertia"), values.inertia).toBool();
    values.autoRotateSpeed = std::clamp(
        settings.value(QStringLiteral("viewer/autoRotateSpeed"), values.autoRotateSpeed).toDouble(),
        1.0, 60.0);
    values.autoRotateResume =
        settings.value(QStringLiteral("viewer/autoRotateResume"), values.autoRotateResume).toBool();
    values.startFullscreen =
        settings.value(QStringLiteral("window/startFullscreen"), values.startFullscreen).toBool();
    values.filmstripVisible =
        settings.value(QStringLiteral("view/filmstripVisible"), values.filmstripVisible).toBool();
    return values;
}

void ViewerPreferences::save() const
{
    QSettings settings;
    settings.setValue(QStringLiteral("viewer/mouseSensitivity"), mouseSensitivity);
    settings.setValue(QStringLiteral("viewer/inertia"), inertia);
    settings.setValue(QStringLiteral("viewer/autoRotateSpeed"), autoRotateSpeed);
    settings.setValue(QStringLiteral("viewer/autoRotateResume"), autoRotateResume);
    settings.setValue(QStringLiteral("window/startFullscreen"), startFullscreen);
    settings.setValue(QStringLiteral("view/filmstripVisible"), filmstripVisible);
}

PreferencesDialog::PreferencesDialog(const ViewerPreferences &current, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("preferencesDialog"));
    setWindowTitle(tr("Preferences"));
    setModal(true);
    setMinimumWidth(430);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 18);
    root->setSpacing(14);

    auto *title = new QLabel(tr("Preferences"), this);
    title->setObjectName(QStringLiteral("dialogTitle"));
    root->addWidget(title);

    auto *navigationTitle = new QLabel(tr("NAVIGATION"), this);
    navigationTitle->setObjectName(QStringLiteral("sectionTitle"));
    root->addWidget(navigationTitle);

    auto *navigationForm = new QFormLayout;
    navigationForm->setContentsMargins(0, 0, 0, 0);
    navigationForm->setHorizontalSpacing(18);
    navigationForm->setVerticalSpacing(12);

    m_sensitivity = new QDoubleSpinBox(this);
    m_sensitivity->setRange(0.2, 3.0);
    m_sensitivity->setDecimals(1);
    m_sensitivity->setSingleStep(0.1);
    m_sensitivity->setSuffix(QStringLiteral("×"));
    m_sensitivity->setToolTip(tr("Scales drag distance. 1.0× is the default."));
    navigationForm->addRow(tr("Mouse sensitivity"), m_sensitivity);

    m_inertia = new QCheckBox(tr("Inertial panning after release"), this);
    m_inertia->setToolTip(tr("Let the view settle gently after a drag. Off by default."));
    navigationForm->addRow(QString(), m_inertia);

    m_autoSpeed = new QDoubleSpinBox(this);
    m_autoSpeed->setRange(1.0, 60.0);
    m_autoSpeed->setDecimals(1);
    m_autoSpeed->setSingleStep(1.0);
    m_autoSpeed->setSuffix(QStringLiteral("°/s"));
    m_autoSpeed->setToolTip(tr("Rotation speed used by auto-rotate."));
    navigationForm->addRow(tr("Auto-rotation speed"), m_autoSpeed);

    m_autoResume = new QCheckBox(tr("Resume auto-rotation after manual navigation"), this);
    m_autoResume->setToolTip(tr("When unchecked, a manual drag, zoom or key press stops auto-rotation."));
    navigationForm->addRow(QString(), m_autoResume);

    root->addLayout(navigationForm);

    auto *separator = new QFrame(this);
    separator->setObjectName(QStringLiteral("dialogSeparator"));
    separator->setFixedHeight(1);
    root->addWidget(separator);

    auto *windowTitle = new QLabel(tr("WINDOW"), this);
    windowTitle->setObjectName(QStringLiteral("sectionTitle"));
    root->addWidget(windowTitle);

    auto *windowForm = new QFormLayout;
    windowForm->setContentsMargins(0, 0, 0, 0);
    windowForm->setVerticalSpacing(10);

    m_startFullscreen = new QCheckBox(tr("Start in fullscreen"), this);
    windowForm->addRow(QString(), m_startFullscreen);

    m_filmstrip = new QCheckBox(tr("Show the filmstrip"), this);
    m_filmstrip->setToolTip(tr("The filmstrip can also be toggled with F6."));
    windowForm->addRow(QString(), m_filmstrip);

    root->addLayout(windowForm);

    auto *hint = new QLabel(tr("Changes apply immediately. Start in fullscreen takes effect on the next launch."), this);
    hint->setObjectName(QStringLiteral("prefHint"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto *restore = new QPushButton(tr("Restore defaults"), this);
    buttons->addButton(restore, QDialogButtonBox::ResetRole);
    QPushButton *okButton = buttons->button(QDialogButtonBox::Ok);
    okButton->setProperty("primary", true);
    okButton->style()->unpolish(okButton);
    okButton->style()->polish(okButton);
    connect(restore, &QPushButton::clicked, this, [this]() { restoreDefaults(); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    setValues(current);
}

void PreferencesDialog::setValues(const ViewerPreferences &values)
{
    m_sensitivity->setValue(values.mouseSensitivity);
    m_inertia->setChecked(values.inertia);
    m_autoSpeed->setValue(values.autoRotateSpeed);
    m_autoResume->setChecked(values.autoRotateResume);
    m_startFullscreen->setChecked(values.startFullscreen);
    m_filmstrip->setChecked(values.filmstripVisible);
}

void PreferencesDialog::restoreDefaults()
{
    setValues(ViewerPreferences::defaults());
}

ViewerPreferences PreferencesDialog::values() const
{
    ViewerPreferences values;
    values.mouseSensitivity = m_sensitivity->value();
    values.inertia = m_inertia->isChecked();
    values.autoRotateSpeed = m_autoSpeed->value();
    values.autoRotateResume = m_autoResume->isChecked();
    values.startFullscreen = m_startFullscreen->isChecked();
    values.filmstripVisible = m_filmstrip->isChecked();
    return values;
}
