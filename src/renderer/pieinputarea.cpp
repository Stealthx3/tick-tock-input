// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "pieinputarea.h"
#include "matrixfile.h"
#include "ticktock-input.h"

#include <QFile>
#include <QLoggingCategory>
#include <QKeySequence>
#include <QNativeGestureEvent>
#include <QPointingDevice>
#include <QQuickWindow>
#include <QTabletEvent>

#include <algorithm>
#include <cmath>

using namespace ticktock::input;
using ticktock::input::qml::defaultMatrixPath;

// QT_LOGGING_RULES="org.ticktock.input.debug=true" logs every routed event.
Q_LOGGING_CATEGORY(lcInput, "org.ticktock.input", QtWarningMsg)

namespace
{
// Fallback when the matrix gives the touch screen no hold timing (format 4
// puts it in the touch screen row, as a guess: the design documents set none).
constexpr int fallbackHoldMs = 500;
constexpr qreal fallbackHoldTolerance = 12;
// PLACEHOLDER: a stick tilted less than this reads as centered. Common
// gamepad dead zones are 10 to 20%; no design document sets one.
constexpr qreal stickDeadZone = 0.15;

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
    const QString path = m_matrixPath.isEmpty() ? defaultMatrixPath() : m_matrixPath;
    QFile f(path);
    if (path.isEmpty() || !f.open(QIODevice::ReadOnly)) {
        m_lastError = QStringLiteral("cannot read the input matrix %1").arg(path.isEmpty() ? QStringLiteral("(not installed)") : path);
        qWarning("PieInputArea: %s", qPrintable(m_lastError));
        Q_EMIT matrixChanged();
        return;
    }
    MatrixReadResult r = readMatrix(f.readAll().toStdString());
    if (!r.matrix) {
        m_lastError = QString::fromStdString(r.errors.front());
        qWarning("PieInputArea: %s: %s", qPrintable(path), qPrintable(m_lastError));
        Q_EMIT matrixChanged();
        return;
    }
    for (const QString &extra : std::as_const(m_extraMatrixPaths)) {
        QFile ef(extra);
        MatrixReadResult er = ef.open(QIODevice::ReadOnly) ? readMatrix(ef.readAll().toStdString()) : MatrixReadResult{};
        if (!er.matrix) {
            m_lastError = QStringLiteral("cannot read the input matrix %1%2").arg(extra, er.errors.empty() ? QString() : QStringLiteral(": ") + QString::fromStdString(er.errors.front()));
            qWarning("PieInputArea: %s", qPrintable(m_lastError));
            Q_EMIT matrixChanged();
            return;
        }
        r.matrix->addRows(*er.matrix);
    }
    m_lastError.clear();
    m_router = std::make_unique<InputRouter>(std::move(*r.matrix));
    applySettings();
    Q_EMIT matrixChanged();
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

int PieInputArea::touchHoldMs() const
{
    const HoldTiming *h = m_router ? m_router->matrix().holdTiming("touch-screen") : nullptr;
    return h ? h->ms : fallbackHoldMs;
}

qreal PieInputArea::touchHoldTolerance() const
{
    const HoldTiming *h = m_router ? m_router->matrix().holdTiming("touch-screen") : nullptr;
    return h ? h->tolerance : fallbackHoldTolerance;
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
    // The engine calls the touch screen "touch"; the other names are the matrix's.
    m_controller->setProperty("input", input == QLatin1String("touch-screen") ? QStringLiteral("touch") : input);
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

void PieInputArea::cancelStrokes(const QStringList &inputs)
{
    const bool all = inputs.isEmpty();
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
    if (!open) {
        // Closed: a key or button still down never chooses on the next pie
        // (the pie navigation rule), and a touch held here summons nothing.
        cancelStrokes();
    }
}

void PieInputArea::mouseUngrabEvent()
{
    // Another item took the pointer, or the press ended (then nothing is left
    // to forget): its release will not come here.
    cancelStrokes({QStringLiteral("mouse"), QStringLiteral("touchpad"), QStringLiteral("pen")});
}

void PieInputArea::touchUngrabEvent()
{
    // Qt Quick ungrabs each finger as it lifts, which the touch events here
    // already ended; only a grab taken away while fingers are down ends the
    // stroke without a TouchEnd.
    if (m_touchesDown > 0 && !m_touchLifted) {
        cancelStrokes({QStringLiteral("touch-screen")});
    }
}

std::size_t PieInputArea::route(const RawEvent &raw)
{
    if (!m_router) {
        loadMatrix();
        if (!m_router) {
            return 0;
        }
    }
    const std::string before = m_router->activeInput();
    const std::vector<Intent> intents = m_router->handle(raw, PieState{pieOpen(), controlActive(), pullAimed(), m_onTimepiece, m_overList, m_listOlderUp});
    qCDebug(lcInput) << raw.device.c_str() << raw.event.c_str() << raw.control.c_str() << raw.x << raw.y << "->" << intents.size() << "intent(s)";
    if (m_router->activeInput() != before) {
        tellInput();
        Q_EMIT activeInputChanged();
    }
    updateActivateHeld(); // before the intents: it is false by the time of a select
    for (const Intent &i : intents) {
        apply(i);
    }
    return intents.size();
}

void PieInputArea::apply(const Intent &i)
{
    const int mode = qml::controllerMode(i.mode);
    if (i.kind == IntentKind::SummonHome || i.kind == IntentKind::SummonContext) {
        Q_EMIT summonRequested(i.kind == IntentKind::SummonHome ? QStringLiteral("home") : QStringLiteral("context"), i.x, i.y, i.held, mode);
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
        break;
    case IntentKind::Release:
        QMetaObject::invokeMethod(c, "pointerReleased", Q_ARG(qreal, i.x), Q_ARG(qreal, i.y));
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
        c->setProperty("mode", mode);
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
    case IntentKind::Overlay:
    case IntentKind::SummonMenuBar:
    case IntentKind::ScrollList:
    case IntentKind::SummonHome:
    case IntentKind::SummonContext:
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
    if (m_lastPointer && *m_lastPointer == p) {
        return false;
    }
    m_lastPointer = p;
    return true;
}

void PieInputArea::resetPointer()
{
    m_pointerSeen = false;
}

void PieInputArea::modifierTapped(const QString &key, qreal x, qreal y)
{
    // The pie opens where the pointer is: a report at that spot is not motion.
    m_lastPointer = QPointF(x, y);
    route({"keyboard", "key-tap", key.toStdString(), x, y, 0});
}

void PieInputArea::gamepadButton(const QString &button, bool pressed)
{
    route({"controller", pressed ? "press" : "release", button.toStdString(), 0, 0, 0});
}

void PieInputArea::gamepadStick(const QString &stick, qreal x, qreal y)
{
    QPointF p(x, y);
    if (std::hypot(x, y) < stickDeadZone) {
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

void PieInputArea::touchPinch(qreal change)
{
    // PLACEHOLDER, as for the other pinches: 12% of pinch is one notch.
    m_hostPinch += change;
    while (std::abs(m_hostPinch) >= 0.12) {
        const qreal step = m_hostPinch > 0 ? 1 : -1;
        m_hostPinch -= step * 0.12;
        route({"touch-screen", "pinch", "", 0, 0, step});
    }
}

void PieInputArea::mousePressEvent(QMouseEvent *e)
{
    m_metaAlone = false; // Meta with a click is not a tap
    const QString d = deviceOf(e);
    m_lastPointer = e->position();
    notePointer(e->position());
    route({d.toStdString(), "press", buttonOf(d, e->button()).toStdString(), e->position().x(), e->position().y(), 0});
    e->accept();
}

void PieInputArea::mouseReleaseEvent(QMouseEvent *e)
{
    const QString d = deviceOf(e);
    m_lastPointer = e->position();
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
        m_lastPointer = p;
        notePointer(p);
        held = route({"pen", "press", button, p.x(), p.y(), 0}) || open;
        m_penDown = held;
        break;
    case QEvent::TabletRelease:
        if (!m_penDown) {
            return open;
        }
        m_lastPointer = p;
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

bool PieInputArea::eventFilter(QObject *watched, QEvent *e)
{
    if (watched == m_penWindow
        && (e->type() == QEvent::TabletPress || e->type() == QEvent::TabletMove || e->type() == QEvent::TabletRelease)) {
        return penEvent(static_cast<QTabletEvent *>(e));
    }
    return QQuickItem::eventFilter(watched, e);
}

void PieInputArea::touchEvent(QTouchEvent *e)
{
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
    }
    const QPointF p = e->points().first().position();
    // Qt 6.12 also reports a hover from the mouse's pointer where the finger is:
    // noted here, it is a still pointer and does not make the mouse active.
    movedTo(p);
    if (e->points().size() >= 2 && e->type() != QEvent::TouchEnd && e->type() != QEvent::TouchCancel) {
        // Two fingers: a twist turns an open control anywhere on the pie
        // (rule 2.9) and a pinch zooms (rule 1.15). The single-finger stroke
        // they interrupt is dropped, not released, so it chooses nothing.
        const QPointF a = e->points().at(0).position(), b = e->points().at(1).position();
        const qreal angle = std::atan2(b.y() - a.y(), b.x() - a.x()) * 180 / M_PI; // clockwise on screen
        const qreal dist = QLineF(a, b).length();
        const QPointF mid = (a + b) / 2;
        if (!m_multiTouch) {
            m_multiTouch = true;
            m_holdTimer.stop();
            m_touchPinch = 0;
            dropActivate();
            if (controlActive()) {
                // A control's own drag ends here; a pie's stroke is dropped
                // instead, since releasing it would choose a slice.
                route({"touch-screen", "release", "", a.x(), a.y(), 0});
            }
        } else {
            qreal turn = angle - m_touchAngle;
            turn -= 360 * std::round(turn / 360);
            if (turn != 0) {
                route({"touch-screen", "rotate", "", mid.x(), mid.y(), turn});
            }
            if (m_touchDistance > 0) {
                // PLACEHOLDER, as for the touchpad: 12% of pinch is one notch.
                m_touchPinch += dist / m_touchDistance - 1;
                while (std::abs(m_touchPinch) >= 0.12) {
                    const qreal step = m_touchPinch > 0 ? 1 : -1;
                    m_touchPinch -= step * 0.12;
                    route({"touch-screen", "pinch", "", mid.x(), mid.y(), step});
                }
            }
        }
        m_touchAngle = angle;
        m_touchDistance = dist;
        e->accept();
        return;
    }
    if (m_multiTouch) {
        if (e->type() == QEvent::TouchEnd || e->type() == QEvent::TouchCancel) {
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
        m_holdArmed = false;
        m_holdTimer.start(touchHoldMs(), this);
        notePointer(p);
        route({"touch-screen", "press", "", p.x(), p.y(), 0});
        break;
    case QEvent::TouchUpdate:
        if ((m_holdTimer.isActive() || m_holdArmed) && QLineF(p, m_touchStart).length() > touchHoldTolerance()) {
            // Moved on: a stroke, not a hold (a hold that moves on chooses
            // where it is lifted, the pie navigation rule).
            m_holdTimer.stop();
            m_holdArmed = false;
        }
        route({"touch-screen", "move", "", p.x(), p.y(), 0});
        break;
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        m_holdTimer.stop();
        if (m_holdArmed) {
            // Held still on an open pie and lifted where it was: the hold
            // cancels, and its release chooses nothing.
            m_holdArmed = false;
            route({"touch-screen", "hold", "", m_touchStart.x(), m_touchStart.y(), 0});
            break;
        }
        route({"touch-screen", "release", "", p.x(), p.y(), 0});
        break;
    default:
        break;
    }
    e->accept();
}

void PieInputArea::timerEvent(QTimerEvent *e)
{
    if (e->timerId() == m_holdTimer.timerId()) {
        m_holdTimer.stop();
        if (pieOpen()) {
            // On an open pie a hold only counts once it is lifted without
            // moving (TouchEnd); one that moves on is the hold path's stroke.
            m_holdArmed = true;
            return;
        }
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
    const int key = e->key();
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
    if (route({"keyboard", "key", control.toStdString(), 0, 0, 0}) == 0 && !open) {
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
    if (route({"keyboard", "key-release", control.toStdString(), 0, 0, 0}) == 0 && !open) {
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
    if (route({deviceOf(e).toStdString(), "scroll", control, e->position().x(), e->position().y(), notches, qreal(e->pixelDelta().y())}) == 0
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
            // PLACEHOLDER: a pinch of 12% counts as one zoom notch (the
            // motion studies' notch is 12%).
            m_pinch += g->value();
            while (std::abs(m_pinch) >= 0.12) {
                const qreal step = m_pinch > 0 ? 1 : -1;
                m_pinch -= step * 0.12;
                route({"touchpad", "pinch", "", g->position().x(), g->position().y(), step});
            }
        } else if (g->gestureType() == Qt::RotateNativeGesture) {
            // A two-finger twist on the touchpad (rule 2.9): degrees,
            // clockwise positive as Wayland's pointer gestures report it.
            if (g->value() != 0) {
                route({"touchpad", "rotate", "", g->position().x(), g->position().y(), g->value()});
            }
        } else if (g->gestureType() == Qt::EndNativeGesture) {
            m_pinch = 0;
        }
        e->accept();
        return true;
    }
    return QQuickItem::event(e);
}

void PieInputArea::itemChange(ItemChange change, const ItemChangeData &value)
{
    if (change == ItemSceneChange) {
        if (m_penWindow) {
            m_penWindow->removeEventFilter(this);
        }
        m_penWindow = value.window;
        m_penDown = false;
        if (m_penWindow) {
            m_penWindow->installEventFilter(this);
        }
    }
    if (change == ItemVisibleHasChanged && value.boolValue) {
        m_pointerSeen = false; // learn the pointer again each time the pie surface appears
    }
    if ((change == ItemVisibleHasChanged || change == ItemEnabledHasChanged) && !value.boolValue) {
        // Hidden or disabled mid-stroke: Qt Quick ungrabs, and no release or
        // TouchEnd comes. A running hold must not summon from a hidden area.
        cancelStrokes();
    }
    QQuickItem::itemChange(change, value);
}

#include "moc_pieinputarea.cpp"
