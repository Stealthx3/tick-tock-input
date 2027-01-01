// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "pieinputarea.h"
#include "matrixfile.h"
#include "ticktock-input.h"

#include <installedmatrix.h>

#include <QFileInfo>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QKeySequence>
#include <QNativeGestureEvent>
#include <QPointingDevice>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTabletEvent>

#include <algorithm>
#include <cmath>

using namespace ticktock::input;

// QT_LOGGING_RULES="org.ticktock.input.debug=true" logs every routed event.
Q_LOGGING_CATEGORY(lcInput, "org.ticktock.input", QtWarningMsg)

namespace
{
// A host's touch pinch reported after this long is a new pinch.
constexpr int hostPinchPauseMs = 300;
} // namespace

PieInputArea::PieInputArea(QQuickItem *parent)
    : QQuickItem(parent)
{
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setAcceptTouchEvents(true);
    // The settings (ticktockrc [Input]) as they are now, and as a settings
    // page changes them (KConfig's change notification).
    InputSettings::self()->sharedConfig()->reparseConfiguration();
    InputSettings::self()->load();
    m_settingsTime = QFileInfo(settingsPath()).lastModified();
    m_watcher = KConfigWatcher::create(InputSettings::self()->sharedConfig());
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == QLatin1String("Input")) {
            InputSettings::self()->load();
            applySettings();
        }
    });
    setFlag(ItemIsFocusScope);
    setActiveFocusOnTab(true);
    setFocus(true);
}

PieInputArea::~PieInputArea() = default;

QObject *PieInputArea::controller() const
{
    return m_controller;
}

void PieInputArea::setController(QObject *controller)
{
    if (controller != m_controller) {
        dropActivate(); // tells the old controller; the press is not the new one's
        disconnect(m_openWatch);
        m_controller = controller;
        m_enginePressed = false; // a press made on the old one is not the new one's
        m_regrabMouse = false;
        m_regrabTouch = false;
        m_controllerOpen = pieOpen();
        if (controller) {
            // Any controller with a notifying `open` (PieController, ControlHost,
            // a QML wrapper's property): a pie that closes some other way (a
            // Meta tap, the app) must not keep a press, a hold or two fingers.
            const QMetaObject *mo = controller->metaObject();
            const int open = mo->indexOfProperty("open");
            if (open >= 0 && mo->property(open).hasNotifySignal()) {
                m_openWatch = connect(controller, mo->property(open).notifySignal(), this,
                                      metaObject()->method(metaObject()->indexOfSlot("controllerOpenChanged()")));
            }
        }
        tellInput();
        Q_EMIT controllerChanged();
    }
}

QString PieInputArea::matrixPath() const
{
    return m_matrixPath;
}

void PieInputArea::setMatrixPath(const QString &path)
{
    if (path != m_matrixPath) {
        m_matrixPath = path;
        m_router.reset();
        loadMatrix();
    }
}

QStringList PieInputArea::extraMatrixPaths() const
{
    return m_extraMatrixPaths;
}

void PieInputArea::setExtraMatrixPaths(const QStringList &paths)
{
    if (paths != m_extraMatrixPaths) {
        m_extraMatrixPaths = paths;
        m_router.reset();
        loadMatrix();
    }
}

QString PieInputArea::activeInput() const
{
    return m_router ? QString::fromStdString(m_router->activeInput()) : QString();
}

QString PieInputArea::lastError() const
{
    return m_lastError;
}

void PieInputArea::loadMatrix()
{
    MatrixReadResult r = m_matrixPath.isEmpty() ? readInstalledMatrix() : readMatrixFile(m_matrixPath.toStdString());
    for (const QString &extra : std::as_const(m_extraMatrixPaths)) {
        if (!r.matrix) {
            break;
        }
        const MatrixReadResult er = readMatrixFile(extra.toStdString());
        if (er.matrix) {
            r.matrix->addRows(*er.matrix);
        } else {
            r = er;
        }
    }
    if (!r.matrix) {
        m_lastError = QString::fromStdString(r.errors.front());
        qWarning("PieInputArea: %s", qPrintable(m_lastError));
        Q_EMIT matrixChanged();
        return;
    }
    m_lastError.clear();
    m_router = std::make_unique<InputRouter>(std::move(*r.matrix));
    if (pieOpen()) {
        m_router->pieOpened();
    }
    applySettings();
    Q_EMIT matrixChanged();
}

QString PieInputArea::settingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1String("/ticktockrc");
}

void PieInputArea::rereadSettingsIfChanged()
{
    // KConfig's change notification can be lost (kwriteconfig6 --notify exits
    // before it goes out; with no system bus it never does): the file is
    // checked as a setting is about to matter, and read again if it changed.
    const QDateTime t = QFileInfo(settingsPath()).lastModified();
    if (t == m_settingsTime) {
        return;
    }
    m_settingsTime = t;
    InputSettings::self()->sharedConfig()->reparseConfiguration();
    InputSettings::self()->load();
    applySettings();
}

void PieInputArea::applySettings()
{
    if (m_router) {
        InputSettings *s = InputSettings::self();
        m_router->setZoomInputs({s->zoomWheel(), s->zoomPinch(), s->zoomKeys(), s->zoomTriggers()});
    }
}

bool PieInputArea::onTimepiece() const
{
    return m_onTimepiece;
}

void PieInputArea::setOnTimepiece(bool on)
{
    if (on != m_onTimepiece) {
        m_onTimepiece = on;
        Q_EMIT onTimepieceChanged();
    }
}

bool PieInputArea::overList() const
{
    return m_overList;
}

void PieInputArea::setOverList(bool on)
{
    if (on == m_overList) {
        return;
    }
    m_overList = on;
    // Over a list, presses, touches and hover belong to the list.
    setAcceptedMouseButtons(on ? Qt::NoButton : Qt::AllButtons);
    setAcceptHoverEvents(!on);
    setAcceptTouchEvents(!on);
    Q_EMIT overListChanged();
}

bool PieInputArea::listOlderUp() const
{
    return m_listOlderUp;
}

void PieInputArea::setListOlderUp(bool up)
{
    if (up != m_listOlderUp) {
        m_listOlderUp = up;
        Q_EMIT listOlderUpChanged();
    }
}

bool PieInputArea::pieOpen() const
{
    return m_controller && m_controller->property("open").toBool();
}

bool PieInputArea::controlActive() const
{
    return m_controller && m_controller->property("controlActive").toBool();
}

bool PieInputArea::pullAimed() const
{
    // tick-tock-controls' ControlHost: the aimed slice is a pull slice.
    return m_controller && m_controller->property("pullAimed").toBool();
}

bool PieInputArea::strokeOwned() const
{
    // tick-tock-controls' ControlHost: a press on the reel's letters.
    return m_enginePressed && m_controller && m_controller->property("ownsPointer").toBool();
}

bool PieInputArea::withhold(const RawEvent &raw)
{
    const std::string key = raw.device + ":" + raw.control;
    const bool down = raw.event == "press" || raw.event == "key";
    if ((raw.event == "release" || raw.event == "key-release") && m_withheld.erase(key) > 0) {
        return true; // it went down under the stroke: letting it go means nothing
    }
    if (down) {
        m_withheld.erase(key); // pressed again: the release was lost
    }
    if (!strokeOwned()) {
        return false;
    }
    // One pointer drives the mouse's and the touchpad's rows (a Wayland client
    // cannot tell them apart).
    const auto pointer = [](const std::string &device) {
        return device == "touchpad" ? std::string("mouse") : device;
    };
    if (pointer(raw.device) == pointer(m_strokeDevice)
        && (raw.event == "move" || ((raw.event == "press" || raw.event == "release") && raw.control == m_strokeControl))) {
        return false; // the stroke itself
    }
    if (raw.device == "keyboard") {
        // The ways out, as the matrix has them: Esc goes back, Meta closes.
        if (const MatrixRow *row = m_router->matrix().row(raw.device)) {
            for (const Binding &b : row->bindings) {
                if (b.event == raw.event && b.control == raw.control && (b.intent == "back" || b.intent == "dismiss")) {
                    return false;
                }
            }
        }
    }
    if (down) {
        m_withheld.insert(key);
    }
    return true;
}

const GestureValues &PieInputArea::values() const
{
    return m_router ? m_router->matrix().values : gestureValues();
}

HoldTiming PieInputArea::touchHold() const
{
    // The touch screen's row can have a hold of its own; the shared press and
    // hold otherwise.
    if (const HoldTiming *h = m_router ? m_router->matrix().holdTiming("touch-screen") : nullptr) {
        return *h;
    }
    HoldTiming shared;
    shared.ms = values().pressHoldMs;
    shared.tolerance = values().pressHoldDistance;
    return shared;
}

qint64 PieInputArea::touchHeldFor(const QTouchEvent *end) const
{
    // The events' timestamps (the compositor's milliseconds); a source that
    // sets none falls back to the time between handling the two.
    if (m_touchBeginTime != 0 && end->timestamp() >= m_touchBeginTime) {
        return qint64(end->timestamp() - m_touchBeginTime);
    }
    return m_touchClock.isValid() ? m_touchClock.elapsed() : 0;
}

QVariantMap PieInputArea::holdTiming(const QString &input)
{
    if (!m_router) {
        loadMatrix();
    }
    return qml::holdTiming(m_router ? &m_router->matrix() : nullptr, input);
}

int PieInputArea::modeFor(const QString &input)
{
    if (!m_router) {
        loadMatrix();
    }
    return qml::modeFor(m_router ? &m_router->matrix() : nullptr, input);
}

bool PieInputArea::controllerHas(const char *signature) const
{
    // Turn, twist and jump are for controls: a plain PieController has none.
    return m_controller && m_controller->metaObject()->indexOfMethod(signature) >= 0;
}

void PieInputArea::tellInput() const
{
    const QString input = activeInput();
    if (!m_controller || input.isEmpty()) {
        return;
    }
    // Only a declared `input` (PieController's): writing any other object's
    // makes a dynamic property nobody reads. A controller without one that
    // passes input on to a pie (tick-tock-controls' ControlHost, by its `pie`)
    // has the pie told instead.
    const auto hasInput = [](const QObject *o) {
        return o && o->metaObject()->indexOfProperty("input") >= 0;
    };
    QObject *target = m_controller;
    if (!hasInput(target)) {
        const int pie = target->metaObject()->indexOfProperty("pie");
        target = pie >= 0 ? target->metaObject()->property(pie).read(target).value<QObject *>() : nullptr;
        if (!hasInput(target)) {
            return;
        }
    }
    // The engine calls the touch screen "touch"; the other names are the matrix's.
    target->setProperty("input", input == QLatin1String("touch-screen") ? QStringLiteral("touch") : input);
}

bool PieInputArea::activateHeld() const
{
    return m_activateHeld;
}

void PieInputArea::updateActivateHeld()
{
    const bool held = m_router && m_router->activateHeld();
    if (held == m_activateHeld) {
        return;
    }
    m_activateHeld = held;
    if (controllerHas("activationHeld(bool)")) {
        QMetaObject::invokeMethod(m_controller, "activationHeld", Q_ARG(bool, held));
    }
    Q_EMIT activateHeldChanged();
}

void PieInputArea::dropActivate()
{
    if (m_router) {
        m_router->dropActivate();
    }
    updateActivateHeld();
}

void PieInputArea::cancelPointer()
{
    // IN-2: without it the engine stays "held" (its pull slice follows the
    // pointer with no button down) until the next release.
    if (!m_enginePressed) {
        return; // no press of ours is waiting for its release
    }
    m_enginePressed = false;
    if (controllerHas("pointerCancelled()")) {
        QMetaObject::invokeMethod(m_controller, "pointerCancelled");
    }
}

void PieInputArea::cancelStrokes(const QStringList &inputs)
{
    const bool all = inputs.isEmpty();
    qCDebug(lcInput) << "strokes cancelled:" << (all ? QStringList{QStringLiteral("all")} : inputs) << "touch hold was" << (m_holdArmed ? "armed" : "not armed");
    if (all || inputs.contains(QLatin1String("touch-screen"))) {
        m_holdTimer.stop();
        m_holdArmed = false;
        m_multiTouch = false;
        m_touchesDown = 0;
        m_touchPinch = 0;
    }
    if (all) {
        m_pinch = 0;
        m_hostPinch = 0;
    }
    if (all || inputs.contains(QLatin1String("pen"))) {
        m_penDown = false; // the pen's moves and lift are no longer this area's
    }
    resetTwoFinger(); // a gesture cut short leaves no lock to twist or zoom (IN-7)
    if (m_router) {
        if (all) {
            m_router->cancelStroke();
        }
        for (const QString &input : inputs) {
            m_router->cancelStroke(input.toStdString());
        }
    }
    updateActivateHeld();
}

void PieInputArea::controllerOpenChanged()
{
    const bool open = pieOpen();
    if (open == m_controllerOpen) {
        return;
    }
    m_controllerOpen = open;
    qCDebug(lcInput) << "controller open" << open;
    if (open) {
        if (m_router) {
            m_router->pieOpened();
        }
    } else {
        m_enginePressed = false; // a closed pie holds no press
        m_regrabMouse = false;
        m_regrabTouch = false;
        // Closed: a key or button still down never chooses on the next pie
        // (the pie navigation rule), and a touch held here summons nothing.
        cancelStrokes();
    }
}

bool PieInputArea::grabLostToDeactivation() const
{
    // An open pie holds all input until it closes (rule 1.11). A window that
    // opens meanwhile is activated by KWin, which deactivates the pie's
    // surface for a moment (the host asks for the keyboard back), and Qt
    // Quick then drops every pointer grab of the deactivated window. The
    // surface still has the pointer (an overlay over the whole screen), so
    // the release comes to it all the same: the stroke goes on. Qt has made
    // the window inactive before it drops the grabs.
    return m_window && !m_window->isActive() && isVisible() && isEnabled() && pieOpen();
}

void PieInputArea::regrab(QPointerEvent *e)
{
    for (const QEventPoint &point : e->points()) {
        if (!e->exclusiveGrabber(point)) {
            e->setExclusiveGrabber(point, this);
        }
    }
}

void PieInputArea::mouseUngrabEvent()
{
    if (QGuiApplication::mouseButtons() != Qt::NoButton && grabLostToDeactivation()) {
        qCDebug(lcInput) << "mouse grab taken by the window's deactivation; the stroke goes on";
        m_regrabMouse = true;
        return;
    }
    // Another item took the pointer, or the press ended (then nothing is left
    // to forget): its release will not come here.
    cancelPointer(); // taken mid-press: the engine's press gets no release (IN-2)
    cancelStrokes({QStringLiteral("mouse"), QStringLiteral("touchpad"), QStringLiteral("pen")});
}

void PieInputArea::touchUngrabEvent()
{
    // Qt Quick ungrabs each finger as it lifts, which the touch events here
    // already ended; only a grab taken away while fingers are down ends the
    // stroke without a TouchEnd.
    if (m_touchesDown > 0 && !m_touchLifted && grabLostToDeactivation()) {
        qCDebug(lcInput) << "touch grab taken by the window's deactivation; the stroke goes on";
        m_regrabTouch = true;
        return;
    }
    if (m_touchesDown > 0 && !m_touchLifted) {
        qCDebug(lcInput) << "touch grab taken away with" << m_touchesDown << "finger(s) down";
        cancelPointer(); // IN-2
        cancelStrokes({QStringLiteral("touch-screen")});
    }
}

bool PieInputArea::route(const RawEvent &raw)
{
    if (raw.event == "scroll" || raw.event == "pinch" || raw.event == "trigger" || raw.event == "key") {
        rereadSettingsIfChanged(); // the zoom switches (ticktockrc [Input])
    }
    if (!m_router) {
        loadMatrix();
        if (!m_router) {
            return false;
        }
    }
    if (withhold(raw)) {
        qCDebug(lcInput) << raw.device.c_str() << raw.event.c_str() << raw.control.c_str() << "withheld: the controller owns the pointer";
        return true;
    }
    const std::string before = m_router->activeInput();
    const std::vector<Intent> intents = m_router->handle(raw, PieState{pieOpen(), controlActive(), pullAimed(), m_onTimepiece, m_overList, m_listOlderUp});
    qCDebug(lcInput) << raw.device.c_str() << raw.event.c_str() << raw.control.c_str() << raw.x << raw.y << "->" << intents.size() << "intent(s)";
    if (m_router->activeInput() != before) {
        tellInput();
        Q_EMIT activeInputChanged();
    }
    updateActivateHeld(); // before the intents: it is false by the time of a select
    const bool held = !intents.empty() || m_router->matched();
    for (const Intent &i : intents) {
        if (i.kind == IntentKind::Press) {
            m_strokeDevice = raw.device;
            m_strokeControl = raw.control;
        }
        apply(i);
    }
    return held;
}

void PieInputArea::apply(const Intent &i)
{
    const int mode = qml::controllerMode(i.mode);
    if (i.kind == IntentKind::SummonHome || i.kind == IntentKind::SummonContext) {
        Q_EMIT summonRequested(i.kind == IntentKind::SummonHome ? QStringLiteral("home") : QStringLiteral("context"), i.x, i.y, i.held, mode);
        return;
    }
    if (i.kind == IntentKind::SummonStatus) {
        // Version 12 (TP-15): the Timepiece's status pie, from the keyboard.
        Q_EMIT summonRequested(QStringLiteral("status"), i.x, i.y, false, mode);
        return;
    }
    if (i.kind == IntentKind::Overlay) {
        Q_EMIT overlayRequested();
        return;
    }
    if (i.kind == IntentKind::SummonMenuBar) {
        Q_EMIT menuBarRequested(i.x, i.y);
        return;
    }
    if (i.kind == IntentKind::ScrollList) {
        Q_EMIT listScrollRequested(i.amount, QString::fromStdString(i.text));
        return;
    }
    if (i.kind == IntentKind::Zoom && !pieOpen()) {
        // With no pie open only `when: list` and `when: timepiece` zoom.
        if (m_overList) {
            Q_EMIT listZoomRequested(i.delta);
        } else {
            Q_EMIT timepieceZoomRequested(i.delta);
        }
        return;
    }
    QObject *c = m_controller;
    if (!c) {
        return;
    }
    switch (i.kind) {
    case IntentKind::Aim:
        QMetaObject::invokeMethod(c, "pointerMoved", Q_ARG(qreal, i.x), Q_ARG(qreal, i.y));
        break;
    case IntentKind::Press:
        QMetaObject::invokeMethod(c, "pointerPressed", Q_ARG(qreal, i.x), Q_ARG(qreal, i.y));
        m_enginePressed = true;
        break;
    case IntentKind::Release:
        QMetaObject::invokeMethod(c, "pointerReleased", Q_ARG(qreal, i.x), Q_ARG(qreal, i.y));
        m_enginePressed = false;
        break;
    case IntentKind::Step:
        QMetaObject::invokeMethod(c, "step", Q_ARG(int, i.delta));
        break;
    case IntentKind::Select:
        QMetaObject::invokeMethod(c, "select");
        break;
    case IntentKind::Back:
        QMetaObject::invokeMethod(c, "back");
        break;
    case IntentKind::ItemContext:
        // Version 9: a controller that knows what is aimed opens its context
        // (an app slice's app-icon pie) or goes back itself; any other goes
        // back a level, then closes, as before (rule 1.12).
        if (controllerHas("itemContext(double,double)")) {
            QMetaObject::invokeMethod(c, "itemContext", Q_ARG(qreal, i.x), Q_ARG(qreal, i.y));
        } else {
            QMetaObject::invokeMethod(c, "back");
        }
        break;
    case IntentKind::Zoom:
        QMetaObject::invokeMethod(c, "zoomBy", Q_ARG(int, i.delta));
        break;
    case IntentKind::Dismiss:
        // Version 11: the whole pie closes. PieController and ControlHost
        // have dismiss(); any other controller goes back until it is closed.
        if (controllerHas("dismiss()")) {
            QMetaObject::invokeMethod(c, "dismiss");
        } else {
            for (int level = 0; level < 64 && pieOpen(); ++level) {
                QMetaObject::invokeMethod(c, "back");
            }
        }
        break;
    case IntentKind::QuickSelect: {
        bool done = false;
        QMetaObject::invokeMethod(c, "quickSelect", Q_RETURN_ARG(bool, done), Q_ARG(QString, QString::fromStdString(i.text)));
        break;
    }
    case IntentKind::SetMode:
        // A declared `mode` only, as for `input` (IN-12).
        if (c->metaObject()->indexOfProperty("mode") >= 0) {
            c->setProperty("mode", mode);
        }
        tellInput(); // also when it was the active input already (pieOpened())
        break;
    case IntentKind::Turn:
        if (controllerHas("turn(double)")) {
            QMetaObject::invokeMethod(c, "turn", Q_ARG(qreal, i.amount));
        }
        break;
    case IntentKind::Twist:
        if (controllerHas("twist(double)")) {
            QMetaObject::invokeMethod(c, "twist", Q_ARG(qreal, i.amount));
        }
        break;
    case IntentKind::Jump:
        if (controllerHas("jump(int)")) {
            QMetaObject::invokeMethod(c, "jump", Q_ARG(int, i.delta));
        }
        break;
    case IntentKind::AimAngle:
        if (controllerHas("aim(double,double)")) {
            QMetaObject::invokeMethod(c, "aim", Q_ARG(qreal, i.angle), Q_ARG(qreal, i.amount));
        }
        break;
    case IntentKind::Pull:
        if (controllerHas("pull(double)")) {
            QMetaObject::invokeMethod(c, "pull", Q_ARG(qreal, i.amount));
        }
        break;
    case IntentKind::Step2:
        // A controller with one axis takes the second axis as a step.
        if (controllerHas("step2(int)")) {
            QMetaObject::invokeMethod(c, "step2", Q_ARG(int, i.delta));
        } else {
            QMetaObject::invokeMethod(c, "step", Q_ARG(int, i.delta));
        }
        break;
    case IntentKind::StepStop:
        // Version 13: a controller without stops ignores Tab. It is no step:
        // the value must not move. The key stays held by the pie.
        if (controllerHas("stepStop(int)")) {
            QMetaObject::invokeMethod(c, "stepStop", Q_ARG(int, i.delta));
        }
        break;
    case IntentKind::Primary:
        // Version 14: never a select, which would end a dial or pick on the
        // reel. A control with no main action ignores Space, held by the pie.
        if (controllerHas("primaryAction()")) {
            QMetaObject::invokeMethod(c, "primaryAction");
        }
        break;
    case IntentKind::Secondary:
        // Version 15: Ctrl+Enter, which is not Enter. Ignored as above.
        if (controllerHas("secondaryAction()")) {
            QMetaObject::invokeMethod(c, "secondaryAction");
        }
        break;
    case IntentKind::Overlay:
    case IntentKind::SummonMenuBar:
    case IntentKind::ScrollList:
    case IntentKind::SummonHome:
    case IntentKind::SummonContext:
    case IntentKind::SummonStatus:
        break;
    }
}

QString PieInputArea::deviceOf(const QPointerEvent *event) const
{
    const QPointingDevice *d = event->pointingDevice();
    switch (d ? d->type() : QInputDevice::DeviceType::Mouse) {
    case QInputDevice::DeviceType::TouchScreen:
        return QStringLiteral("touch-screen");
    case QInputDevice::DeviceType::TouchPad:
        return QStringLiteral("touchpad");
    case QInputDevice::DeviceType::Stylus:
    case QInputDevice::DeviceType::Airbrush:
    case QInputDevice::DeviceType::Puck:
        return QStringLiteral("pen");
    default:
        // A Wayland client cannot tell a touchpad's pointer from a mouse's;
        // both rows use node chains (docs/matrix-data.md).
        return QStringLiteral("mouse");
    }
}

QString PieInputArea::buttonOf(const QString &device, Qt::MouseButton button) const
{
    if (device == QLatin1String("pen")) {
        return button == Qt::LeftButton ? QStringLiteral("tip") : QStringLiteral("barrel");
    }
    switch (button) {
    case Qt::LeftButton:
        return QStringLiteral("left");
    case Qt::RightButton:
        return QStringLiteral("right");
    case Qt::MiddleButton:
        return QStringLiteral("middle");
    default:
        return QStringLiteral("other");
    }
}

void PieInputArea::notePointer(QPointF p)
{
    if (!m_pointerSeen) {
        m_pointerSeen = true;
        Q_EMIT pointerSeen(p.x(), p.y());
    }
}

bool PieInputArea::movedTo(QPointF p)
{
    if (m_restsNext) {
        pointerIsAt(p);
        return false;
    }
    if (m_lastPointer && *m_lastPointer == p && !m_pointerLeft) {
        return false;
    }
    pointerIsAt(p);
    return true;
}

void PieInputArea::openedByKey()
{
    m_restsNext = true;
}

void PieInputArea::pointerIsAt(QPointF p)
{
    m_restsNext = false;
    m_lastPointer = p;
    m_pointerLeft = false;
}

void PieInputArea::resetPointer()
{
    m_pointerSeen = false;
}

void PieInputArea::modifierTapped(const QString &key, qreal x, qreal y)
{
    // The pie opens where the pointer is: a report at that spot is not motion.
    pointerIsAt({x, y});
    route({"keyboard", "key-tap", key.toStdString(), x, y, 0});
}

void PieInputArea::gamepadButton(const QString &button, bool pressed)
{
    route({"controller", pressed ? "press" : "release", button.toStdString(), 0, 0, 0});
}

void PieInputArea::gamepadStick(const QString &stick, qreal x, qreal y)
{
    QPointF p(x, y);
    if (std::hypot(x, y) < values().stickCenter) {
        p = QPointF();
    }
    // Only a change is input: a stick at rest reports nothing, and drifting
    // inside the dead zone does not switch the active input (rule 1.9).
    const auto last = m_sticks.constFind(stick);
    if ((last == m_sticks.cend() && p.isNull()) || (last != m_sticks.cend() && *last == p)) {
        return;
    }
    m_sticks.insert(stick, p);
    route({"controller", "stick", stick.toStdString(), p.x(), p.y(), 0});
}

void PieInputArea::gamepadTrigger(const QString &trigger, qreal amount)
{
    amount = std::clamp(amount, qreal(0), qreal(1));
    const auto last = m_triggers.constFind(trigger);
    if ((last == m_triggers.cend() && amount == 0) || (last != m_triggers.cend() && *last == amount)) {
        return;
    }
    m_triggers.insert(trigger, amount);
    route({"controller", "trigger", trigger.toStdString(), 0, 0, amount});
}

void PieInputArea::gesture(const QString &name)
{
    route({"touchpad", "gesture", name.toStdString(), 0, 0, 0});
}

void PieInputArea::pinchNotches(const char *device, qreal logScale, QPointF at, qreal &acc)
{
    // In log scale, so growing and shrinking match.
    const qreal notch = std::log1p(values().pinchNotch);
    acc += logScale;
    while (std::abs(acc) >= notch) {
        const qreal step = acc > 0 ? 1 : -1;
        acc -= step * notch;
        route({device, "pinch", "", at.x(), at.y(), step});
    }
}

void PieInputArea::resetTwoFinger()
{
    m_twoFinger = TwoFinger::Undecided;
    m_pendingTurn = 0;
    m_pendingScale = 0;
}

void PieInputArea::twoFinger(const char *device, qreal logScale, qreal degrees, QPointF at, qreal &acc)
{
    if (m_twoFinger == TwoFinger::Undecided) {
        if (!controlActive()) {
            m_twoFinger = TwoFinger::Both; // nothing to twist: a pinch zooms from the start
        } else {
            m_pendingTurn += degrees;
            m_pendingScale += logScale;
            if (std::abs(m_pendingTurn) >= values().twistLock) {
                m_twoFinger = TwoFinger::Twist;
                degrees = m_pendingTurn; // nothing of the turn is lost
            } else if (std::abs(m_pendingScale) >= std::log1p(values().zoomLock)) {
                m_twoFinger = TwoFinger::Zoom;
                logScale = m_pendingScale;
            } else {
                qCDebug(lcInput) << device << "two fingers undecided: turned" << m_pendingTurn << "scaled" << std::exp(m_pendingScale);
                return;
            }
            m_pendingTurn = m_pendingScale = 0;
        }
    }
    // CT-15: the recogniser's decision, for a twist that does not tick.
    qCDebug(lcInput) << device << "two fingers" << (m_twoFinger == TwoFinger::Twist ? "twist" : m_twoFinger == TwoFinger::Zoom ? "zoom" : "both")
                     << "turn" << degrees << "scale" << std::exp(logScale);
    if (m_twoFinger != TwoFinger::Zoom && degrees != 0) {
        route({device, "rotate", "", at.x(), at.y(), degrees});
    }
    if (m_twoFinger != TwoFinger::Twist && logScale != 0) {
        pinchNotches(device, logScale, at, acc);
    }
}

void PieInputArea::touchPinch(qreal change)
{
    // A pause ends the pinch: what was left of a notch does not carry over (IN-8).
    if (!m_hostPinchClock.isValid() || m_hostPinchClock.elapsed() > hostPinchPauseMs) {
        m_hostPinch = 0;
    }
    m_hostPinchClock.start();
    if (change > -1) {
        pinchNotches("touch-screen", std::log1p(change), QPointF(), m_hostPinch);
    }
}

void PieInputArea::mousePressEvent(QMouseEvent *e)
{
    m_metaAlone = false; // Meta with a click is not a tap
    const QString d = deviceOf(e);
    pointerIsAt(e->position());
    notePointer(e->position());
    const bool open = pieOpen();
    if (!route({d.toStdString(), "press", buttonOf(d, e->button()).toStdString(), e->position().x(), e->position().y(), 0}) && !open) {
        // No pie and no binding (a left click on the wallpaper, a click on a
        // reply field under the area): it goes on to what lies below.
        e->ignore();
        return;
    }
    e->accept();
}

void PieInputArea::mouseReleaseEvent(QMouseEvent *e)
{
    const QString d = deviceOf(e);
    pointerIsAt(e->position());
    route({d.toStdString(), "release", buttonOf(d, e->button()).toStdString(), e->position().x(), e->position().y(), 0});
    e->accept();
}

void PieInputArea::mouseMoveEvent(QMouseEvent *e)
{
    notePointer(e->position());
    if (!movedTo(e->position())) {
        // A still pointer is not input: it must not switch the active input
        // or take the aim from the keys (rule 1.9).
        e->accept();
        return;
    }
    route({deviceOf(e).toStdString(), "move", "", e->position().x(), e->position().y(), 0});
    e->accept();
}

QString PieInputArea::hoverDevice(const QHoverEvent *e) const
{
    const QString d = deviceOf(e);
    // Hover carries Qt Quick's mouse, whichever pointer moved (IN-20). A
    // Wayland client cannot tell a touchpad's pointer from a mouse's anyway:
    // once a touchpad was used, its hover stays the touchpad's, until a
    // press, a wheel or a key says otherwise.
    if (d == QLatin1String("mouse") && activeInput() == QLatin1String("touchpad")) {
        return QStringLiteral("touchpad");
    }
    return d;
}

void PieInputArea::hoverEnterEvent(QHoverEvent *e)
{
    notePointer(e->position());
    if (hoverOfFinger(e)) {
        m_lastPointer = e->position();
        e->accept();
        return;
    }
    if (!movedTo(e->position())) {
        // A still pointer is not input: it must not switch the active input
        // or take the aim from the keys (rule 1.9).
        e->accept();
        return;
    }
    route({hoverDevice(e).toStdString(), "move", "", e->position().x(), e->position().y(), 0});
    e->accept();
}

void PieInputArea::hoverMoveEvent(QHoverEvent *e)
{
    notePointer(e->position());
    if (hoverOfFinger(e)) {
        m_lastPointer = e->position();
        e->accept();
        return;
    }
    if (!movedTo(e->position())) {
        // A still pointer is not input: it must not switch the active input
        // or take the aim from the keys (rule 1.9).
        e->accept();
        return;
    }
    route({hoverDevice(e).toStdString(), "move", "", e->position().x(), e->position().y(), 0});
    e->accept();
}

bool PieInputArea::penEvent(QTabletEvent *e)
{
    // Not over a list (its rows and drag take the pen), and only where this
    // area is, unless a press here is still down.
    if (!isVisible() || !isEnabled() || m_overList) {
        m_penDown = false;
        return false;
    }
    const QPointF p = mapFromScene(e->scenePosition());
    if (!m_penDown && !contains(p)) {
        return false;
    }
    const bool open = pieOpen();
    const std::string button = buttonOf(QStringLiteral("pen"), e->button()).toStdString();
    bool held = false;
    switch (e->type()) {
    case QEvent::TabletPress:
        pointerIsAt(p);
        notePointer(p);
        held = route({"pen", "press", button, p.x(), p.y(), 0}) || open;
        m_penDown = held;
        break;
    case QEvent::TabletRelease:
        if (!m_penDown) {
            return open;
        }
        pointerIsAt(p);
        route({"pen", "release", button, p.x(), p.y(), 0});
        m_penDown = e->buttons() != Qt::NoButton;
        held = true;
        break;
    case QEvent::TabletMove:
        notePointer(p);
        // A pen hovering over a closed surface is not held: what lies below keeps it.
        held = open || m_penDown;
        if (movedTo(p)) {
            route({"pen", "move", "", p.x(), p.y(), 0});
        }
        break;
    default:
        return false;
    }
    if (held) {
        e->accept();
    }
    return held;
}

void PieInputArea::noteFinger(const QTouchEvent *e)
{
    if (!e->device() || e->device()->type() != QInputDevice::DeviceType::TouchScreen) {
        return;
    }
    m_fingerOnWindow = e->type() == QEvent::TouchBegin || e->type() == QEvent::TouchUpdate;
    if (!e->points().isEmpty()) {
        m_fingerAt = e->points().first().scenePosition();
    }
}

bool PieInputArea::hoverOfFinger(const QHoverEvent *e) const
{
    // Qt Quick reports a hover where the finger is, for a stroke that another
    // item of the surface holds too, and once more with the frame after its
    // lift. That is no mouse: taken for one, a finger's stroke on the host's
    // own widget turned its rings into a node chain.
    return m_fingerOnWindow || (m_fingerAt && (mapToScene(e->position()) - *m_fingerAt).manhattanLength() < 2);
}

bool PieInputArea::eventFilter(QObject *watched, QEvent *e)
{
    if (watched == m_window
        && (e->type() == QEvent::TouchBegin || e->type() == QEvent::TouchUpdate || e->type() == QEvent::TouchEnd || e->type() == QEvent::TouchCancel)) {
        noteFinger(static_cast<QTouchEvent *>(e));
    }
    if (watched == m_window
        && (e->type() == QEvent::TabletPress || e->type() == QEvent::TabletMove || e->type() == QEvent::TabletRelease)) {
        return penEvent(static_cast<QTabletEvent *>(e));
    }
    if (watched == m_window && m_regrabMouse
        && (e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonRelease)) {
        // The stroke the window's deactivation took the grab from: its next
        // event is this area's again, so Qt Quick delivers its moves and
        // release here. A move with no button down, or a new press, says
        // its release went elsewhere: the stroke is over.
        m_regrabMouse = false;
        auto *me = static_cast<QMouseEvent *>(e);
        if (isVisible() && isEnabled() && pieOpen() && e->type() != QEvent::MouseButtonPress
            && (e->type() == QEvent::MouseButtonRelease || me->buttons() != Qt::NoButton)) {
            regrab(me);
        } else {
            cancelPointer();
            cancelStrokes({QStringLiteral("mouse"), QStringLiteral("touchpad"), QStringLiteral("pen")});
        }
    }
    if (watched == m_window && m_regrabTouch && (e->type() == QEvent::TouchUpdate || e->type() == QEvent::TouchEnd)) {
        m_regrabTouch = false;
        if (isVisible() && isEnabled() && pieOpen()) {
            regrab(static_cast<QTouchEvent *>(e));
        } else {
            cancelPointer();
            cancelStrokes({QStringLiteral("touch-screen")});
        }
    }
    if (watched == m_window && (e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonPress) && !(isVisible() && isEnabled())) {
        // Hidden while no pie is open, this area is told nothing: noted here,
        // a pointer that goes away and comes back to the very pixel where it
        // last was is not taken for one that never moved.
        const QPointF p = mapFromScene(static_cast<QMouseEvent *>(e)->scenePosition());
        m_pointerLeft = m_pointerLeft || (m_lastPointer && *m_lastPointer != p);
    }
    return QQuickItem::eventFilter(watched, e);
}

void PieInputArea::ownedTouch(QTouchEvent *e)
{
    // No hold either: a finger resting on the letters is still the stroke.
    m_holdTimer.stop();
    m_holdArmed = false;
    for (const QEventPoint &tp : e->points()) {
        if (tp.id() != m_strokeTouch || tp.state() == QEventPoint::Stationary) {
            continue;
        }
        const QPointF p = tp.position();
        movedTo(p);
        const bool lifted = tp.state() == QEventPoint::Released;
        if (lifted && m_touchesDown > 0) {
            m_multiTouch = true; // the fingers left do nothing, down to the last
        }
        route({"touch-screen", lifted ? "release" : "move", "", p.x(), p.y(), 0});
        break;
    }
    e->accept();
}

void PieInputArea::dropTouchPress()
{
    // The press of a hold that summoned is the controller's too: the host
    // opened the pie held. Another pointer's press is not the finger's.
    if ((m_enginePressed && m_strokeDevice == "touch-screen") || (m_holdSummoned && pieOpen())) {
        m_enginePressed = true;
        cancelPointer();
    }
    m_holdSummoned = false;
    const int down = m_touchesDown;
    cancelStrokes({QStringLiteral("touch-screen")});
    m_touchesDown = down;
}

void PieInputArea::touchEvent(QTouchEvent *e)
{
    if (e->type() == QEvent::TouchCancel) {
        // The compositor took the fingers (KWin does for its own swipes): no
        // lift, so the press ends with no gesture and chooses nothing (the
        // gesture vocabulary's rule 4).
        qCDebug(lcInput) << "touch cancelled";
        dropTouchPress();
        m_touchesDown = 0;
        e->accept();
        return;
    }
    if (e->points().isEmpty()) {
        return;
    }
    m_touchesDown = 0;
    m_touchLifted = false;
    for (const QEventPoint &tp : e->points()) {
        if (tp.state() == QEventPoint::Released) {
            m_touchLifted = true;
        } else {
            ++m_touchesDown;
        }
    }
    if (e->type() == QEvent::TouchBegin) {
        // A new touch: whatever an earlier one left (a lost TouchEnd) is over.
        m_multiTouch = false;
        if (m_strokeDevice == "touch-screen" && strokeOwned()) {
            cancelPointer();
        }
        m_strokeTouch = e->points().first().id();
    } else if (m_strokeDevice == "touch-screen" && strokeOwned()) {
        ownedTouch(e);
        return;
    }
    const QPointF p = e->points().first().position();
    // Qt 6.12 also reports a hover from the mouse's pointer where the finger is:
    // noted here, it is a still pointer and does not make the mouse active.
    movedTo(p);
    if (e->points().size() >= 2 && e->type() != QEvent::TouchEnd) {
        // Two fingers: a twist turns an open control anywhere on the pie
        // (rule 2.9) and a pinch zooms (rule 1.15). The single-finger stroke
        // they interrupt is dropped, not released, so it chooses nothing.
        const QPointF a = e->points().at(0).position(), b = e->points().at(1).position();
        const qreal angle = std::atan2(b.y() - a.y(), b.x() - a.x()) * 180 / M_PI; // clockwise on screen
        const qreal dist = QLineF(a, b).length();
        const QPointF mid = (a + b) / 2;
        if (!m_multiTouch) {
            qCDebug(lcInput) << "touch-screen two fingers down: angle" << angle << "distance" << dist;
            dropTouchPress(); // on a pie and on an open control alike (rule 4)
            m_multiTouch = true;
        } else {
            qreal turn = angle - m_touchAngle;
            turn -= 360 * std::round(turn / 360);
            const qreal scale = m_touchDistance > 0 && dist > 0 ? std::log(dist / m_touchDistance) : 0;
            twoFinger("touch-screen", scale, turn, mid, m_touchPinch);
        }
        m_touchAngle = angle;
        m_touchDistance = dist;
        e->accept();
        return;
    }
    if (m_multiTouch) {
        if (e->type() == QEvent::TouchEnd) {
            m_multiTouch = false;
        }
        e->accept();
        return; // The rest of a two-finger gesture, down to the last finger.
    }
    switch (e->type()) {
    case QEvent::TouchBegin:
        if (!m_router) {
            loadMatrix(); // for the row's hold timing
        }
        m_touchStart = p;
        m_touchBeginTime = e->timestamp();
        m_touchClock.start();
        m_holdArmed = true;
        m_holdSummoned = false;
        m_holdTimerLate = false;
        m_holdTimer.start(touchHold().ms, this);
        notePointer(p);
        route({"touch-screen", "press", "", p.x(), p.y(), 0});
        break;
    case QEvent::TouchUpdate:
        if ((m_holdTimer.isActive() || m_holdArmed) && QLineF(p, m_touchStart).length() > touchHold().tolerance) {
            // Moved on: a stroke, not a hold (a hold that moves on chooses
            // where it is lifted, the pie navigation rule).
            m_holdTimer.stop();
            m_holdArmed = false;
        }
        route({"touch-screen", "move", "", p.x(), p.y(), 0});
        break;
    case QEvent::TouchEnd: {
        m_holdTimer.stop();
        // Whether it was a hold is judged by the events' own times, not by
        // when they were handled: on a busy machine the timer can come
        // before a quick tap's lift, or after a hold's (SH-C3).
        // Nor is it one when the lift is out of the hold distance, with no
        // move reported on the way.
        const HoldTiming hold = touchHold();
        const bool held = m_holdArmed && !m_holdSummoned && touchHeldFor(e) >= hold.ms && QLineF(p, m_touchStart).length() <= hold.tolerance;
        qCDebug(lcInput) << "touch lifted after" << touchHeldFor(e) << "ms (timestamps" << m_touchBeginTime << e->timestamp() << ")"
                         << (m_holdArmed ? "armed" : "not armed") << (m_holdSummoned ? "summoned" : "") << "pie open" << pieOpen() << "-> hold" << held;
        m_holdArmed = false;
        m_holdSummoned = false;
        if (held && pieOpen()) {
            // Held still on an open pie and lifted where it was: the hold
            // cancels, and its release chooses nothing.
            cancelPointer();
            route({"touch-screen", "hold", "", m_touchStart.x(), m_touchStart.y(), 0});
            break;
        }
        if (held) {
            // Held long enough with no pie open, but the timer had not come
            // yet: the hold summons now, and this is its release.
            route({"touch-screen", "hold", "", m_touchStart.x(), m_touchStart.y(), 0});
        }
        route({"touch-screen", "release", "", p.x(), p.y(), 0});
        break;
    }
    default:
        break;
    }
    e->accept();
}

void PieInputArea::timerEvent(QTimerEvent *e)
{
    if (e->timerId() == m_holdTimer.timerId()) {
        m_holdTimer.stop();
        qCDebug(lcInput) << "touch hold timer: pie open" << pieOpen() << (m_holdArmed ? "armed" : "not armed");
        if (pieOpen() || !m_holdArmed) {
            // On an open pie a hold only counts once it is lifted without
            // moving (TouchEnd, by the events' times); one that moves on is
            // the hold path's stroke.
            return;
        }
        if (!m_holdTimerLate) {
            // On a busy computer a quick tap's lift may be waiting behind this
            // timer: what has already come is handled first, and the finger
            // must still be down after it (the gesture vocabulary's rule 5).
            m_holdTimerLate = true;
            m_holdTimer.start(0, this);
            return;
        }
        // No pie open: the hold summons while the finger is still down.
        m_holdSummoned = true;
        route({"touch-screen", "hold", "", m_touchStart.x(), m_touchStart.y(), 0});
        return;
    }
    QQuickItem::timerEvent(e);
}

QString PieInputArea::keyControl(const QKeyEvent *e)
{
    // The matrix names a key as it reads, the same on the keypad as on the
    // main block: keypad Enter is "Enter", keypad Up (NumLock off) "Up",
    // keypad plus "+". So the keypad modifier is dropped.
    Qt::KeyboardModifiers mods = e->modifiers() & ~Qt::KeypadModifier;
    // A symbol that takes Shift to type (plus on a US layout is Shift+=) is
    // that symbol: Shift is how it was typed, not part of the combination.
    // Letters, digits, space and the named keys (Shift+F10, Shift+Tab) keep it.
    // Shift+Tab arrives as a key of its own, Backtab: it is Tab with Shift.
    const bool backtab = e->key() == Qt::Key_Backtab;
    if (backtab) {
        mods |= Qt::ShiftModifier;
    }
    const int key = backtab ? int(Qt::Key_Tab) : e->key();
    const bool symbol = key > Qt::Key_Space && key <= Qt::Key_AsciiTilde && !(key >= Qt::Key_0 && key <= Qt::Key_9) && !(key >= Qt::Key_A && key <= Qt::Key_Z);
    if (symbol) {
        mods &= ~Qt::ShiftModifier;
    }
    return QKeySequence(QKeyCombination(mods, Qt::Key(key))).toString(QKeySequence::PortableText);
}

void PieInputArea::keyPressEvent(QKeyEvent *e)
{
    if (e->isAutoRepeat() && e->key() != Qt::Key_Left && e->key() != Qt::Key_Right && e->key() != Qt::Key_Up && e->key() != Qt::Key_Down) {
        e->accept();
        return;
    }
    // Modifier presses alone are not combinations.
    switch (e->key()) {
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
        // With a pie open the session blocks KWin's Meta shortcut, so a Meta
        // tap reaches this surface as the key itself (HS-18): noted here,
        // it counts as a tap if no other key comes before its release.
        m_metaAlone = pieOpen();
        e->accept();
        return;
    case Qt::Key_Control:
    case Qt::Key_Shift:
    case Qt::Key_Alt:
        m_metaAlone = false;
        e->accept();
        return;
    default:
        m_metaAlone = false;
        break;
    }
    const QString control = keyControl(e);
    const bool open = pieOpen();
    if (!route({"keyboard", "key", control.toStdString(), 0, 0, 0}) && !open) {
        e->ignore(); // No pie holds it: a key with no binding goes on (Esc to a list's own handler).
        return;
    }
    e->accept(); // Held by the pie (rule 1.11).
}

void PieInputArea::keyReleaseEvent(QKeyEvent *e)
{
    if (e->isAutoRepeat()) {
        e->accept();
        return;
    }
    if (e->key() == Qt::Key_Meta || e->key() == Qt::Key_Super_L || e->key() == Qt::Key_Super_R) {
        const bool tap = m_metaAlone && pieOpen();
        m_metaAlone = false;
        if (tap) {
            const QPointF at = m_lastPointer.value_or(QPointF(width() / 2, height() / 2));
            modifierTapped(QStringLiteral("Meta"), at.x(), at.y());
        }
        e->accept();
        return;
    }
    // Version 8: Enter chooses as it is let go (the pie navigation rule).
    const QString control = keyControl(e);
    const bool open = pieOpen();
    if (!route({"keyboard", "key-release", control.toStdString(), 0, 0, 0}) && !open) {
        e->ignore();
        return;
    }
    e->accept();
}

void PieInputArea::wheelEvent(QWheelEvent *e)
{
    const qreal notches = e->angleDelta().y() / 120.0;
    const bool open = pieOpen();
    const std::string control = (e->modifiers() & Qt::ControlModifier) ? "Ctrl" : "";
    if (!route({deviceOf(e).toStdString(), "scroll", control, e->position().x(), e->position().y(), notches, qreal(e->pixelDelta().y())})
        && !open) {
        e->ignore(); // No pie holds it: an unbound scroll goes on to what lies below.
        return;
    }
    e->accept();
}

bool PieInputArea::event(QEvent *e)
{
    if (lcInput().isDebugEnabled() && e->isPointerEvent()) {
        const auto *pe = static_cast<QPointerEvent *>(e);
        qCDebug(lcInput) << "event" << e->type() << (pe->pointingDevice() ? pe->pointingDevice()->name() : QString());
    }
    if (e->type() == QEvent::NativeGesture) {
        auto *g = static_cast<QNativeGestureEvent *>(e);
        if (g->gestureType() == Qt::ZoomNativeGesture) {
            // The change in scale since the last event (0.1: 10% larger).
            if (g->value() > -1) {
                twoFinger("touchpad", std::log1p(g->value()), 0, g->position(), m_pinch);
            }
        } else if (g->gestureType() == Qt::RotateNativeGesture) {
            // A two-finger twist on the touchpad (rule 2.9): degrees,
            // clockwise positive as Wayland's pointer gestures report it.
            if (g->value() != 0) {
                twoFinger("touchpad", 0, g->value(), g->position(), m_pinch);
            }
        } else if (g->gestureType() == Qt::BeginNativeGesture || g->gestureType() == Qt::EndNativeGesture) {
            // Each pinch starts afresh: no leftover notch, no lock (IN-8).
            m_pinch = 0;
            resetTwoFinger();
        }
        e->accept();
        return true;
    }
    return QQuickItem::event(e);
}

void PieInputArea::itemChange(ItemChange change, const ItemChangeData &value)
{
    if (change == ItemSceneChange) {
        if (m_window) {
            m_window->removeEventFilter(this);
        }
        m_window = value.window;
        m_penDown = false;
        if (m_window) {
            m_window->installEventFilter(this);
        }
    }
    if (change == ItemVisibleHasChanged && value.boolValue) {
        m_pointerSeen = false; // learn the pointer again each time the pie surface appears
    }
    if ((change == ItemVisibleHasChanged || change == ItemEnabledHasChanged) && !value.boolValue) {
        // Hidden or disabled mid-stroke: Qt Quick ungrabs, and no release or
        // TouchEnd comes. A running hold must not summon from a hidden area.
        qCDebug(lcInput) << (change == ItemVisibleHasChanged ? "hidden" : "disabled");
        m_regrabMouse = false;
        m_regrabTouch = false;
        cancelPointer(); // the engine's press, if any, gets no release (IN-2)
        cancelStrokes();
    }
    QQuickItem::itemChange(change, value);
}

#include "moc_pieinputarea.cpp"
