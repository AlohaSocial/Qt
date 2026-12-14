// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/TrayService.h"

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QSystemTrayIcon>
#include <QtMath>

namespace aloha::platform {

TrayService::~TrayService() = default;

QString TrayService::style()
{
#if defined(Q_OS_MACOS)
    return QStringLiteral("menuBar");
#else
    return QStringLiteral("tray");
#endif
}

bool TrayService::closingLastWindowKeepsRunning()
{
#if defined(Q_OS_MACOS)
    return true;
#else
    return false;
#endif
}

bool TrayService::shownByDefault()
{
    return !closingLastWindowKeepsRunning();
}

namespace {

/// A five-petal flower — the hibiscus, reduced to a shape that reads at
/// 16 px — with an optional dot for "something unread". On macOS it is a
/// template image (alpha only), which the menu bar tints itself; elsewhere
/// it carries the brand's warm colour, quiet against either taskbar.
QIcon trayIcon(bool templateImage, bool dot)
{
    QIcon icon;
    for (const int size : {16, 22, 32, 44, 64}) {
        QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor ink = templateImage ? QColor(0, 0, 0) : QColor(0xc2, 0x5a, 0x3a);
        const qreal c = size / 2.0;
        const qreal petal = size * 0.22;
        QPainterPath flower;
        for (int i = 0; i < 5; ++i) {
            const qreal angle = qDegreesToRadians(-90.0 + i * 72.0);
            const QPointF centre(c + std::cos(angle) * size * 0.22,
                                 c + std::sin(angle) * size * 0.22);
            flower.addEllipse(centre, petal, petal);
        }
        p.fillPath(flower.simplified(), ink);
        // The centre is cut out, so the shape stays a flower and not a blob.
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.drawEllipse(QPointF(c, c), size * 0.09, size * 0.09);
        if (dot) {
            const qreal r = size * 0.17;
            const QPointF at(size - r - 0.5, r + 0.5);
            p.drawEllipse(at, r + size * 0.06, r + size * 0.06);
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            p.setBrush(templateImage ? QColor(0, 0, 0) : QColor(0xd9, 0x6b, 0x3f));
            p.drawEllipse(at, r, r);
        }
        p.end();
        icon.addPixmap(QPixmap::fromImage(image));
    }
    icon.setIsMask(templateImage);
    return icon;
}

class SystemTrayService : public TrayService {
public:
    SystemTrayService()
    {
        icon_ = new QSystemTrayIcon(this);
        icon_->setIcon(trayIcon(templateImage(), false));
        menu_ = new QMenu();
#if !defined(Q_OS_MACOS)
        // Windows and Linux: the right-click menu is the system's own.
        icon_->setContextMenu(menu_);
#endif
        connect(icon_, &QSystemTrayIcon::activated, this,
                [this](QSystemTrayIcon::ActivationReason reason) {
                    switch (reason) {
                    case QSystemTrayIcon::Trigger:
                        Q_EMIT popoverRequested();
                        break;
                    case QSystemTrayIcon::Context:
#if defined(Q_OS_MACOS)
                        // No context menu is attached on macOS, because an
                        // NSStatusItem with a menu shows it on every click and
                        // the popover could never open. The other click opens
                        // it by hand, under the icon.
                        menu_->popup(icon_->geometry().bottomLeft());
#endif
                        break;
                    default:
                        break;
                    }
                });
        connect(icon_, &QSystemTrayIcon::messageClicked, this,
                &TrayService::messageClicked);
    }

    ~SystemTrayService() override { delete menu_; }

    [[nodiscard]] bool available() const override
    {
        return QSystemTrayIcon::isSystemTrayAvailable();
    }
    void setVisible(bool visible) override { icon_->setVisible(visible && available()); }
    [[nodiscard]] bool isVisible() const override { return icon_->isVisible(); }
    void setUnread(int count) override
    {
        const bool dot = count > 0;
        if (dot != dot_) {
            dot_ = dot;
            icon_->setIcon(trayIcon(templateImage(), dot));
        }
    }
    void setToolTip(const QString& text) override { icon_->setToolTip(text); }
    void setMenu(const QList<MenuItem>& items) override
    {
        menu_->clear();
        for (const MenuItem& item : items) {
            if (item.separatorBefore) {
                menu_->addSeparator();
            }
            QAction* action = menu_->addAction(item.title);
            action->setEnabled(item.enabled);
            const QString id = item.id;
            connect(action, &QAction::triggered, this,
                    [this, id] { Q_EMIT menuTriggered(id); });
        }
    }
    [[nodiscard]] QRect geometry() const override { return icon_->geometry(); }
    bool showMessage(const QString& title, const QString& body) override
    {
        if (!icon_->isVisible() || !QSystemTrayIcon::supportsMessages()) {
            return false;
        }
        icon_->showMessage(title, body, QSystemTrayIcon::NoIcon, 8000);
        return true;
    }

private:
    static bool templateImage() { return style() == QLatin1String("menuBar"); }

    QSystemTrayIcon* icon_ = nullptr;
    QMenu* menu_ = nullptr;
    bool dot_ = false;
};

}  // namespace

std::unique_ptr<TrayService> TrayService::create()
{
    // A console test has no QApplication, and QSystemTrayIcon needs one.
    if (qobject_cast<QApplication*>(QCoreApplication::instance()) == nullptr) {
        return std::make_unique<NullTrayService>();
    }
    return std::make_unique<SystemTrayService>();
}

}  // namespace aloha::platform
