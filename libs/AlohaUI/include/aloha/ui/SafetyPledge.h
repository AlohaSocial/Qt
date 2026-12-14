// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G95, 11 §1 — "Before you start". Aloha Social shows posts from servers
// other people run, so before the first sign-in (or the first look around a
// server without one) the person reads what the app stands for and agrees.
// Asked once per computer and per version of the text, not per account.

#include <QDateTime>
#include <QObject>

namespace aloha::ui {

class SafetyPledge : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool accepted READ accepted NOTIFY acceptedChanged)

public:
    /// Raised when the text changes in a way people must read again.
    static constexpr int kVersion = 1;

    explicit SafetyPledge(QObject* parent = nullptr);

    [[nodiscard]] bool accepted() const;
    /// When it was agreed to, or invalid.
    [[nodiscard]] QDateTime acceptedAt() const;
    /// "Agree and continue": remembered on this computer.
    Q_INVOKABLE void accept();

Q_SIGNALS:
    void acceptedChanged();
};

}  // namespace aloha::ui
