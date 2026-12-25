#pragma once

#include <QColor>
#include <QIcon>
#include <QPalette>
#include <QPixmap>
#include <QString>

// PANO SOFTWARE family visual language, taken from Panostitch 1.0.100.26.
// The source icons are white-on-transparent PNGs rendered from the shared
// icon set; they are tinted at runtime so every control uses the same palette.
namespace Theme {

QPalette palette();
QString styleSheet();

QPixmap tintedPixmap(const QString &name, const QColor &color);
QIcon icon(const QString &name);
QIcon accentIcon(const QString &name);

} // namespace Theme
