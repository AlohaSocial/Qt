// SPDX-License-Identifier: MIT
#include "aloha/design/DesignTokens.h"

#include <QSettings>

namespace aloha::design {

DesignTokens::DesignTokens(QObject* parent) : QObject(parent)
{
    // 12 §3 — the text scale is the app's own setting and survives a restart,
    // because a person who needed larger text last time needs it now.
    setTextScale(QSettings().value(QStringLiteral("appearance/textScale"), 1.0)
                     .toDouble());
}

void DesignTokens::setDark(bool dark)
{
    if (dark_ == dark) {
        return;
    }
    dark_ = dark;
    palette_ = Palette::forScheme(dark_);
    Q_EMIT paletteChanged();
}

void DesignTokens::setTextScale(double scale)
{
    const double clamped = TypeScale::clampScale(scale);
    if (qFuzzyCompare(textScale_, clamped)) {
        return;
    }
    textScale_ = clamped;
    QSettings().setValue(QStringLiteral("appearance/textScale"), textScale_);
    Q_EMIT textScaleChanged();
}

double DesignTokens::contrast(const QColor& foreground, const QColor& background)
{
    return contrastRatio(foreground, background);
}

}  // namespace aloha::design
