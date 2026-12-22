// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G85 — Settings → About: the version, what it was built with, the
// components and their licence texts (an LGPL obligation, docs/11 §7).

#include <QObject>
#include <QVariantList>

#include <functional>

namespace aloha::ui {

class AboutInfo : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString platform READ platform CONSTANT)
    Q_PROPERTY(QString sourceUrl READ sourceUrl CONSTANT)
    Q_PROPERTY(QString issueUrl READ issueUrl CONSTANT)
    /// The app's own privacy policy, the address the Apple app links too.
    Q_PROPERTY(QString privacyUrl READ privacyUrl CONSTANT)
    /// [{name, version, licence, file}]
    Q_PROPERTY(QVariantList components READ components CONSTANT)
public:
    /// A library this build uses and what it says about itself.
    struct Library {
        QString name;
        QString version;
        QString licence;   // SPDX
    };
    /// `media` names the video libraries; it is asked when the list is first
    /// shown, because the answer comes from starting them.
    explicit AboutInfo(std::function<QList<Library>()> media = {}, QObject* parent = nullptr);

    [[nodiscard]] QString version() const;
    [[nodiscard]] QString qtVersion() const;
    [[nodiscard]] QString platform() const;
    [[nodiscard]] QString sourceUrl() const;
    [[nodiscard]] QString issueUrl() const;
    [[nodiscard]] QString privacyUrl() const { return QStringLiteral("https://aloha.social/privacy"); }
    [[nodiscard]] QVariantList components() const;
    /// The text of a file in LICENSES/ (embedded at :/licenses/).
    Q_INVOKABLE [[nodiscard]] QString licenceText(const QString& file) const;

    /// The file in LICENSES/ with that licence's text. A GPL-2.0-or-later
    /// library is passed on under version 3, as the app is.
    [[nodiscard]] static QString licenceFile(const QString& spdx);

private:
    std::function<QList<Library>()> media_;
    mutable QVariantList components_;
};

}  // namespace aloha::ui
