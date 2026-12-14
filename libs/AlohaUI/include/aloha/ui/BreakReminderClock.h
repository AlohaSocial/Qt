// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The break reminder ("doomscrolling warning") — the shared Aloha wellbeing
// contract, implemented identically by the server's web client, Apple,
// Android and this app. 05 §12 describes the screen; this is its clock.
//
// What counts is time with the app in front, its window visible, and a
// signed-in account showing. Ten minutes away in one go is a break and starts
// the count again. The count survives a relaunch, so quitting and reopening
// is not a way round it. At the limit the reminder shows and the count stops
// until it is dismissed, which starts a fresh one.
//
// The clock does no polling: it sleeps on one timer that fires at the limit
// or at the next persistence checkpoint, whichever is sooner, and only while
// it is counting. 12 §8's idle-CPU budget is about exactly this kind of timer.

#include <QObject>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>

class QGuiApplication;
class QSettings;

namespace aloha::ui {

class BreakReminderClock : public QObject {
    Q_OBJECT

    /// The active account's chosen limit. 0 = the reminder is off.
    Q_PROPERTY(int limitMinutes READ limitMinutes NOTIFY limitChanged)
    Q_PROPERTY(bool enabled READ enabled NOTIFY limitChanged)
    /// True while the reminder screen should be on screen.
    Q_PROPERTY(bool showing READ showing NOTIFY showingChanged)
    /// Bound from QML: the main window is shown and not minimised. The
    /// application can stay active on macOS with its only window in the Dock.
    Q_PROPERTY(bool windowVisible READ windowVisible WRITE setWindowVisible
                   NOTIFY inputsChanged)
    /// Bound from QML: something the reminder must not interrupt is open —
    /// the composer, a modal sheet, a sign-in in progress. At the limit the
    /// reminder waits for it to close rather than appearing over it.
    Q_PROPERTY(bool held READ held WRITE setHeld NOTIFY inputsChanged)

public:
    /// Milliseconds since the Unix epoch. Wall-clock rather than monotonic,
    /// because "last in the foreground" has to mean something across a
    /// relaunch. Injected so the tests never sleep.
    using TimeSource = std::function<qint64()>;

    /// The limit until an account says otherwise — the shared contract's
    /// default, and what applies wherever no value was ever chosen.
    static constexpr int kDefaultLimitMinutes = 30;
    /// A break: away this long in one go and the count starts again.
    static constexpr qint64 kBreakMs = 10LL * 60 * 1000;
    /// How often the count is written down while it runs, so a crash loses
    /// at most this much.
    static constexpr qint64 kCheckpointMs = 60LL * 1000;

    /// Settings keys. Device-local; never sent anywhere.
    static constexpr const char* kAccumulatedKey = "wellbeing/breakReminder/accumulatedSeconds";
    static constexpr const char* kLastForegroundKey = "wellbeing/breakReminder/lastForegroundAt";

    /// Uses the application's QSettings and the system clock.
    explicit BreakReminderClock(QObject* parent = nullptr);
    /// `store` is not owned and must outlive the clock; null means the
    /// application's QSettings.
    BreakReminderClock(QSettings* store, TimeSource now, QObject* parent = nullptr);
    ~BreakReminderClock() override;

    /// Follows Qt::ApplicationActive from now on. Called once by the
    /// composition root; the tests drive setForeground() directly instead.
    void followApplicationState(QGuiApplication* app);

    void setForeground(bool foreground);
    void setSignedIn(bool signedIn);
    /// The account's chosen limit; 0 or negative turns the reminder off.
    void setLimitMinutes(int minutes);
    void setWindowVisible(bool visible);
    void setHeld(bool held);

    [[nodiscard]] int limitMinutes() const { return limitMinutes_; }
    [[nodiscard]] bool enabled() const { return limitMinutes_ > 0; }
    [[nodiscard]] bool showing() const { return showing_; }
    [[nodiscard]] bool windowVisible() const { return windowVisible_; }
    [[nodiscard]] bool held() const { return held_; }
    /// True while time is being added to the count.
    [[nodiscard]] bool counting() const { return spanStart_.has_value(); }
    /// The count so far, including the stretch in progress.
    [[nodiscard]] qint64 elapsedSeconds() const;

    /// "Keep scrolling": closes the reminder and starts a fresh count, so
    /// the next one comes after another full limit.
    Q_INVOKABLE void dismiss();

    /// Re-reads the clock and applies every rule. The internal timer calls
    /// this; it is public so a test can move a fake clock and ask.
    void tick();

Q_SIGNALS:
    void limitChanged();
    void showingChanged();
    void inputsChanged();

private:
    void load();
    void persist(qint64 now);
    void foldSpan(qint64 until);
    void startAfresh();
    void schedule(qint64 now);
    [[nodiscard]] qint64 limitMs() const;
    [[nodiscard]] qint64 elapsedMsAt(qint64 now) const;

    std::unique_ptr<QSettings> ownedStore_;
    QSettings* store_ = nullptr;
    TimeSource now_;
    QTimer timer_;

    bool foreground_ = false;
    bool windowVisible_ = true;
    bool signedIn_ = false;
    bool held_ = false;
    int limitMinutes_;

    bool showing_ = false;
    /// Foreground and visible as of the last tick(); edges are what matter.
    bool wasVisible_ = false;
    qint64 accumulatedMs_ = 0;
    /// When the stretch in progress started; empty while not counting.
    std::optional<qint64> spanStart_;
    /// The last moment the app was in front, as of the last time it left.
    /// 0 = never recorded.
    qint64 lastForegroundAt_ = 0;
    /// When tick() last ran while counting. A gap of a whole break between
    /// two ticks means the machine slept with the app in front.
    qint64 lastTick_ = 0;
};

}  // namespace aloha::ui
