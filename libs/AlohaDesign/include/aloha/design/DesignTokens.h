// SPDX-License-Identifier: MIT
#pragma once

// The QML-facing face of Tokens.h. Theme.qml binds to these rather than
// holding literals, so there is exactly one definition of each role and a
// test can read it — 05 §3.

#include "aloha/design/Tokens.h"

#include <QColor>
#include <QObject>

namespace aloha::design {

class DesignTokens : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY paletteChanged)

    Q_PROPERTY(QColor background READ background NOTIFY paletteChanged)
    Q_PROPERTY(QColor surface READ surface NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceRaised READ surfaceRaised NOTIFY paletteChanged)
    Q_PROPERTY(QColor separator READ separator NOTIFY paletteChanged)
    Q_PROPERTY(QColor sidebarFill READ sidebarFill NOTIFY paletteChanged)
    Q_PROPERTY(QColor label READ label NOTIFY paletteChanged)
    Q_PROPERTY(QColor secondaryLabel READ secondaryLabel NOTIFY paletteChanged)
    Q_PROPERTY(QColor tertiaryLabel READ tertiaryLabel NOTIFY paletteChanged)
    Q_PROPERTY(QColor accent READ accent NOTIFY paletteChanged)
    Q_PROPERTY(QColor accentMuted READ accentMuted NOTIFY paletteChanged)
    Q_PROPERTY(QColor destructive READ destructive NOTIFY paletteChanged)
    Q_PROPERTY(QColor boost READ boost NOTIFY paletteChanged)
    Q_PROPERTY(QColor favourite READ favourite NOTIFY paletteChanged)
    Q_PROPERTY(QColor bookmark READ bookmark NOTIFY paletteChanged)

    Q_PROPERTY(double textScale READ textScale WRITE setTextScale NOTIFY textScaleChanged)
    Q_PROPERTY(double captionRatio READ captionRatio CONSTANT)
    Q_PROPERTY(double footnoteRatio READ footnoteRatio CONSTANT)
    Q_PROPERTY(double bodyRatio READ bodyRatio CONSTANT)
    Q_PROPERTY(double title3Ratio READ title3Ratio CONSTANT)
    Q_PROPERTY(double title1Ratio READ title1Ratio CONSTANT)

public:
    explicit DesignTokens(QObject* parent = nullptr);

    [[nodiscard]] bool dark() const { return dark_; }
    void setDark(bool);

    [[nodiscard]] const Palette& palette() const { return palette_; }

    [[nodiscard]] QColor background() const { return palette_.background; }
    [[nodiscard]] QColor surface() const { return palette_.surface; }
    [[nodiscard]] QColor surfaceRaised() const { return palette_.surfaceRaised; }
    [[nodiscard]] QColor separator() const { return palette_.separator; }
    [[nodiscard]] QColor sidebarFill() const { return palette_.sidebarFill; }
    [[nodiscard]] QColor label() const { return palette_.label; }
    [[nodiscard]] QColor secondaryLabel() const { return palette_.secondaryLabel; }
    [[nodiscard]] QColor tertiaryLabel() const { return palette_.tertiaryLabel; }
    [[nodiscard]] QColor accent() const { return palette_.accent; }
    [[nodiscard]] QColor accentMuted() const { return palette_.accentMuted; }
    [[nodiscard]] QColor destructive() const { return palette_.destructive; }
    [[nodiscard]] QColor boost() const { return palette_.boost; }
    [[nodiscard]] QColor favourite() const { return palette_.favourite; }
    [[nodiscard]] QColor bookmark() const { return palette_.bookmark; }

    [[nodiscard]] double textScale() const { return textScale_; }
    void setTextScale(double);

    [[nodiscard]] double captionRatio() const { return scale_.caption; }
    [[nodiscard]] double footnoteRatio() const { return scale_.footnote; }
    [[nodiscard]] double bodyRatio() const { return scale_.body; }
    [[nodiscard]] double title3Ratio() const { return scale_.title3; }
    [[nodiscard]] double title1Ratio() const { return scale_.title1; }

    /// Exposed to QML so the settings screen can show what a chosen
    /// foreground/background pair actually scores, rather than asserting it.
    Q_INVOKABLE [[nodiscard]] static double contrast(const QColor& foreground,
                                                     const QColor& background);

Q_SIGNALS:
    void paletteChanged();
    void textScaleChanged();

private:
    Palette   palette_ = Palette::light();
    TypeScale scale_;
    double    textScale_ = 1.0;
    bool      dark_ = false;
};

}  // namespace aloha::design
