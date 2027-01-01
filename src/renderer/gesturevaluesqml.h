// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// GestureValues in QML: the gesture vocabulary's shared timings and distances
// (core's gesturevalues.h, same names), from the installed matrix, or the same
// defaults when there is none. A singleton, so any component reads it without
// a PieInputArea or an open pie:
//
//     import org.ticktock.input
//     TapHandler { longPressThreshold: GestureValues.pressHoldMs / 1000 }

#pragma once

#include <QObject>
#include <QString>
#include <qqmlregistration.h>

#include <gesturevalues.h>

class GestureValuesQml : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(GestureValues)
    QML_SINGLETON
    /// One press and hold for every pointer, pen and finger, and how far it
    /// may move meanwhile (logical pixels).
    Q_PROPERTY(int pressHoldMs READ pressHoldMs CONSTANT)
    Q_PROPERTY(qreal pressHoldDistance READ pressHoldDistance CONSTANT)
    /// Hold to move The Timepiece.
    Q_PROPERTY(int timepieceMoveHoldMs READ timepieceMoveHoldMs CONSTANT)
    /// Hold a slice for its list (Wi-Fi, Bluetooth, Night light).
    Q_PROPERTY(int listHoldMs READ listHoldMs CONSTANT)
    /// Meta+Space held: the overlay on every screen.
    Q_PROPERTY(int overlayHoldMs READ overlayHoldMs CONSTANT)
    /// Guide, Menu, or View with Menu held on a controller.
    Q_PROPERTY(int controllerHoldMs READ controllerHoldMs CONSTANT)
    /// This much longer: the overlay on every screen, where its summon is
    /// already a hold.
    Q_PROPERTY(int overlaySpreadHoldMs READ overlaySpreadHoldMs CONSTANT)
    /// Logical pixels a second, from which a stroke let go is a flick.
    Q_PROPERTY(qreal flickSpeed READ flickSpeed CONSTANT)
    /// The change in scale that is one zoom notch (0.12).
    Q_PROPERTY(qreal pinchNotch READ pinchNotch CONSTANT)
    /// Over a control: a twist past these degrees, or a zoom past this change
    /// in scale, whichever comes first.
    Q_PROPERTY(qreal twistLock READ twistLock CONSTANT)
    Q_PROPERTY(qreal zoomLock READ zoomLock CONSTANT)
    /// A stick tilted less (0 to 1) counts as centered.
    Q_PROPERTY(qreal stickCenter READ stickCenter CONSTANT)
    /// A trigger pulled past this (0 to 1) counts as pressed.
    Q_PROPERTY(qreal triggerPress READ triggerPress CONSTANT)

public:
    explicit GestureValuesQml(QObject *parent = nullptr);

    /// Whether the design documents call the value a guess; `timing` is its
    /// name in the matrix, such as "press-hold" (docs/matrix-data.md).
    Q_INVOKABLE bool isGuess(const QString &timing) const
    {
        return m_values.isGuess(timing.toStdString());
    }

    int pressHoldMs() const { return m_values.pressHoldMs; }
    qreal pressHoldDistance() const { return m_values.pressHoldDistance; }
    int timepieceMoveHoldMs() const { return m_values.timepieceMoveHoldMs; }
    int listHoldMs() const { return m_values.listHoldMs; }
    int overlayHoldMs() const { return m_values.overlayHoldMs; }
    int controllerHoldMs() const { return m_values.controllerHoldMs; }
    int overlaySpreadHoldMs() const { return m_values.overlaySpreadHoldMs; }
    qreal flickSpeed() const { return m_values.flickSpeed; }
    qreal pinchNotch() const { return m_values.pinchNotch; }
    qreal twistLock() const { return m_values.twistLock; }
    qreal zoomLock() const { return m_values.zoomLock; }
    qreal stickCenter() const { return m_values.stickCenter; }
    qreal triggerPress() const { return m_values.triggerPress; }

private:
    const ticktock::input::GestureValues &m_values; ///< The process's own, read once.
};
