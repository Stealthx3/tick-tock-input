// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "input.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <QJsonObject>

namespace ticktock::input
{

namespace
{
Intent make(IntentKind kind, double x = 0, double y = 0)
{
    Intent i{};
    i.kind = kind;
    i.x = x;
    i.y = y;
    return i;
}

// The format version each name came in (IN-16): an older document may not
// use a newer name, since a reader of its own version would refuse it.
int sinceVersion(const std::string &name)
{
    static const std::map<std::string, int> since = {
        // events
        {"rotate", 2}, {"stick", 3}, {"trigger", 3}, {"gesture", 3}, {"drag", 7}, {"key-release", 8},
        // intents
        {"turn", 2}, {"twist", 2}, {"jump", 2}, {"pull", 3}, {"step2", 3}, {"overlay", 3}, {"summon-menu-bar", 6},
        {"scroll-list", 7}, {"item-context", 9}, {"dismiss", 11}, {"summon-status", 12}, {"step-stop", 13}, {"primary", 14}, {"secondary", 15},
        // when
        {"control", 2}, {"pull-slice", 4}, {"timepiece", 5}, {"list", 7},
    };
    const auto it = since.find(name);
    return it == since.end() ? 1 : it->second;
}

std::string str(const QJsonValue &v)
{
    return v.toString().toStdString();
}

bool controlMatches(const std::string &pattern, const std::string &control)
{
    if (pattern.empty()) {
        return true;
    }
    if (pattern.size() >= 2 && pattern.compare(pattern.size() - 2, 2, "+*") == 0) {
        const std::string prefix = pattern.substr(0, pattern.size() - 1); // "Ctrl+"
        return control.size() > prefix.size() && control.compare(0, prefix.size(), prefix) == 0;
    }
    return pattern == control;
}
} // namespace

const MatrixRow *Matrix::row(const std::string &input) const
{
    for (const MatrixRow &r : rows) {
        if (r.input == input) {
            return &r;
        }
    }
    return nullptr;
}

void Matrix::addRows(const Matrix &other)
{
    for (const MatrixRow &r : other.rows) {
        auto same = std::find_if(rows.begin(), rows.end(), [&](const MatrixRow &mine) {
            return mine.input == r.input;
        });
        if (same != rows.end()) {
            *same = r;
        } else {
            rows.push_back(r);
        }
    }
}

const HoldTiming *Matrix::holdTiming(const std::string &input) const
{
    const MatrixRow *r = row(input);
    return r && r->hold ? &*r->hold : nullptr;
}

MatrixReadResult readMatrix(const std::string &json)
{
    MatrixReadResult r;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(json), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        r.errors.push_back("not valid JSON: " + err.errorString().toStdString());
        return r;
    }
    const QJsonObject top = doc.object();
    if (top.value(QStringLiteral("format")).toString() != QLatin1String(MatrixFormatName)) {
        r.errors.push_back(std::string("not a matrix document: \"format\" must be \"") + MatrixFormatName + "\"");
        return r;
    }
    const int version = top.value(QStringLiteral("version")).toInt(0);
    if (version < 1 || version > MatrixFormatVersion) {
        r.errors.push_back("unsupported matrix version " + std::to_string(version));
        return r;
    }
    static const std::vector<std::string> intents = {"summon-home", "summon-context", "aim",  "press", "release", "step",  "select", "back",
                                                     "zoom",        "quick-select",   "turn", "twist", "jump",    "pull",  "step2",  "overlay", "summon-menu-bar", "scroll-list", "item-context",
                                                     "ignore",      "dismiss",        "summon-status",  "step-stop", "primary", "secondary"};
    static const std::vector<std::string> events = {"move", "press", "release", "key", "key-tap", "scroll", "pinch", "rotate", "hold", "stick", "trigger", "gesture", "drag", "key-release"};
    Matrix m;
    m.release = top.value(QStringLiteral("release")).toInt();
    m.device = str(top.value(QStringLiteral("device")));
    for (const QJsonValue &rv : top.value(QStringLiteral("rows")).toArray()) {
        const QJsonObject ro = rv.toObject();
        MatrixRow row;
        row.device = m.device;
        row.input = str(ro.value(QStringLiteral("input")));
        const std::string mode = str(ro.value(QStringLiteral("mode")));
        if (mode != "node-chain" && mode != "child-ring") {
            r.errors.push_back(row.input + ": \"mode\" must be node-chain or child-ring");
            continue;
        }
        row.mode = mode == "child-ring" ? PieMode::ChildRing : PieMode::NodeChain;
        row.modeIsGuess = ro.value(QStringLiteral("modeIsGuess")).toBool(false);
        row.source = str(ro.value(QStringLiteral("source")));
        if (ro.contains(QStringLiteral("hold"))) {
            const QJsonObject ho = ro.value(QStringLiteral("hold")).toObject();
            HoldTiming h;
            h.ms = ho.value(QStringLiteral("ms")).toInt(0);
            h.tolerance = ho.value(QStringLiteral("tolerance")).toDouble(0);
            h.isGuess = ho.value(QStringLiteral("isGuess")).toBool(false);
            h.note = str(ho.value(QStringLiteral("note")));
            if (h.ms <= 0 || h.tolerance < 0) {
                r.errors.push_back(row.input + ": \"hold\" needs \"ms\" above 0 and a \"tolerance\" of 0 or more");
            }
            row.hold = h;
            if (version < 4) {
                r.errors.push_back(row.input + ": \"hold\" needs version 4");
            }
        }
        for (const QJsonValue &bv : ro.value(QStringLiteral("bindings")).toArray()) {
            const QJsonObject bo = bv.toObject();
            Binding b;
            b.event = str(bo.value(QStringLiteral("event")));
            b.control = str(bo.value(QStringLiteral("control")));
            b.intent = str(bo.value(QStringLiteral("intent")));
            b.delta = bo.value(QStringLiteral("delta")).toInt(0);
            b.unit = str(bo.value(QStringLiteral("unit")));
            b.activates = bo.value(QStringLiteral("activates")).toBool(false);
            b.note = str(bo.value(QStringLiteral("note")));
            const std::string when = str(bo.value(QStringLiteral("when")));
            b.when = when == "open"     ? When::Open
                : when == "closed"     ? When::Closed
                : when == "control"    ? When::Control
                : when == "pull-slice" ? When::PullSlice
                : when == "timepiece"  ? When::Timepiece
                : when == "list"       ? When::List
                                       : When::Any;
            if (!when.empty() && when != "open" && when != "closed" && when != "control" && when != "pull-slice" && when != "timepiece"
                && when != "list") {
                r.errors.push_back(row.input + ": \"when\" must be open, closed, control, pull-slice, timepiece or list");
            }
            if (b.intent == "scroll-list" && b.unit != "rows" && b.unit != "pixels" && b.unit != "pages" && b.unit != "ends") {
                r.errors.push_back(row.input + ": \"scroll-list\" needs a \"unit\": rows, pixels, pages or ends");
            }
            if (std::find(events.begin(), events.end(), b.event) == events.end()) {
                r.errors.push_back(row.input + ": unknown event \"" + b.event + "\"");
            }
            if (std::find(intents.begin(), intents.end(), b.intent) == intents.end()) {
                r.errors.push_back(row.input + ": unknown intent \"" + b.intent + "\"");
            }
            for (const std::string &name : {b.event, b.intent, when}) {
                if (sinceVersion(name) > version) {
                    r.errors.push_back(row.input + ": \"" + name + "\" needs version " + std::to_string(sinceVersion(name)));
                }
            }
            if (b.intent == "zoom" && b.when == When::List && version < 10) {
                r.errors.push_back(row.input + ": zoom over a list needs version 10");
            }
            row.bindings.push_back(b);
        }
        if (row.input.empty()) {
            r.errors.push_back("a row has no \"input\"");
        }
        m.rows.push_back(row);
    }
    if (m.rows.empty()) {
        r.errors.push_back("the matrix has no rows");
    }
    if (r.errors.empty()) {
        r.matrix = std::move(m);
    }
    return r;
}

InputRouter::InputRouter(Matrix matrix, std::string initialInput)
    : m_matrix(std::move(matrix))
    , m_active(std::move(initialInput))
{
}

PieMode InputRouter::activeMode() const
{
    const MatrixRow *row = m_matrix.row(m_active);
    return row ? row->mode : PieMode::NodeChain;
}

void InputRouter::cancelStroke(const std::string &input)
{
    const std::string prefix = input + ":";
    const auto of = [&](const std::string &key) {
        return input.empty() || key.compare(0, prefix.size(), prefix) == 0;
    };
    if (of(m_heldSummon)) {
        m_heldSummon.clear();
    }
    if (of(m_activate)) {
        m_activate.clear();
    }
    std::erase_if(m_pressedWhileOpen, of);
}

std::vector<Intent> InputRouter::handle(const RawEvent &e, bool pieOpen, bool controlActive)
{
    return handle(e, PieState{pieOpen, controlActive, false});
}

std::vector<Intent> InputRouter::handle(const RawEvent &e, const PieState &pie)
{
    const bool pieOpen = pie.open;
    const bool controlActive = pie.controlActive && pieOpen;
    const bool pullAimed = pie.pullAimed && pieOpen;
    // The bare clock: zoom there must not take Ctrl+wheel from other surfaces.
    const bool onTimepiece = pie.onTimepiece && !pieOpen;
    const bool overList = pie.overList && !pieOpen;
    // A trigger taken as a button (zoom) acts once as it passes the threshold.
    bool triggerPressed = false;
    if (e.event == "trigger") {
        double &last = m_triggers[e.device + ":" + e.control];
        triggerPressed = last < TriggerPressThreshold && e.amount >= TriggerPressThreshold;
        last = e.amount;
    }
    std::vector<Intent> out;
    m_matched = false;
    const MatrixRow *row = m_matrix.row(e.device);
    if (!row) {
        return out;
    }

    // The held activate input. Any event with no pie open ends it, as does a
    // touch hold (its lift comes as "hold", not "release").
    const bool down = e.event == "press" || e.event == "key";
    const bool up = e.event == "release" || e.event == "key-release";
    if (!pieOpen || e.event == "hold" || (up && m_activate == e.device + ":" + e.control)) {
        m_activate.clear();
    }
    if (down && pieOpen) {
        const char *upEvent = e.event == "key" ? "key-release" : "release";
        for (const Binding &b : row->bindings) {
            if ((b.event == e.event || b.event == upEvent) && (b.intent == "press" || b.intent == "select")
                && controlMatches(b.control, e.control)) {
                m_activate = e.device + ":" + e.control;
                break;
            }
        }
    }

    // The release of a press that summoned the pie belongs to the engine's
    // stroke (one-stroke choice, or "released in the hub: stays open").
    const std::string key = e.device + ":" + e.control;
    if (e.event == "release" && !m_heldSummon.empty() && key == m_heldSummon) {
        m_heldSummon.clear();
        m_matched = true;
        if (pieOpen) {
            out.push_back(make(IntentKind::Release, e.x, e.y));
        }
        return out;
    }
    if (e.event == "press" && key == m_heldSummon) {
        m_heldSummon.clear(); // pressed again: the summoning press's release was lost
    }

    // Version 8, the pie navigation rule: activating on a release (Enter, a
    // controller's A) counts only for a press made while a pie was open, so
    // a key or button already down when a pie opens never chooses on its
    // release. Hold it, move, let go: that chooses.
    bool pressedWhileOpen = false;
    if (e.event == "press" || e.event == "key") {
        if (pieOpen) {
            m_pressedWhileOpen.insert(key);
        } else {
            m_pressedWhileOpen.erase(key);
        }
    } else if (e.event == "release" || e.event == "key-release") {
        pressedWhileOpen = m_pressedWhileOpen.erase(key) > 0;
    }

    for (const Binding &b : row->bindings) {
        if (b.event != e.event || !controlMatches(b.control, e.control)) {
            continue;
        }
        if ((b.when == When::Open && !pieOpen) || (b.when == When::Closed && pieOpen) || (b.when == When::Control && !controlActive)
            || (b.when == When::PullSlice && !pullAimed) || (b.when == When::Timepiece && !onTimepiece)
            || (b.when == When::List && !overList)) {
            continue;
        }
        m_matched = true;
        // A zoom switched off in the settings does nothing: the input is held,
        // not handed to a later binding (Ctrl+= is not a quick-select then).
        if (b.intent == "zoom"
            && ((b.event == "scroll" && !m_zoomInputs.wheel) || (b.event == "pinch" && !m_zoomInputs.pinch)
                || (b.event == "key" && !m_zoomInputs.keys) || (b.event == "trigger" && !m_zoomInputs.triggers))) {
            return out;
        }
        if (b.intent == "select" && (e.event == "release" || e.event == "key-release") && !pressedWhileOpen) {
            continue;
        }
        if (b.activates && e.device != m_active) {
            m_active = e.device;
            Intent mode = make(IntentKind::SetMode);
            mode.mode = row->mode;
            out.push_back(mode);
        }
        Intent i = make(IntentKind::Aim, e.x, e.y);
        if (b.intent == "ignore") {
            return out;
        } else if (b.intent == "summon-home" || b.intent == "summon-context") {
            i.kind = b.intent == "summon-home" ? IntentKind::SummonHome : IntentKind::SummonContext;
            i.mode = activeMode();
            i.held = e.event == "press" || e.event == "hold";
            if (i.held) {
                m_heldSummon = key;
            }
        } else if (b.intent == "aim" && e.event == "stick") {
            // A stick gives a direction, not a point: clockwise from 12.
            i.kind = IntentKind::AimAngle;
            i.x = i.y = 0;
            i.amount = std::min(1.0, std::hypot(e.x, e.y));
            i.angle = i.amount > 0 ? std::atan2(e.x, -e.y) * 180 / std::numbers::pi : 0;
            if (i.angle < 0) {
                i.angle += 360;
            }
        } else if (b.intent == "aim") {
            i.kind = IntentKind::Aim;
        } else if (b.intent == "press") {
            i.kind = IntentKind::Press;
        } else if (b.intent == "release") {
            i.kind = IntentKind::Release;
        } else if (b.intent == "step") {
            i.kind = IntentKind::Step;
            i.delta = b.delta != 0 ? b.delta : 1;
        } else if (b.intent == "select") {
            i.kind = IntentKind::Select;
        } else if (b.intent == "back") {
            i.kind = IntentKind::Back;
        } else if (b.intent == "zoom" && e.event == "trigger") {
            // Rule 1.15: a trigger zooms by a notch each time it is pressed.
            i.kind = IntentKind::Zoom;
            i.delta = b.delta != 0 ? b.delta : 1;
            if (!triggerPressed) {
                return out;
            }
        } else if (b.intent == "zoom" && e.event == "scroll" && b.delta == 0) {
            // One wheel notch is one zoom notch (rule 1.15). A high-resolution
            // wheel or a touchpad reports fractions of a notch: they add up,
            // and a change of direction starts over.
            i.kind = IntentKind::Zoom;
            double &acc = m_scrollZoom[e.device];
            int &target = m_scrollZoomWhen[e.device];
            if (target != static_cast<int>(b.when)) {
                target = static_cast<int>(b.when); // half a notch on the clock is not the pie's (IN-8)
                acc = 0;
            }
            if ((acc > 0 && e.amount < 0) || (acc < 0 && e.amount > 0)) {
                acc = 0;
            }
            acc += e.amount;
            i.delta = static_cast<int>(acc); // toward zero
            acc -= i.delta;
            if (i.delta == 0) {
                return out;
            }
        } else if (b.intent == "zoom") {
            i.kind = IntentKind::Zoom;
            i.delta = b.delta != 0 ? b.delta : (e.amount > 0 ? 1 : e.amount < 0 ? -1 : 0);
            if (i.delta == 0) {
                return out;
            }
        } else if (b.intent == "quick-select") {
            i.kind = IntentKind::QuickSelect;
            i.text = e.control;
        } else if (b.intent == "turn" || b.intent == "twist") {
            i.kind = b.intent == "turn" ? IntentKind::Turn : IntentKind::Twist;
            i.amount = e.amount;
            if (i.amount == 0) {
                return out;
            }
        } else if (b.intent == "jump") {
            i.kind = IntentKind::Jump;
            i.delta = b.delta != 0 ? b.delta : 1;
        } else if (b.intent == "step2") {
            i.kind = IntentKind::Step2;
            i.delta = b.delta != 0 ? b.delta : 1;
        } else if (b.intent == "step-stop") {
            i.kind = IntentKind::StepStop;
            i.delta = b.delta != 0 ? b.delta : 1;
        } else if (b.intent == "primary") {
            i.kind = IntentKind::Primary;
        } else if (b.intent == "secondary") {
            i.kind = IntentKind::Secondary;
        } else if (b.intent == "pull") {
            i.kind = IntentKind::Pull;
            i.amount = std::clamp(e.amount, 0.0, 1.0);
        } else if (b.intent == "overlay") {
            i.kind = IntentKind::Overlay;
        } else if (b.intent == "summon-menu-bar") {
            i.kind = IntentKind::SummonMenuBar;
        } else if (b.intent == "dismiss") {
            i.kind = IntentKind::Dismiss;
        } else if (b.intent == "summon-status") {
            i.kind = IntentKind::SummonStatus;
            i.mode = activeMode();
        } else if (b.intent == "item-context") {
            // Version 9: the host opens the aimed item's context (an app
            // slice's app-icon pie) or goes back. Keys have no position.
            i.kind = IntentKind::ItemContext;
            if (e.event == "key" || e.event == "key-release" || e.device == "controller") {
                i.x = i.y = -1;
            }
        } else if (b.intent == "scroll-list") {
            // The data is screen-natural (Up, a wheel turned up, toward the
            // top of the screen: negative); the host says which way the
            // list's older entries lie, and positive goes toward them.
            i.kind = IntentKind::ScrollList;
            i.text = b.unit;
            if (b.delta != 0) {
                i.amount = b.delta;
            } else if (e.event == "scroll" && e.pixels != 0) {
                // A device that reports pixels (a touchpad's two-finger
                // scroll) scrolls by them, whichever row it came in on: a
                // Wayland client cannot tell a touchpad from a mouse.
                i.text = "pixels";
                i.amount = -e.pixels;
            } else if (e.event == "scroll") {
                // One wheel notch is one row; fractions add up and a change
                // of direction starts over.
                i.text = "rows";
                double &acc = m_scrollRows[e.device];
                if ((acc > 0 && e.amount < 0) || (acc < 0 && e.amount > 0)) {
                    acc = 0;
                }
                acc += e.amount;
                const int whole = static_cast<int>(acc);
                acc -= whole;
                if (whole == 0) {
                    return out;
                }
                i.amount = -whole;
            } else {
                i.amount = e.amount; // "drag": pixels down the screen
            }
            if (pie.listOlderUp && i.text != "ends") {
                i.amount = -i.amount;
            }
        }
        out.push_back(i);
        return out; // The first matching binding wins.
    }
    return out; // Unbound input is ignored while a pie is open (rule 1.11).
}

} // namespace ticktock::input
