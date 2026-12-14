// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/BadgeService.h"

#include <QCoreApplication>

#include <algorithm>

#if defined(Q_OS_LINUX)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QVariantMap>
#endif

#if defined(Q_OS_WIN)
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPointer>
#include <QWindow>

#include <windows.h>
#include <shobjidl.h>
#endif

namespace aloha::platform {

BadgeService::~BadgeService() = default;

QString BadgeService::label(int count)
{
    if (count <= 0) {
        return {};
    }
    return count > 99 ? QStringLiteral("99+") : QString::number(count);
}

#if defined(Q_OS_LINUX)
namespace {

// Unity's launcher API: a signal on the session bus naming the .desktop file.
// Not compiled on the machine this was written on.
class LauncherEntryBadge : public BadgeService {
public:
    void setCount(int count) override
    {
        count_ = count;
        QDBusMessage signal = QDBusMessage::createSignal(
            QStringLiteral("/com/nextcloud/AlohaSocial/launcher"),
            QStringLiteral("com.canonical.Unity.LauncherEntry"), QStringLiteral("Update"));
        QVariantMap properties;
        properties.insert(QStringLiteral("count"), static_cast<qint64>(std::min(count, 99)));
        properties.insert(QStringLiteral("count-visible"), count > 0);
        signal << QStringLiteral("application://com.nextcloud.AlohaSocial.desktop")
               << properties;
        QDBusConnection::sessionBus().send(signal);
    }
    [[nodiscard]] int count() const override { return count_; }

private:
    int count_ = 0;
};

}  // namespace
#endif

#if defined(Q_OS_WIN)
namespace {

// The taskbar overlay: a small icon over the button's corner, with the count
// drawn on it. Not compiled on the machine this was written on.
class TaskbarOverlayBadge : public BadgeService {
public:
    ~TaskbarOverlayBadge() override
    {
        if (taskbar_ != nullptr) {
            taskbar_->Release();
        }
    }

    void setWindow(QWindow* window) override
    {
        window_ = window;
        apply();
    }

    void setCount(int count) override
    {
        count_ = count;
        apply();
    }
    [[nodiscard]] int count() const override { return count_; }

private:
    void apply()
    {
        if (window_.isNull()) {
            return;
        }
        if (taskbar_ == nullptr) {
            if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                                        IID_PPV_ARGS(&taskbar_)))
                || FAILED(taskbar_->HrInit())) {
                taskbar_ = nullptr;
                return;
            }
        }
        const auto hwnd = reinterpret_cast<HWND>(window_->winId());
        if (count_ <= 0) {
            taskbar_->SetOverlayIcon(hwnd, nullptr, nullptr);
            return;
        }
        QImage image(32, 32, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xc2, 0x5a, 0x3a));
        p.drawEllipse(image.rect().adjusted(1, 1, -1, -1));
        p.setPen(Qt::white);
        QFont font = p.font();
        font.setBold(true);
        font.setPixelSize(count_ > 9 ? 15 : 19);
        p.setFont(font);
        p.drawText(image.rect(), Qt::AlignCenter, label(count_));
        p.end();
        HICON icon = image.toHICON();
        const std::wstring description = label(count_).toStdWString();
        taskbar_->SetOverlayIcon(hwnd, icon, description.c_str());
        DestroyIcon(icon);
    }

    QPointer<QWindow> window_;
    ITaskbarList3* taskbar_ = nullptr;
    int count_ = 0;
};

}  // namespace
#endif

#if !defined(Q_OS_MACOS)
std::unique_ptr<BadgeService> BadgeService::create()
{
#if defined(Q_OS_LINUX)
    if (QDBusConnection::sessionBus().isConnected()) {
        return std::make_unique<LauncherEntryBadge>();
    }
#elif defined(Q_OS_WIN)
    return std::make_unique<TaskbarOverlayBadge>();
#endif
    return std::make_unique<NullBadgeService>();
}
#endif

}  // namespace aloha::platform
