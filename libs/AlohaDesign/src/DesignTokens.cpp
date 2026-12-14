// SPDX-License-Identifier: GPL-3.0-or-later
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
    rebuild();
}

QString DesignTokens::lookName() const
{
    switch (look_) {
    case Look::Aloha:   return QStringLiteral("aloha");
    case Look::Fluent:  return QStringLiteral("fluent");
    case Look::Adwaita: return QStringLiteral("adwaita");
    case Look::Breeze:  return QStringLiteral("breeze");
    }
    return QStringLiteral("aloha");
}

void DesignTokens::setLook(Look look, const SystemColours& system)
{
    look_ = look;
    system_ = system;
    rebuild();
}

void DesignTokens::setSystemColours(const SystemColours& system)
{
    system_ = system;
    rebuild();
}

void DesignTokens::setPlatformLook(Look look, const SystemColours& system)
{
    platformLook_ = look;
    system_ = system;
    look_ = useSystem_ ? platformLook_ : Look::Aloha;
    rebuild();
}

void DesignTokens::setUseSystemColours(bool use)
{
    useSystem_ = use;
    const Look wanted = useSystem_ ? platformLook_ : Look::Aloha;
    if (wanted != look_) {
        look_ = wanted;
        rebuild();
    }
}

void DesignTokens::setVariant(Variant variant)
{
    if (variant == variant_) {
        return;
    }
    variant_ = variant;
    rebuild();
}

QString DesignTokens::variantName() const
{
    switch (variant_) {
    case Variant::Warm:         return QStringLiteral("warm");
    case Variant::HighContrast: return QStringLiteral("highContrast");
    case Variant::Dim:          return QStringLiteral("dim");
    case Variant::Black:        return QStringLiteral("black");
    case Variant::Standard:     break;
    }
    return QStringLiteral("standard");
}

void DesignTokens::setVariantName(const QString& name)
{
    setVariant(name == QLatin1String("warm")           ? Variant::Warm
               : name == QLatin1String("highContrast") ? Variant::HighContrast
               : name == QLatin1String("dim")          ? Variant::Dim
               : name == QLatin1String("black")        ? Variant::Black
                                                       : Variant::Standard);
}

void DesignTokens::rebuild()
{
    palette_ = Palette::withVariant(Palette::forLook(look_, dark_, system_), variant_, dark_);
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
