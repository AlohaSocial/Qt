// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G85 — Settings → About: the version, what it was built with, the
// components and their licence texts (an LGPL obligation, docs/11 §7).

#include <QObject>
#include <QVariantList>

namespace aloha::ui {

class AboutInfo : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString platform READ platform CONSTANT)
    Q_PROPERTY(QString sourceUrl READ sourceUrl CONSTANT)
    Q_PROPERTY(QString issueUrl READ issueUrl CONSTANT)
    /// [{name, version, licence, file}]
    Q_PROPERTY(QVariantList components READ components CONSTANT)
public:
    explicit AboutInfo(QString mpvVersion = {}, QObject* parent = nullptr);

    [[nodiscard]] QString version() const;
    [[nodiscard]] QString qtVersion() const;
    [[nodiscard]] QString platform() const;
    [[nodiscard]] QString sourceUrl() const;
    [[nodiscard]] QString issueUrl() const;
    [[nodiscard]] QVariantList components() const;
    /// The text of a file in LICENSES/ (embedded at :/licenses/).
    Q_INVOKABLE [[nodiscard]] QString licenceText(const QString& file) const;

private:
    QString mpvVersion_;
};

}  // namespace aloha::ui
