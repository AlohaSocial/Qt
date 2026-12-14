// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G84 — avatars, previews and media the QML engine loads are kept on disk,
// so a restart does not download them again, and Settings → Storage can say
// how much that is and clear it.

#include <QQmlNetworkAccessManagerFactory>
#include <QString>

namespace aloha::ui {

class ImageCacheFactory : public QQmlNetworkAccessManagerFactory {
public:
    QNetworkAccessManager* create(QObject* parent) override;

    /// <CacheLocation>/images
    [[nodiscard]] static QString directory();
    [[nodiscard]] static qint64 size();
    static void clear();
    static constexpr qint64 kMaximumBytes = 300LL * 1024 * 1024;
};

}  // namespace aloha::ui
