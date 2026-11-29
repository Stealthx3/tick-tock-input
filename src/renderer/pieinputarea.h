// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The renderer side of the input layer: an item that takes every Qt input
// event over the pie's surface, turns it into a RawEvent for the matrix row of
// the device it came from, and applies the resulting intents to a pie
// controller (org.ticktock.pieengine's PieController, used through its
// QObject interface so this module needs no link to the engine), or to
// tick-tock-controls' ControlHost, which takes the same calls and passes them
// to the pie or to the control open in its place. Turn, twist and jump reach
// only a controller that has them.
// While a pie is open it accepts everything, so no other application
// receives the input (rule 1.11).

#pragma once

#include <QBasicTimer>
#include <QPointer>
#include <QQuickItem>
#include <qqmlregistration.h>

#include <input.h>

#include <memory>
#include <optional>

class PieInputArea : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    /// The PieController to drive.
    Q_PROPERTY(QObject *controller READ controller WRITE setController NOTIFY controllerChanged)
    /// The matrix document; empty: the installed desktop rows.
    Q_PROPERTY(QString matrixPath READ matrixPath WRITE setMatrixPath NOTIFY matrixChanged)
    Q_PROPERTY(QString activeInput READ activeInput NOTIFY activeInputChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY matrixChanged)

public:
    explicit PieInputArea(QQuickItem *parent = nullptr);
    ~PieInputArea() override;

    QObject *controller() const;
    void setController(QObject *controller);
    QString matrixPath() const;
    void setMatrixPath(const QString &path);
    QString activeInput() const;
    QString lastError() const;

    /// The host reports a modifier tapped alone, which KWin delivers through
    /// its modifier-only shortcuts (Meta), with the pointer position.
    Q_INVOKABLE void modifierTapped(const QString &key, qreal x, qreal y);
    /// Learn the pointer position again: call when the pie surface is shown.
    Q_INVOKABLE void resetPointer();

Q_SIGNALS:
    void controllerChanged();
    void matrixChanged();
    void activeInputChanged();
    /// A summon intent: the host decides which menu (`kind` is "home" or
    /// "context") and calls the controller's summon. `mode` is PieController.Mode.
    void summonRequested(const QString &kind, qreal x, qreal y, bool held, int mode);
    /// The first pointer position the surface learned after it was shown
    /// (the check-first question: where the pointer is when Meta is pressed).
    void pointerSeen(qreal x, qreal y);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void hoverEnterEvent(QHoverEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void touchEvent(QTouchEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool event(QEvent *event) override;
    void timerEvent(QTimerEvent *event) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    void loadMatrix();
    bool pieOpen() const;
    bool controlActive() const;
    bool controllerHas(const char *signature) const;
    void route(const ticktock::input::RawEvent &raw);
    void apply(const ticktock::input::Intent &intent);
    QString deviceOf(const QPointerEvent *event) const;
    QString buttonOf(const QString &device, Qt::MouseButton button) const;
    void notePointer(QPointF p);
    /// Whether a pointer report at `p` is motion: false when the pointer is
    /// where it last was (Qt Quick re-sends hover events at a still pointer
    /// whenever the scene changes under it).
    bool movedTo(QPointF p);

    QPointer<QObject> m_controller;
    QString m_matrixPath;
    QString m_lastError;
    std::unique_ptr<ticktock::input::InputRouter> m_router;
    bool m_pointerSeen = false;
    std::optional<QPointF> m_lastPointer; ///< Where the last pointer report or summon was.
    QBasicTimer m_holdTimer; ///< Press and hold on a touch screen.
    QPointF m_touchStart;
    qreal m_pinch = 0; ///< Pinch steps not yet turned into a zoom notch.
    // Two fingers on a touch screen: a twist and a pinch.
    bool m_multiTouch = false; ///< Two fingers came down: the single-finger stroke is over.
    qreal m_touchAngle = 0;
    qreal m_touchDistance = 0;
    qreal m_touchPinch = 0;
};
