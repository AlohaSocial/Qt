// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// image://round/<url> — a picture cut into a circle, for avatars. A Rectangle's
// radius does not clip its children and an effect shader draws nothing under
// the software renderer, so the circle is painted into the image itself:
// downloaded, cropped to fill the requested square, masked with an
// antialiased ellipse.

#include <QQuickAsyncImageProvider>

#include <functional>

class QNetworkAccessManager;

namespace aloha::ui {

class RoundImageProvider : public QQuickAsyncImageProvider {
public:
    static constexpr const char* kId = "round";
    /// `network` gives the manager to fetch with, on the thread that asks (the
    /// engine's own, with its disk cache, where the app provides one).
    explicit RoundImageProvider(std::function<QNetworkAccessManager*()> network);

    QQuickImageResponse* requestImageResponse(const QString& id, const QSize& requestedSize) override;

    /// Pure: `image` cropped to cover a `side`×`side` square and cut round.
    [[nodiscard]] static QImage roundCrop(const QImage& image, int side);

private:
    std::function<QNetworkAccessManager*()> network_;
};

}  // namespace aloha::ui
