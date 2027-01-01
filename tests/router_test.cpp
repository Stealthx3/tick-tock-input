// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The release 1 desktop rows turn device input into the engine's intents, and
// the mode switches the moment the active input changes (rule 1.9).

#include "handheld.h"
#include "input.h"
#include "installedmatrix.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

using namespace ticktock::input;

namespace
{
Matrix read(const char *path)
{
    QFile f(QString::fromUtf8(path));
    if (!f.open(QIODevice::ReadOnly)) {
        qFatal("cannot open %s", path);
    }
    MatrixReadResult r = readMatrix(f.readAll().toStdString());
    if (!r.matrix) {
        qFatal("matrix refused: %s", r.errors.front().c_str());
    }
    return *r.matrix;
}

Matrix desktop()
{
    return read(MATRIX_FILE);
}

// Release 1's rows plus the release 2 draft of the controller row, loaded
// explicitly as a host trying controls with a gamepad would.
Matrix withControllerDraft()
{
    Matrix m = desktop();
    m.addRows(read(CONTROLLER_DRAFT_FILE));
    return m;
}

RawEvent ev(const char *device, const char *event, const char *control = "", double x = 0, double y = 0, double amount = 0)
{
    return {device, event, control, x, y, amount};
}

QString kinds(const std::vector<Intent> &intents)
{
    QStringList s;
    for (const Intent &i : intents) {
        static const char *names[] = {"SummonHome", "SummonContext", "Aim", "Press", "Release", "Step", "Select", "Back", "Zoom", "QuickSelect", "Turn", "Twist", "Jump", "SetMode", "AimAngle", "Pull", "Step2", "Overlay", "SummonMenuBar", "ItemContext", "ScrollList", "Dismiss", "SummonStatus", "StepStop", "Primary", "Secondary"};
        s << QString::fromLatin1(names[int(i.kind)]);
    }
    return s.join(QLatin1Char(','));
}
} // namespace

class RouterTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        for (const char *name : {"TICKTOCK_INPUT_MATRIX", "TICKTOCK_INPUT_DEVICE", "TICKTOCK_HANDHELD", "TICKTOCK_DMI_DIR"}) {
            qunsetenv(name);
        }
    }

    void desktopRowsRead()
    {
        const Matrix m = desktop();
        QCOMPARE(m.release, 1);
        QCOMPARE(m.rows.size(), 5u);
        QCOMPARE(int(m.row("mouse")->mode), int(PieMode::NodeChain));
        QCOMPARE(int(m.row("touchpad")->mode), int(PieMode::NodeChain));
        QCOMPARE(int(m.row("keyboard")->mode), int(PieMode::ChildRing));
        QCOMPARE(int(m.row("pen")->mode), int(PieMode::NodeChain));
        QCOMPARE(int(m.row("touch-screen")->mode), int(PieMode::NodeChain));
        QVERIFY(m.row("touch-screen")->modeIsGuess);
        QVERIFY(!m.row("controller")); // release 2 (plan section 2): a separate draft
        const Matrix draft = read(CONTROLLER_DRAFT_FILE);
        QCOMPARE(draft.release, 2);
        QCOMPARE(draft.rows.size(), 1u);
        QCOMPARE(int(draft.row("controller")->mode), int(PieMode::ChildRing));
        QCOMPARE(withControllerDraft().rows.size(), 6u);
    }

    void table_data()
    {
        QTest::addColumn<QString>("start");
        QTest::addColumn<bool>("open");
        QTest::addColumn<QString>("device");
        QTest::addColumn<QString>("event");
        QTest::addColumn<QString>("control");
        QTest::addColumn<QString>("expected");
        QTest::addColumn<QString>("activeAfter");
        // Summoning.
        QTest::newRow("Meta tap opens home in the active mode") << "mouse" << false << "keyboard" << "key-tap" << "Meta" << "SummonHome" << "mouse";
        QTest::newRow("right press opens context, held") << "mouse" << false << "mouse" << "press" << "right" << "SummonContext" << "mouse";
        QTest::newRow("two-finger tap opens context") << "mouse" << false << "touchpad" << "press" << "right" << "SetMode,SummonContext" << "touchpad";
        QTest::newRow("Menu key opens context in rings") << "mouse" << false << "keyboard" << "key" << "Menu" << "SetMode,SummonContext" << "keyboard";
        QTest::newRow("Shift+F10 opens context") << "keyboard" << false << "keyboard" << "key" << "Shift+F10" << "SummonContext" << "keyboard";
        QTest::newRow("pen barrel opens context") << "mouse" << false << "pen" << "press" << "barrel" << "SetMode,SummonContext" << "pen";
        QTest::newRow("touch press and hold opens context") << "mouse" << false << "touch-screen" << "hold" << "" << "SetMode,SummonContext" << "touch-screen";
        // Aim and select.
        QTest::newRow("mouse aims") << "mouse" << true << "mouse" << "move" << "" << "Aim" << "mouse";
        QTest::newRow("mouse click") << "mouse" << true << "mouse" << "release" << "left" << "Release" << "mouse";
        QTest::newRow("arrow steps and switches to rings") << "mouse" << true << "keyboard" << "key" << "Right" << "SetMode,Step" << "keyboard";
        QTest::newRow("moving the mouse switches back") << "keyboard" << true << "mouse" << "move" << "" << "SetMode,Aim" << "mouse";
        QTest::newRow("Enter pressed only holds (version 8)") << "mouse" << true << "keyboard" << "key" << "Return" << "" << "mouse";
        QTest::newRow("Enter let go with no press seen: nothing") << "mouse" << true << "keyboard" << "key-release" << "Return" << "" << "mouse";
        QTest::newRow("quick-select") << "mouse" << true << "keyboard" << "key" << "Ctrl+X" << "QuickSelect" << "mouse";
        QTest::newRow("pen tip lift") << "pen" << true << "pen" << "release" << "tip" << "Release" << "pen";
        QTest::newRow("touch drag aims") << "touch-screen" << true << "touch-screen" << "move" << "" << "Aim" << "touch-screen";
        // Back and out.
        QTest::newRow("Esc goes back, mouse stays active") << "mouse" << true << "keyboard" << "key" << "Esc" << "Back" << "mouse";
        QTest::newRow("right-click: the item's context") << "mouse" << true << "mouse" << "release" << "right" << "ItemContext" << "mouse";
        QTest::newRow("two-finger tap: the item's context") << "touchpad" << true << "touchpad" << "release" << "right" << "ItemContext" << "touchpad";
        QTest::newRow("barrel: the item's context") << "pen" << true << "pen" << "press" << "barrel" << "ItemContext" << "pen";
        QTest::newRow("touch hold lifted: the item's context") << "touch-screen" << true << "touch-screen" << "hold" << "" << "ItemContext" << "touch-screen";
        // Zoom.
        QTest::newRow("Ctrl+plus grows") << "mouse" << true << "keyboard" << "key" << "Ctrl+=" << "Zoom" << "mouse";
        // Held by the pie (rule 1.11).
        QTest::newRow("a stray key is ignored") << "mouse" << true << "keyboard" << "key" << "F5" << "" << "mouse";
        QTest::newRow("moving with no pie only tracks the input") << "keyboard" << false << "mouse" << "move" << "" << "SetMode" << "mouse";
    }

    void table()
    {
        QFETCH(QString, start);
        QFETCH(bool, open);
        QFETCH(QString, device);
        QFETCH(QString, event);
        QFETCH(QString, control);
        QFETCH(QString, expected);
        QFETCH(QString, activeAfter);
        InputRouter router(desktop(), start.toStdString());
        const auto out = router.handle(ev(qPrintable(device), qPrintable(event), qPrintable(control), 10, 20, 1), open);
        QCOMPARE(kinds(out), expected);
        QCOMPARE(QString::fromStdString(router.activeInput()), activeAfter);
    }

    void summonUsesTheActiveMode()
    {
        InputRouter router(desktop(), "keyboard");
        auto out = router.handle(ev("keyboard", "key-tap", "Meta"), false);
        QCOMPARE(int(out.at(0).mode), int(PieMode::ChildRing));
        router.handle(ev("mouse", "move"), false);
        out = router.handle(ev("keyboard", "key-tap", "Meta"), false);
        QCOMPARE(int(out.at(0).mode), int(PieMode::NodeChain));
    }

    void heldSummonReleaseBelongsToTheStroke()
    {
        InputRouter router(desktop());
        auto out = router.handle(ev("mouse", "press", "right", 5, 5), false);
        QCOMPARE(kinds(out), QStringLiteral("SummonContext"));
        QVERIFY(out.at(0).held);
        out = router.handle(ev("mouse", "release", "right", 50, 5), true);
        QCOMPARE(kinds(out), QStringLiteral("Release")); // not Back
        out = router.handle(ev("mouse", "release", "right", 50, 5), true);
        QCOMPARE(kinds(out), QStringLiteral("ItemContext")); // a later right-click: the aimed item's context, else Back (version 9)
    }

    void scrollZoomLeftoversStayWithTheirTarget()
    {
        // IN-8: half a notch zoomed on the clock is not the pie's.
        InputRouter r(desktop());
        const PieState clock{false, false, false, true};
        QVERIFY(r.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 0.6), clock).empty());
        QVERIFY(r.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 0.6), PieState{true}).empty());
        QCOMPARE(kinds(r.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 0.6), PieState{true})), QStringLiteral("Zoom"));
    }

    void lostReleasesAreForgotten()
    {
        // IN-3: a held summon whose release was lost is forgotten when the
        // same button is pressed again, or when the stroke is cancelled.
        InputRouter router(desktop());
        router.handle(ev("mouse", "press", "right", 5, 5), false);
        router.handle(ev("mouse", "press", "right", 5, 5), true); // its release never came
        QCOMPARE(kinds(router.handle(ev("mouse", "release", "right", 50, 5), true)), QStringLiteral("ItemContext"));

        router.handle(ev("mouse", "press", "right", 5, 5), false);
        router.cancelStroke("keyboard"); // another input's: kept
        QCOMPARE(kinds(router.handle(ev("mouse", "release", "right", 50, 5), true)), QStringLiteral("Release"));
        router.handle(ev("mouse", "press", "right", 5, 5), false);
        router.cancelStroke("mouse");
        QCOMPARE(kinds(router.handle(ev("mouse", "release", "right", 50, 5), true)), QStringLiteral("ItemContext"));

        // Enter pressed on a pie that then closed: its release chooses nothing.
        router.handle(ev("keyboard", "key", "Return"), true);
        QVERIFY(router.activateHeld());
        router.cancelStroke();
        QVERIFY(!router.activateHeld());
        QCOMPARE(kinds(router.handle(ev("keyboard", "key-release", "Return"), true)), QString());
    }

    void zoomTakesTheDirection()
    {
        InputRouter router(desktop());
        auto out = router.handle(ev("mouse", "scroll", "Ctrl", 0, 0, -2), true);
        QCOMPARE(out.at(0).delta, -2); // two notches in one report: two zoom notches
        out = router.handle(ev("touchpad", "pinch", "", 0, 0, 0.3), true);
        QCOMPARE(out.back().delta, 1);
    }

    // A high-resolution wheel or a touchpad scrolls in fractions of a notch:
    // they add up to whole zoom notches, not one notch per report.
    void scrollZoomCountsWholeNotches()
    {
        InputRouter router(desktop());
        int zoomed = 0;
        for (int k = 0; k < 8; ++k) { // a hi-res wheel: 8 reports of 1/8 notch
            const auto out = router.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 0.125), true);
            for (const Intent &i : out) {
                zoomed += i.delta;
            }
        }
        QCOMPARE(zoomed, 1);
        // Half a notch back, then back again: a change of direction starts over.
        QVERIFY(router.handle(ev("mouse", "scroll", "Ctrl", 0, 0, -0.5), true).empty());
        QVERIFY(router.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 0.5), true).empty());
        QCOMPARE(router.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 0.5), true).at(0).delta, 1);
        // The bare Timepiece counts the same way (format 5).
        const PieState clock{false, false, false, true};
        QVERIFY(router.handle(ev("mouse", "scroll", "Ctrl", 0, 0, -0.5), clock).empty());
        QCOMPARE(router.handle(ev("mouse", "scroll", "Ctrl", 0, 0, -0.5), clock).at(0).delta, -1);
        // A pinch already comes in notches (PieInputArea's 12%): one each.
        QCOMPARE(router.handle(ev("touchpad", "pinch", "", 0, 0, 1), true).at(0).delta, 1);
    }

    // README "Done when": every release 1 row summons, aims, selects and goes
    // back with no other device, read from the data so an edit that drops one
    // fails here. Home from a pointer alone is the Timepiece's (clicking or
    // tapping the clock, outside the router); the keyboard's is Meta.
    void everyRowCoversTheDoneCheck()
    {
        const Matrix m = desktop();
        const QStringList rows{QStringLiteral("mouse"), QStringLiteral("touchpad"), QStringLiteral("keyboard"), QStringLiteral("pen"), QStringLiteral("touch-screen")};
        QCOMPARE(int(m.rows.size()), int(rows.size()));
        for (const MatrixRow &row : m.rows) {
            QVERIFY2(rows.contains(QString::fromStdString(row.input)), row.input.c_str());
            auto has = [&](std::initializer_list<const char *> intents, std::initializer_list<When> whens) {
                for (const Binding &b : row.bindings) {
                    for (const char *i : intents) {
                        for (When w : whens) {
                            if (b.intent == i && b.when == w) {
                                return true;
                            }
                        }
                    }
                }
                return false;
            };
            const QByteArray name = QByteArray::fromStdString(row.input);
            QVERIFY2(has({"summon-context", "summon-home"}, {When::Closed, When::Any}), QByteArray(name + ": no summon").constData());
            QVERIFY2(has({"aim", "step"}, {When::Open}), QByteArray(name + ": no aim").constData());
            QVERIFY2(has({"release", "select"}, {When::Open}), QByteArray(name + ": no select").constData());
            QVERIFY2(has({"back", "item-context"}, {When::Open}), QByteArray(name + ": no back").constData()); // item-context is Back unless an item has a context (version 9)
        }
        // The same, through the router, one device at a time.
        struct Step {
            const char *input, *event, *control;
            bool open;
            const char *expected;
        };
        const Step steps[] = {
            {"mouse", "press", "right", false, "SummonContext"},     {"mouse", "move", "", true, "Aim"},
            {"mouse", "release", "left", true, "Release"},          {"mouse", "release", "right", true, "ItemContext"},
            {"touchpad", "press", "right", false, "SummonContext"}, {"touchpad", "move", "", true, "Aim"},
            {"touchpad", "release", "left", true, "Release"},       {"touchpad", "release", "right", true, "ItemContext"},
            {"keyboard", "key-tap", "Meta", false, "SummonHome"},   {"keyboard", "key", "Menu", false, "SummonContext"},
            {"keyboard", "key", "Right", true, "Step"},             {"keyboard", "key-release", "Return", true, "Select"},
            {"keyboard", "key", "Esc", true, "Back"},               {"pen", "press", "barrel", false, "SummonContext"},
            {"pen", "move", "", true, "Aim"},                       {"pen", "release", "tip", true, "Release"},
            {"pen", "press", "barrel", true, "ItemContext"},               {"touch-screen", "hold", "", false, "SummonContext"},
            {"touch-screen", "move", "", true, "Aim"},              {"touch-screen", "release", "", true, "Release"},
            {"touch-screen", "hold", "", true, "ItemContext"},
        };
        for (const Step &s : steps) {
            InputRouter router(desktop(), s.input); // already the active input: no mode change in the way
            if (std::string(s.event) == "key-release") {
                router.handle(ev(s.input, "key", s.control, 1, 1, 1), s.open); // pressed with the pie open (version 8)
            }
            const auto out = router.handle(ev(s.input, s.event, s.control, 1, 1, 1), s.open);
            QVERIFY2(!out.empty(), QByteArray(QByteArray(s.input) + " " + s.event + " " + s.control).constData());
            QCOMPARE(kinds({out.back()}), QString::fromLatin1(s.expected));
        }
    }

    // "Goes home" (plan 7.6): every row has Meta's tap, with a pie open or not.
    // Without a keyboard, home is the Timepiece's click or tap and a context
    // pie's hub, which tick-tock-timepiece and tick-tock-pie-engine test.
    void everyRowGoesHomeWithMeta()
    {
        // Meta opens home; tapped with a pie open it closes the pie whole
        // (version 11, the maintainer's decision of 7 December 2026, HS-18).
        for (const MatrixRow &row : desktop().rows) {
            for (bool open : {false, true}) {
                InputRouter router(desktop(), row.input);
                const auto out = router.handle(ev(row.input.c_str(), "key-tap", "Meta"), open);
                QVERIFY2(!out.empty(), row.input.c_str());
                QCOMPARE(kinds({out.back()}), open ? QStringLiteral("Dismiss") : QStringLiteral("SummonHome"));
            }
        }
    }

    // README "Done when": a change to the matrix is an edit to data, not code.
    void controlsTurn()
    {
        // While a control is open in the pie's place, the wheel, a two-finger
        // scroll or twist and the keys turn it (rule 2.9; plate p. 38).
        InputRouter r(desktop());
        auto one = [&](const RawEvent &e, bool control) {
            const std::vector<Intent> out = r.handle(e, true, control);
            Intent none{};
            none.kind = IntentKind::SetMode;
            return out.empty() ? none : out.back();
        };
        Intent i = one(ev("mouse", "scroll", "", 10, 10, 2), true);
        QCOMPARE(int(i.kind), int(IntentKind::Turn));
        QCOMPARE(i.amount, 2.0);
        QCOMPARE(int(one(ev("mouse", "scroll", "Ctrl", 10, 10, 1), true).kind), int(IntentKind::Zoom)); // Ctrl still zooms
        QVERIFY(r.handle(ev("mouse", "scroll", "", 10, 10, 1), true, false).empty()); // over a pie: held, nothing
        i = one(ev("touchpad", "rotate", "", 10, 10, -15), true);
        QCOMPARE(int(i.kind), int(IntentKind::Twist));
        QCOMPARE(i.amount, -15.0);
        QCOMPARE(int(one(ev("touchpad", "scroll", "", 10, 10, 0.5), true).kind), int(IntentKind::Turn));
        // LW-46: Ctrl and a pointer the compositor calls a touchpad zoom, as the wheel.
        QCOMPARE(int(one(ev("touchpad", "scroll", "Ctrl", 10, 10, 1), true).kind), int(IntentKind::Zoom));
        QCOMPARE(int(one(ev("touchpad", "scroll", "Ctrl", 10, 10, 1), false).kind), int(IntentKind::Zoom));
        {
            InputRouter clock(desktop());
            const auto out = clock.handle(ev("touchpad", "scroll", "Ctrl", 10, 10, 1), PieState{false, false, false, true});
            QCOMPARE(kinds(out), QStringLiteral("Zoom"));
        }
        QCOMPARE(int(one(ev("touch-screen", "rotate", "", 10, 10, 30), true).kind), int(IntentKind::Twist));
        i = one(ev("keyboard", "key", "Up"), true);
        QCOMPARE(int(i.kind), int(IntentKind::Step));
        QCOMPARE(i.delta, 1);
        QCOMPARE(one(ev("keyboard", "key", "Up"), false).delta, -1); // on a pie, Up steps counterclockwise
        QCOMPARE(one(ev("keyboard", "key", "Down"), true).delta, -1);
        QCOMPARE(int(one(ev("keyboard", "key", "Right"), true).kind), int(IntentKind::Step2)); // version 3
        i = one(ev("keyboard", "key", "PgDown"), true);
        QCOMPARE(int(i.kind), int(IntentKind::Jump));
        QCOMPARE(i.delta, -1);
        QCOMPARE(int(one(ev("keyboard", "key", "Esc"), true).kind), int(IntentKind::Back));
        QVERIFY(r.handle(ev("keyboard", "key", "PgUp"), true, false).empty() || r.handle(ev("keyboard", "key", "PgUp"), true, false).back().kind != IntentKind::Jump);
    }

    // Version 3 (proposed by tick-tock-controls): a stick's direction, an
    // analog trigger and a control's second axis, all while a control is open.
    void controlsVersion3()
    {
        InputRouter r(withControllerDraft());
        // Left and Right step the second axis of an open control, the ring of a pie.
        auto out = r.handle(ev("keyboard", "key", "Right"), true, true);
        QCOMPARE(kinds(out), QStringLiteral("SetMode,Step2"));
        QCOMPARE(out.back().delta, 1);
        out = r.handle(ev("keyboard", "key", "Left"), true, true);
        QCOMPARE(kinds(out), QStringLiteral("Step2"));
        QCOMPARE(out.back().delta, -1);
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Left"), true, false)), QStringLiteral("Step"));

        // The left stick: clockwise from 12, tilt 0 to 1; the controller's
        // first use switches to child rings (rule 1.9).
        out = r.handle(ev("controller", "stick", "left", 1, 0), true, true);
        QCOMPARE(kinds(out), QStringLiteral("SetMode,AimAngle"));
        QCOMPARE(int(out.front().mode), int(PieMode::ChildRing));
        QCOMPARE(out.back().angle, 90.0);
        QCOMPARE(out.back().amount, 1.0);
        out = r.handle(ev("controller", "stick", "left", 0, -0.5), true, true);
        QCOMPARE(out.back().angle, 0.0);
        QCOMPARE(out.back().amount, 0.5);
        out = r.handle(ev("controller", "stick", "left", 0, 0.25), true, true);
        QCOMPARE(out.back().angle, 180.0);
        out = r.handle(ev("controller", "stick", "left", -1, -1), true, true);
        QCOMPARE(out.back().angle, 315.0);
        QCOMPARE(out.back().amount, 1.0); // a square stick's corner is still full tilt
        out = r.handle(ev("controller", "stick", "left", 0, 0), true, true);
        QCOMPARE(kinds(out), QStringLiteral("AimAngle")); // back to center: tilt 0
        QCOMPARE(out.back().amount, 0.0);
        QVERIFY(r.handle(ev("controller", "stick", "left", 1, 0), true, false).empty()); // on a pie: release 2
        QVERIFY(r.handle(ev("controller", "stick", "right", 1, 0), true, true).empty());

        // The right trigger pulls.
        out = r.handle(ev("controller", "trigger", "right", 0, 0, 0.7), true, true);
        QCOMPARE(kinds(out), QStringLiteral("Pull"));
        QCOMPARE(out.back().amount, 0.7);
        QCOMPARE(r.handle(ev("controller", "trigger", "right", 0, 0, 1.5), true, true).back().amount, 1.0);
        QCOMPARE(r.handle(ev("controller", "trigger", "right", 0, 0, 0), true, true).back().amount, 0.0); // let go
        QCOMPARE(kinds(r.handle(ev("controller", "trigger", "left", 0, 0, 1), true, true)), QStringLiteral("Zoom")); // shrinks, as Ctrl and the wheel still zoom over a control (version 4)

        // The D-pad: up and down step, left and right the second axis; B back.
        QCOMPARE(r.handle(ev("controller", "press", "DpadUp"), true, true).back().delta, 1);
        QCOMPARE(int(r.handle(ev("controller", "press", "DpadLeft"), true, true).back().kind), int(IntentKind::Step2));
        QCOMPARE(kinds(r.handle(ev("controller", "press", "B"), true, true)), QStringLiteral("Back"));
        // On a pie: the D-pad steps around the ring, A selects, B goes back.
        QCOMPARE(kinds(r.handle(ev("controller", "press", "DpadLeft"), true, false)), QStringLiteral("Step"));
        QCOMPARE(r.handle(ev("controller", "press", "DpadUp"), true, false).back().delta, -1);
        QVERIFY(r.handle(ev("controller", "press", "A"), true, false).empty()); // A chooses as it is let go
        QCOMPARE(kinds(r.handle(ev("controller", "release", "A"), true, false)), QStringLiteral("Select"));
        QVERIFY(r.handle(ev("controller", "press", "A"), false, false).empty()); // summons are release 2
    }

    // Rule 5.7: a four-finger pinch out opens the widget overlay, pie or not.
    void overlayIsGlobal()
    {
        InputRouter r(desktop());
        QCOMPARE(kinds(r.handle(ev("touchpad", "gesture", "pinch-out-4"), false)), QStringLiteral("Overlay"));
        QCOMPARE(kinds(r.handle(ev("touchpad", "gesture", "pinch-out-4"), true)), QStringLiteral("Overlay"));
        QCOMPARE(r.activeInput(), std::string("mouse")); // like Esc, it switches no mode
        QVERIFY(r.handle(ev("touchpad", "gesture", "pinch-in-4"), false).empty());
    }

    // Version 6, rule 2.36: Alt tapped alone with no pie open opens the menu
    // bar's pie at the pointer; it switches no mode. With a pie open it is held
    // (Alt combinations are the pie's quick-selects).
    void altTapOpensTheMenuBar()
    {
        InputRouter r(desktop());
        auto out = r.handle(ev("keyboard", "key-tap", "Alt", 300, 200), false);
        QCOMPARE(kinds(out), QStringLiteral("SummonMenuBar"));
        QCOMPARE(out.back().x, 300.0);
        QCOMPARE(out.back().y, 200.0);
        QCOMPARE(r.activeInput(), std::string("mouse"));
        QVERIFY(r.handle(ev("keyboard", "key-tap", "Alt"), true).empty());
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Alt+F"), true)), QStringLiteral("QuickSelect"));
        // A version 5 reader would refuse the new intent; this one reads it.
        QVERIFY(readMatrix(R"({"format":"org.ticktock.input-matrix","version":6,"rows":[{"input":"keyboard","mode":"child-ring",
            "bindings":[{"event":"key-tap","control":"Alt","when":"closed","intent":"summon-menu-bar"}]}]})").matrix);
    }

    // Version 12, TP-15 (the maintainer's decision of 8 December 2026): Meta+Alt+T
    // with no pie open opens the Timepiece's status pie; it switches no mode.
    // With a pie open it is the pie's Meta quick-select, as before.
    void metaAltTOpensTheStatusPie()
    {
        InputRouter r(desktop());
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Meta+Alt+T", 300, 200), false)), QStringLiteral("SummonStatus"));
        QCOMPARE(r.activeInput(), std::string("mouse"));
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Meta+Alt+T"), true)), QStringLiteral("QuickSelect"));
        // Not the screen reader's Meta+Alt+S.
        QVERIFY(kinds(r.handle(ev("keyboard", "key", "Meta+Alt+S"), false)).isEmpty());
    }

    // Version 13: Tab and Shift+Tab go to an open control's next and previous
    // stop (the music control's player pills). With a pie and no control, the
    // pie holds them and does nothing, as before; with no pie they go on.
    void tabStepsAControlsStops()
    {
        InputRouter r(desktop(), "keyboard");
        auto out = r.handle(ev("keyboard", "key", "Tab"), true, true);
        QCOMPARE(kinds(out), QStringLiteral("StepStop"));
        QCOMPARE(out.back().delta, 1);
        out = r.handle(ev("keyboard", "key", "Shift+Tab"), true, true);
        QCOMPARE(kinds(out), QStringLiteral("StepStop"));
        QCOMPARE(out.back().delta, -1);
        // The other control keys stay as they are.
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Up"), true, true)), QStringLiteral("Step"));
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Right"), true, true)), QStringLiteral("Step2"));
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Esc"), true, true)), QStringLiteral("Back"));
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Ctrl+Tab"), true, true)), QStringLiteral("QuickSelect"));
        // Enter chooses the stop Tab went to, as it is let go.
        r.handle(ev("keyboard", "key", "Return"), true, true);
        QCOMPARE(kinds(r.handle(ev("keyboard", "key-release", "Return"), true, true)), QStringLiteral("Select"));
        for (const char *key : {"Tab", "Shift+Tab"}) {
            QVERIFY(r.handle(ev("keyboard", "key", key), true, false).empty());
            QVERIFY(r.matched()); // held by the pie
            QVERIFY(r.handle(ev("keyboard", "key", key), false).empty());
            QVERIFY(!r.matched()); // no pie: the app's
        }
    }

    // Version 14: Space runs an open control's own main action (the music
    // control's play or pause), and is not Enter's select. With a pie and no
    // control the pie holds it and does nothing, as before; with no pie it
    // goes on.
    void spaceRunsAControlsMainAction()
    {
        InputRouter r(desktop(), "keyboard");
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Space"), true, true)), QStringLiteral("Primary"));
        QVERIFY(r.handle(ev("keyboard", "key-release", "Space"), true, true).empty()); // once per press
        QVERIFY(r.handle(ev("keyboard", "key", "Space"), true, false).empty());
        QVERIFY(r.matched());
        QVERIFY(r.handle(ev("keyboard", "key", "Space"), false).empty());
        QVERIFY(!r.matched());
    }

    // Version 15: Ctrl+Enter, on the main block or the keypad, runs an open
    // control's second action. It never counts as Enter too, whichever key is
    // let go first. With a pie and no control it stays a quick-select.
    void ctrlEnterRunsAControlsSecondAction()
    {
        for (const char *enter : {"Return", "Enter"}) {
            const std::string ctrl = std::string("Ctrl+") + enter;
            InputRouter r(desktop(), "keyboard");
            QCOMPARE(kinds(r.handle(ev("keyboard", "key", ctrl.c_str()), true, true)), QStringLiteral("Secondary"));
            QVERIFY(r.handle(ev("keyboard", "key-release", ctrl.c_str()), true, true).empty());
            // Ctrl let go first: the release reads as a plain Enter.
            QCOMPARE(kinds(r.handle(ev("keyboard", "key", ctrl.c_str()), true, true)), QStringLiteral("Secondary"));
            QVERIFY(r.handle(ev("keyboard", "key-release", enter), true, true).empty());
            // Enter alone still chooses.
            QVERIFY(r.handle(ev("keyboard", "key", enter), true, true).empty());
            QCOMPARE(kinds(r.handle(ev("keyboard", "key-release", enter), true, true)), QStringLiteral("Select"));
            const auto out = r.handle(ev("keyboard", "key", ctrl.c_str()), true, false);
            QCOMPARE(kinds(out), QStringLiteral("QuickSelect"));
            QCOMPARE(out.back().text, ctrl);
            QVERIFY(r.handle(ev("keyboard", "key", ctrl.c_str()), false).empty());
            QVERIFY(!r.matched());
        }
    }

    // Version 7: over a list with no pie open, each input's scroll gesture
    // scrolls it (the maintainer's decision of 1 December 2026). The data is
    // screen-natural; the host's listOlderUp makes positive mean older.
    void listScroll()
    {
        InputRouter r(desktop());
        PieState list;
        list.overList = true;
        auto one = [&](const RawEvent &e, const PieState &s) {
            const auto out = r.handle(e, s);
            return out.size() == 1 && out.front().kind == IntentKind::ScrollList
                ? QStringLiteral("%1 %2").arg(QString::fromStdString(out.front().text)).arg(out.front().amount)
                : QStringLiteral("none");
        };
        // Older entries toward the bottom (recall on the top edge).
        QCOMPARE(one(ev("keyboard", "key", "Down"), list), QStringLiteral("rows 1"));
        QCOMPARE(one(ev("keyboard", "key", "Up"), list), QStringLiteral("rows -1"));
        QCOMPARE(one(ev("keyboard", "key", "PgDown"), list), QStringLiteral("pages 1"));
        QCOMPARE(one(ev("keyboard", "key", "Home"), list), QStringLiteral("ends -1"));
        QCOMPARE(one(ev("keyboard", "key", "End"), list), QStringLiteral("ends 1"));
        QCOMPARE(one(ev("mouse", "scroll", "", 0, 0, 1), list), QStringLiteral("rows -1")); // wheel up: toward the top
        QCOMPARE(one(ev("mouse", "scroll", "", 0, 0, 0.5), list), QStringLiteral("none")); // half a notch waits
        QCOMPARE(one(ev("mouse", "scroll", "", 0, 0, -0.5), list), QStringLiteral("none")); // turning back starts over
        QCOMPARE(one(ev("mouse", "scroll", "", 0, 0, -1), list), QStringLiteral("rows 1"));
        RawEvent fingers = ev("touchpad", "scroll", "", 0, 0, 0.2);
        fingers.pixels = 30; // two fingers moving the content down: toward the top
        QCOMPARE(one(fingers, list), QStringLiteral("pixels -30"));
        fingers.device = "mouse"; // a touchpad Qt reports as a mouse scrolls by its pixels too
        QCOMPARE(one(fingers, list), QStringLiteral("pixels -30"));
        // Older entries toward the top (recall on the bottom edge): every
        // sign flips but the ends', so wheel up and Up go to older entries.
        list.listOlderUp = true;
        QCOMPARE(one(ev("keyboard", "key", "Up"), list), QStringLiteral("rows 1"));
        QCOMPARE(one(ev("keyboard", "key", "PgUp"), list), QStringLiteral("pages 1"));
        QCOMPARE(one(ev("mouse", "scroll", "", 0, 0, 1), list), QStringLiteral("rows 1"));
        QCOMPARE(one(fingers, list), QStringLiteral("pixels 30"));
        QCOMPARE(one(ev("keyboard", "key", "Home"), list), QStringLiteral("ends -1"));
        // Ctrl and the wheel, keys with no list binding, and a pie open: none.
        QCOMPARE(kinds(r.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 1), list)), QStringLiteral("Zoom")); // zooms the list
        QVERIFY(r.handle(ev("keyboard", "key", "Esc"), list).empty());
        PieState open = list;
        open.open = true;
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Down"), open)), QStringLiteral("SetMode,Step"));
        QVERIFY(r.handle(ev("keyboard", "key", "Down"), PieState{}).empty()); // not over a list
        QCOMPARE(r.activeInput(), std::string("keyboard"));
        // A unit is required.
        QVERIFY(!readMatrix(R"({"format":"org.ticktock.input-matrix","version":7,"rows":[{"input":"keyboard","mode":"child-ring",
            "bindings":[{"event":"key","control":"Down","when":"list","intent":"scroll-list","delta":1}]}]})").matrix);
    }

    // Version 8, the maintainer's pie navigation rule: activate, or hold the
    // activate key, move and let go. Enter (and the draft's A) choose as they
    // are let go, and only if pressed with the pie open.
    void activateOnRelease()
    {
        InputRouter r(desktop(), "keyboard");
        // A tap: press, then let go.
        QVERIFY(r.handle(ev("keyboard", "key", "Return"), true).empty());
        QCOMPARE(kinds(r.handle(ev("keyboard", "key-release", "Return"), true)), QStringLiteral("Select"));
        // Hold Enter, step with the arrows, let go: it chooses where it is.
        QVERIFY(r.handle(ev("keyboard", "key", "Return"), true).empty());
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Right"), true)), QStringLiteral("Step"));
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Right"), true)), QStringLiteral("Step"));
        QCOMPARE(kinds(r.handle(ev("keyboard", "key-release", "Return"), true)), QStringLiteral("Select"));
        // Enter already down when the pie opened (an app's Enter): its
        // release chooses nothing.
        QVERIFY(r.handle(ev("keyboard", "key", "Return"), false).empty());
        QVERIFY(r.handle(ev("keyboard", "key-release", "Return"), true).empty());
        // The draft controller's A, the same.
        InputRouter pad(withControllerDraft(), "controller");
        QVERIFY(pad.handle(ev("controller", "press", "A"), true).empty());
        QCOMPARE(kinds(pad.handle(ev("controller", "press", "DpadRight"), true)), QStringLiteral("Step"));
        QCOMPARE(kinds(pad.handle(ev("controller", "release", "A"), true)), QStringLiteral("Select"));
        QVERIFY(pad.handle(ev("controller", "press", "A"), false).empty());
        QVERIFY(pad.handle(ev("controller", "release", "A"), true).empty());
        // A release with no binding to choose with stays as it was: the
        // mouse's release still reaches the engine's stroke.
        QCOMPARE(kinds(r.handle(ev("mouse", "release", "left"), true)), QStringLiteral("Release"));
    }

    // Version 9 (the maintainer's decision of 2 December 2026): on an open
    // pie the context trigger asks for the aimed item's context; Esc and B
    // stay Back. Keys carry no position.
    void itemContext()
    {
        InputRouter r(desktop(), "keyboard");
        auto out = r.handle(ev("keyboard", "key", "Menu"), true);
        QCOMPARE(kinds(out), QStringLiteral("ItemContext"));
        QCOMPARE(out.back().x, -1.0);
        QCOMPARE(out.back().y, -1.0);
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Shift+F10"), true)), QStringLiteral("ItemContext"));
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Esc"), true)), QStringLiteral("Back"));
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Menu"), false)), QStringLiteral("SummonContext")); // no pie: summons as before
        out = r.handle(ev("mouse", "release", "right", 120, 80), true);
        QCOMPARE(kinds({out.back()}), QStringLiteral("ItemContext"));
        QCOMPARE(out.back().x, 120.0);
        InputRouter pad(withControllerDraft(), "controller");
        QCOMPARE(kinds(pad.handle(ev("controller", "hold", "Menu"), true)), QStringLiteral("ItemContext"));
        QCOMPARE(kinds(pad.handle(ev("controller", "press", "B"), true)), QStringLiteral("Back"));
    }

    // The maintainer's decision of 13 December 2026: right-click (and the
    // touchpad's two-finger tap) on an open control, such as the A-Z reel,
    // goes back; on an open pie with no control it still gives the aimed
    // item's context. The Menu key, Shift+F10, the barrel and a touch hold
    // keep the item's context on a control too.
    void rightClickOnAControlGoesBack()
    {
        InputRouter r(desktop(), "mouse");
        r.handle(ev("mouse", "press", "right", 120, 80), true, true);
        auto out = r.handle(ev("mouse", "release", "right", 120, 80), true, true);
        QCOMPARE(kinds({out.back()}), QStringLiteral("Back"));
        QVERIFY(!kinds(out).contains(QStringLiteral("ItemContext")));
        r.handle(ev("touchpad", "press", "right", 120, 80), true, true);
        out = r.handle(ev("touchpad", "release", "right", 120, 80), true, true);
        QCOMPARE(kinds({out.back()}), QStringLiteral("Back"));
        // No control open: the item's context, as before.
        r.handle(ev("mouse", "press", "right", 120, 80), true, false);
        out = r.handle(ev("mouse", "release", "right", 120, 80), true, false);
        QCOMPARE(kinds({out.back()}), QStringLiteral("ItemContext"));
        // Keyboard, pen and touch still reach the marked item's context on a control.
        QCOMPARE(kinds({r.handle(ev("keyboard", "key", "Menu"), true, true).back()}), QStringLiteral("ItemContext"));
        QCOMPARE(kinds({r.handle(ev("keyboard", "key", "Shift+F10"), true, true).back()}), QStringLiteral("ItemContext"));
        QCOMPARE(kinds({r.handle(ev("pen", "press", "barrel", 120, 80), true, true).back()}), QStringLiteral("ItemContext"));
        QCOMPARE(kinds({r.handle(ev("touch-screen", "hold", "", 120, 80), true, true).back()}), QStringLiteral("ItemContext"));
    }

    // The settings' zoom switches (ticktockrc [Input], check 6.4).
    void zoomSwitches()
    {
        InputRouter r(desktop(), "keyboard");
        r.setZoomInputs({false, true, false, true});
        QVERIFY(!kinds(r.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 1), true)).contains(QStringLiteral("Zoom")));
        QVERIFY(r.handle(ev("keyboard", "key", "Ctrl+="), true).empty()); // not a quick-select either
        QCOMPARE(kinds(r.handle(ev("touchpad", "pinch", "", 0, 0, 1), true)).section(u',', -1), QStringLiteral("Zoom"));
        r.setZoomInputs({true, false, true, true});
        QVERIFY(!kinds(r.handle(ev("touchpad", "pinch", "", 0, 0, 1), true)).contains(QStringLiteral("Zoom")));
        QCOMPARE(kinds(r.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 1), true)).section(u',', -1), QStringLiteral("Zoom"));
    }

    // Version 2 documents are still read; a newer version is refused.
    void versions()
    {
        const char *v2 = R"({"format":"org.ticktock.input-matrix","version":2,"rows":[{"input":"keyboard","mode":"child-ring",
            "bindings":[{"event":"key","control":"Right","when":"control","intent":"step","delta":1}]}]})";
        const MatrixReadResult r2 = readMatrix(v2);
        QVERIFY(r2.matrix);
        InputRouter router(*r2.matrix, "keyboard");
        QCOMPARE(kinds(router.handle(ev("keyboard", "key", "Right"), true, true)), QStringLiteral("Step"));
        QVERIFY(!readMatrix(R"({"format":"org.ticktock.input-matrix","version":17,"rows":[{"input":"mouse","mode":"node-chain"}]})").matrix);
        // Versions 3 and 4 documents are still read.
        QVERIFY(readMatrix(R"({"format":"org.ticktock.input-matrix","version":3,"rows":[{"input":"mouse","mode":"node-chain"}]})").matrix);
        QVERIFY(readMatrix(R"({"format":"org.ticktock.input-matrix","version":4,"rows":[{"input":"mouse","mode":"node-chain"}]})").matrix);
    }

    // IN-16: a document may use only what its own version has, since a
    // reader of that version would refuse the rest.
    void versionsHoldTheirOwnFeatures()
    {
        const auto doc = [](int version, const char *binding) {
            return readMatrix(QStringLiteral(R"({"format":"org.ticktock.input-matrix","version":%1,"rows":[{"input":"keyboard","mode":"child-ring","bindings":[%2]}]})")
                                  .arg(version)
                                  .arg(QString::fromLatin1(binding))
                                  .toStdString());
        };
        const char *list = R"({"event":"key","control":"Down","when":"list","intent":"scroll-list","unit":"rows"})";
        QVERIFY(!doc(6, list).matrix);
        QVERIFY(QString::fromStdString(doc(6, list).errors.front()).contains(QStringLiteral("version 7")));
        QVERIFY(doc(7, list).matrix);
        const char *context = R"({"event":"key","control":"Menu","when":"open","intent":"item-context"})";
        QVERIFY(!doc(8, context).matrix);
        QVERIFY(doc(9, context).matrix);
        const char *listZoom = R"({"event":"key","control":"Ctrl++","when":"list","intent":"zoom","delta":1})";
        QVERIFY(!doc(9, listZoom).matrix);
        QVERIFY(doc(10, listZoom).matrix);
        const char *dismiss = R"({"event":"key-tap","control":"Meta","when":"open","intent":"dismiss"})";
        QVERIFY(!doc(10, dismiss).matrix);
        QVERIFY(doc(11, dismiss).matrix);
        const char *status = R"({"event":"key","control":"Meta+Alt+T","when":"closed","intent":"summon-status"})";
        QVERIFY(!doc(11, status).matrix);
        QVERIFY(doc(12, status).matrix);
        const char *stop = R"({"event":"key","control":"Tab","when":"control","intent":"step-stop","delta":1})";
        QVERIFY(!doc(12, stop).matrix);
        QVERIFY(doc(13, stop).matrix);
        const char *primary = R"({"event":"key","control":"Space","when":"control","intent":"primary"})";
        QVERIFY(!doc(13, primary).matrix);
        QVERIFY(doc(14, primary).matrix);
        const char *secondary = R"({"event":"key","control":"Ctrl+Return","when":"control","intent":"secondary"})";
        QVERIFY(!doc(14, secondary).matrix);
        QVERIFY(doc(15, secondary).matrix);
        QVERIFY(!doc(7, R"({"event":"key-release","control":"Return","when":"open","intent":"select"})").matrix);
        QVERIFY(!readMatrix(R"({"format":"org.ticktock.input-matrix","version":3,"rows":[{"input":"touch-screen","mode":"node-chain","hold":{"ms":500,"tolerance":12}}]})").matrix);
    }

    // Version 4: press and hold timing per row, for hosts to read.
    void holdTiming()
    {
        const Matrix m = desktop();
        const HoldTiming *touch = m.holdTiming("touch-screen");
        QVERIFY(touch);
        QCOMPARE(touch->ms, 500);
        QCOMPARE(touch->tolerance, 12.0);
        QVERIFY(touch->isGuess); // the documents give no value
        QVERIFY(!m.holdTiming("mouse")); // no press and hold
        QVERIFY(!m.holdTiming("nothing"));
        const HoldTiming *controller = read(CONTROLLER_DRAFT_FILE).holdTiming("controller");
        QVERIFY(controller);
        QCOMPARE(controller->ms, 2000); // the matrix: hold Guide or Menu for 2 s
        QVERIFY(!controller->isGuess);
        const auto bad = readMatrix(R"({"format":"org.ticktock.input-matrix","version":4,"rows":[{"input":"pen","mode":"node-chain","hold":{"ms":0}}]})");
        QVERIFY(!bad.matrix);
        QVERIFY(QString::fromStdString(bad.errors.front()).contains(QStringLiteral("hold")));
    }

    // Release 2 draft: on an open pie the right trigger pulls an aimed pull
    // slice and otherwise zooms, a notch per press (rule 1.15).
    void triggerPullsOrZooms()
    {
        InputRouter r(withControllerDraft());
        PieState pullSlice{true, false, true};
        PieState pie{true, false, false};
        auto out = r.handle(ev("controller", "trigger", "right", 0, 0, 0.3), pullSlice);
        QCOMPARE(kinds(out), QStringLiteral("SetMode,Pull"));
        QCOMPARE(out.back().amount, 0.3);
        QCOMPARE(kinds(r.handle(ev("controller", "trigger", "right", 0, 0, 1), pullSlice)), QStringLiteral("Pull"));
        QCOMPARE(r.handle(ev("controller", "trigger", "right", 0, 0, 0), pullSlice).back().amount, 0.0);
        // No pull slice aimed: zoom once as the trigger passes half its travel.
        QVERIFY(r.handle(ev("controller", "trigger", "right", 0, 0, 0.3), pie).empty());
        out = r.handle(ev("controller", "trigger", "right", 0, 0, 0.6), pie);
        QCOMPARE(kinds(out), QStringLiteral("Zoom"));
        QCOMPARE(out.back().delta, 1);
        QVERIFY(r.handle(ev("controller", "trigger", "right", 0, 0, 0.9), pie).empty()); // still held
        QVERIFY(r.handle(ev("controller", "trigger", "right", 0, 0, 0), pie).empty());
        QCOMPARE(kinds(r.handle(ev("controller", "trigger", "right", 0, 0, 0.7), pie)), QStringLiteral("Zoom")); // pressed again
        // The left trigger shrinks, even over a pull slice.
        out = r.handle(ev("controller", "trigger", "left", 0, 0, 1), pullSlice);
        QCOMPARE(kinds(out), QStringLiteral("Zoom"));
        QCOMPARE(out.back().delta, -1);
        // An open control still takes the right trigger as pull.
        QCOMPARE(kinds(r.handle(ev("controller", "trigger", "right", 0, 0, 0.4), PieState{true, true, false})), QStringLiteral("Pull"));
        // No pie: nothing.
        QVERIFY(r.handle(ev("controller", "trigger", "right", 0, 0, 1), PieState{}).empty());
    }

    void changingTheMatrixIsADataEdit()
    {
        QFile f(QStringLiteral(MATRIX_FILE));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray data = f.readAll();
        // Swap the keyboard row to node chains and Right to counterclockwise.
        data.replace(R"("input": "keyboard",
      "mode": "child-ring")",
                     R"("input": "keyboard",
      "mode": "node-chain")");
        data.replace(R"("control": "Right", "when": "open", "intent": "step", "delta": 1)", R"("control": "Right", "when": "open", "intent": "step", "delta": -1)");
        const MatrixReadResult r = readMatrix(data.toStdString());
        QVERIFY(r.matrix);
        InputRouter router(*r.matrix, "mouse");
        const auto out = router.handle(ev("keyboard", "key", "Right"), true);
        QCOMPARE(kinds(out), QStringLiteral("SetMode,Step"));
        QCOMPARE(int(out.at(0).mode), int(PieMode::NodeChain));
        QCOMPARE(out.at(1).delta, -1);
    }

    // Version 5: the bare Timepiece zooms with no pie open (the maintainer's
    // decision of 1 December 2026), and nowhere else with no pie open.
    void timepieceZoom()
    {
        InputRouter r(desktop());
        const PieState clock{false, false, false, true};
        const PieState elsewhere{false, false, false, false};
        const PieState pieOverClock{true, false, false, true};

        auto out = r.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 1), clock);
        QCOMPARE(kinds(out), QStringLiteral("Zoom"));
        QCOMPARE(out.at(0).delta, 1);
        out = r.handle(ev("mouse", "scroll", "Ctrl", 0, 0, -1), clock);
        QCOMPARE(out.at(0).delta, -1);
        QCOMPARE(kinds(r.handle(ev("touchpad", "pinch", "", 0, 0, -1), clock)), QStringLiteral("Zoom"));
        QCOMPARE(kinds(r.handle(ev("touch-screen", "pinch", "", 0, 0, 1), clock)), QStringLiteral("Zoom"));
        out = r.handle(ev("keyboard", "key", "Ctrl++"), clock);
        QCOMPARE(kinds(out), QStringLiteral("Zoom"));
        QCOMPARE(out.at(0).delta, 1);
        QCOMPARE(r.handle(ev("keyboard", "key", "Ctrl+="), clock).at(0).delta, 1);
        QCOMPARE(r.handle(ev("keyboard", "key", "Ctrl+-"), clock).at(0).delta, -1);
        QCOMPARE(r.activeInput(), std::string("mouse")); // zoom switches no mode, as on a pie

        // Over any other surface, with no pie open, the input stays its own.
        QVERIFY(r.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 1), elsewhere).empty());
        QVERIFY(r.handle(ev("touchpad", "pinch", "", 0, 0, 1), elsewhere).empty());
        QVERIFY(r.handle(ev("keyboard", "key", "Ctrl++"), elsewhere).empty());
        QVERIFY(r.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 1), false).empty()); // the old overload: not on the clock

        // A plain wheel on the clock is not zoom; a pen has no zoom (rule 1.15).
        QVERIFY(r.handle(ev("mouse", "scroll", "", 0, 0, 1), clock).empty());
        QVERIFY(r.handle(ev("pen", "pinch", "", 0, 0, 1), clock).empty());

        // With a pie open, the pie zooms: the open rows win, once.
        QCOMPARE(kinds(r.handle(ev("mouse", "scroll", "Ctrl", 0, 0, 1), pieOverClock)), QStringLiteral("Zoom"));
        QCOMPARE(kinds(r.handle(ev("keyboard", "key", "Ctrl+-"), pieOverClock)), QStringLiteral("Zoom"));

        // An older reader refuses the new value; this one reads it.
        const char *doc = R"({"format":"org.ticktock.input-matrix","version":5,"rows":[{"input":"mouse","mode":"node-chain",
            "bindings":[{"event":"scroll","control":"Ctrl","when":"timepiece","intent":"zoom"}]}]})";
        QVERIFY(readMatrix(doc).matrix);
    }

    // Version 16: the gesture vocabulary's values, in the matrix file and
    // nowhere else. The table there has one row per entry here.
    void sharedValues()
    {
        const GestureValues v = desktop().values;
        QCOMPARE(v.pressHoldMs, 500);
        QCOMPARE(v.pressHoldDistance, 12.0);
        QCOMPARE(v.timepieceMoveHoldMs, 600);
        QCOMPARE(v.listHoldMs, 500);
        QCOMPARE(v.overlayHoldMs, 500);
        QCOMPARE(v.controllerHoldMs, 2000);
        QCOMPARE(v.overlaySpreadHoldMs, 2000);
        QCOMPARE(v.flickSpeed, 600.0);
        QCOMPARE(v.pinchNotch, 0.12);
        QCOMPARE(v.twistLock, 8.0);
        QCOMPARE(v.zoomLock, 0.06);
        QCOMPARE(v.stickCenter, 0.15);
        QCOMPARE(v.triggerPress, 0.5);
        // Exactly those the vocabulary marks *guess*.
        QCOMPARE(v.guesses, (std::set<std::string>{"press-hold", "list-hold", "overlay-hold", "flick", "twist-or-zoom", "stick-center", "trigger-press"}));
        QVERIFY(v.isGuess("press-hold"));
        QVERIFY(!v.isGuess("timepiece-move-hold"));
    }

    // With no matrix a program gets the very same values.
    void theDefaultsAreTheFilesValues()
    {
        const GestureValues file = desktop().values;
        const GestureValues built;
        QCOMPARE(built.pressHoldMs, file.pressHoldMs);
        QCOMPARE(built.pressHoldDistance, file.pressHoldDistance);
        QCOMPARE(built.timepieceMoveHoldMs, file.timepieceMoveHoldMs);
        QCOMPARE(built.listHoldMs, file.listHoldMs);
        QCOMPARE(built.overlayHoldMs, file.overlayHoldMs);
        QCOMPARE(built.controllerHoldMs, file.controllerHoldMs);
        QCOMPARE(built.overlaySpreadHoldMs, file.overlaySpreadHoldMs);
        QCOMPARE(built.flickSpeed, file.flickSpeed);
        QCOMPARE(built.pinchNotch, file.pinchNotch);
        QCOMPARE(built.twistLock, file.twistLock);
        QCOMPARE(built.zoomLock, file.zoomLock);
        QCOMPARE(built.stickCenter, file.stickCenter);
        QCOMPARE(built.triggerPress, file.triggerPress);
        QCOMPARE(built.guesses, file.guesses);

        qputenv("TICKTOCK_INPUT_MATRIX", "/nonexistent/matrix.json");
        const MatrixReadResult none = readInstalledMatrix();
        QVERIFY(!none.matrix);
        QVERIFY(QString::fromStdString(none.errors.front()).contains(QStringLiteral("/nonexistent/matrix.json")));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("built-in gesture values")));
        QCOMPARE(gestureValues().timepieceMoveHoldMs, 600);
    }

    // A change to a value is a data edit, and a row's hold that names it follows.
    void changingAValueIsADataEdit()
    {
        const auto timings = [](const char *json) {
            return readMatrix(QStringLiteral(R"({"format":"org.ticktock.input-matrix","version":16,"timings":{%1},
                "rows":[{"input":"touch-screen","mode":"node-chain","hold":{"timing":"press-hold","ms":500,"tolerance":12}}]})")
                                  .arg(QString::fromUtf8(json))
                                  .toStdString());
        };
        const MatrixReadResult r = timings(R"("press-hold":{"ms":650,"px":9},"stick-center":{"percent":30})");
        QVERIFY(r.matrix);
        QCOMPARE(r.matrix->values.pressHoldMs, 650);
        QVERIFY(!r.matrix->values.isGuess("press-hold"));
        QVERIFY(r.matrix->values.isGuess("flick")); // left out: the built-in value and its mark
        QCOMPARE(r.matrix->values.stickCenter, 0.3);
        QCOMPARE(r.matrix->holdTiming("touch-screen")->ms, 650); // not the copy beside it
        QCOMPARE(r.matrix->holdTiming("touch-screen")->tolerance, 9.0);
        // An added document's shared hold is this matrix's too.
        MatrixReadResult c = timings(R"("controller-hold":{"ms":1500})");
        QVERIFY(c.matrix);
        c.matrix->addRows(read(CONTROLLER_DRAFT_FILE));
        QCOMPARE(c.matrix->holdTiming("controller")->ms, 1500);
        QCOMPARE(c.matrix->holdTiming("controller")->tolerance, 0.0);

        for (const char *bad : {R"("press-hold":{"ms":0,"px":12})", R"("press-hold":{"ms":500})", R"("trigger-press":{"percent":120})", R"("double-tap":{"ms":300})"}) {
            QVERIFY2(!timings(bad).matrix, bad);
        }
        QVERIFY(!readMatrix(R"({"format":"org.ticktock.input-matrix","version":16,"rows":[{"input":"pen","mode":"node-chain","hold":{"timing":"flick"}}]})").matrix);

        // The trigger's threshold is the router's.
        Matrix m = withControllerDraft();
        m.values.triggerPress = 0.8;
        InputRouter router(m);
        QVERIFY(!kinds(router.handle(ev("controller", "trigger", "left", 0, 0, 0.7), true)).contains(QStringLiteral("Zoom")));
        QVERIFY(kinds(router.handle(ev("controller", "trigger", "left", 0, 0, 0.9), true)).contains(QStringLiteral("Zoom")));
    }

    // tick-tock-context-pies reads the rows from the JSON itself, whatever
    // the version: the first device's stay under `rows`, and the touch
    // screen's hold keeps its numbers, the same as the shared ones.
    void aProgramThatReadsTheJsonItself()
    {
        QFile f(QStringLiteral(MATRIX_FILE));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonObject top = QJsonDocument::fromJson(f.readAll()).object();
        QCOMPARE(top[u"device"].toString(), QStringLiteral("desktop"));
        int touchRows = 0;
        for (const QJsonValue &row : top[u"rows"].toArray()) {
            QVERIFY(row[u"bindings"].isArray());
            if (row[u"input"].toString() == QLatin1String("touch-screen")) {
                ++touchRows;
                QCOMPARE(row[u"mode"].toString(), QStringLiteral("node-chain"));
                QCOMPARE(row[u"hold"][u"ms"].toInt(), desktop().values.pressHoldMs);
                QCOMPARE(row[u"hold"][u"tolerance"].toDouble(), desktop().values.pressHoldDistance);
            }
        }
        QCOMPARE(touchRows, 1);
    }

    // An older document has the built-in values, with its own touch hold.
    void olderDocumentsKeepTheirHold()
    {
        const auto r = readMatrix(
            R"({"format":"org.ticktock.input-matrix","version":15,"device":"desktop","rows":[{"input":"touch-screen","mode":"node-chain","hold":{"ms":700,"tolerance":20}}]})");
        QVERIFY(r.matrix);
        QCOMPARE(r.matrix->values.pressHoldMs, 700);
        QCOMPARE(r.matrix->values.pressHoldDistance, 20.0);
        QVERIFY(!r.matrix->values.isGuess("press-hold"));
        QCOMPARE(r.matrix->values.timepieceMoveHoldMs, 600);
        QVERIFY(r.matrix->devices.empty());
        for (const char *name : {"timings", "devices", "gestures"}) {
            const auto early = readMatrix(QStringLiteral(R"({"format":"org.ticktock.input-matrix","version":15,"%1":[],"rows":[{"input":"mouse","mode":"node-chain"}]})")
                                              .arg(QLatin1String(name))
                                              .toStdString());
            QVERIFY(!early.matrix);
            QVERIFY(QString::fromStdString(early.errors.front()).contains(QStringLiteral("version 16")));
        }
    }

    // The vocabulary's names, and the row events that carry them.
    void gestureNames()
    {
        const Matrix m = desktop();
        QStringList names;
        std::set<std::string> carried;
        for (const Gesture &g : m.gestures) {
            names << QString::fromStdString(g.name);
            QCOMPARE(g.reserved, g.name == "dwell" || g.name == "switch");
            carried.insert(g.events.begin(), g.events.end());
        }
        QCOMPARE(names.join(QLatin1Char(' ')), QStringLiteral("press release move tap hold stroke flick drag scroll pinch twist point pull modifier-tap chord dwell switch"));
        // Every event of the rows is a gesture, but KWin's own (rule 6).
        const Matrix all = withControllerDraft();
        for (const MatrixRow &row : all.rows) {
            for (const Binding &b : row.bindings) {
                QVERIFY2(carried.count(b.event) || b.event == "gesture", b.event.c_str());
            }
        }
        // A reserved name is no event, and nothing may carry it.
        const auto doc = [](const char *gestures, const char *event) {
            return readMatrix(QStringLiteral(R"({"format":"org.ticktock.input-matrix","version":16,"gestures":[%1],"rows":[{"input":"mouse","mode":"node-chain","bindings":[{"event":"%2","intent":"select"}]}]})")
                                  .arg(QLatin1String(gestures), QLatin1String(event))
                                  .toStdString());
        };
        QVERIFY(doc("", "press").matrix);
        QVERIFY(!doc("", "dwell").matrix);
        QVERIFY(!doc(R"({"name":"dwell","reserved":true,"events":["hold"]})", "press").matrix);
        QVERIFY(!doc(R"({"name":"twist","events":["spin"]})", "press").matrix);
        QVERIFY(!doc(R"({"name":"tap","timings":["tap-hold"]})", "press").matrix);
    }

    // The PC handheld: child rings by touch and on its trackpads; whatever it
    // does not list stays the desktop's.
    void handheldRows()
    {
        Matrix m = desktop();
        QCOMPARE(m.device, std::string("desktop"));
        QVERIFY(!m.useDevice("phone")); // no such rows: nothing changes
        QCOMPARE(int(m.row("touch-screen")->mode), int(PieMode::NodeChain));
        QVERIFY(m.useDevice("desktop"));
        QVERIFY(m.useDevice("pc-handheld"));
        QCOMPARE(m.device, std::string("pc-handheld"));
        QCOMPARE(m.rows.size(), desktop().rows.size());
        QCOMPARE(int(m.row("touch-screen")->mode), int(PieMode::ChildRing));
        QVERIFY(!m.row("touch-screen")->modeIsGuess); // the device matrix says so
        QCOMPARE(m.row("touch-screen")->device, std::string("pc-handheld"));
        QCOMPARE(m.row("touch-screen")->bindings.size(), desktop().row("touch-screen")->bindings.size());
        QCOMPARE(m.holdTiming("touch-screen")->ms, 500);
        QCOMPARE(int(m.row("touchpad")->mode), int(PieMode::ChildRing));
        QCOMPARE(int(m.row("mouse")->mode), int(PieMode::NodeChain));
        QCOMPARE(int(m.row("keyboard")->mode), int(PieMode::ChildRing));

        // A finger on the open pie switches it to rings, and still aims.
        InputRouter router(m, "mouse");
        const auto out = router.handle(ev("touch-screen", "press"), true);
        QCOMPARE(kinds(out), QStringLiteral("SetMode,Press"));
        QCOMPARE(int(out.at(0).mode), int(PieMode::ChildRing));
        InputRouter summoning(m, "mouse");
        const auto summon = summoning.handle(ev("touch-screen", "hold"), false);
        QCOMPARE(kinds(summon), QStringLiteral("SetMode,SummonContext"));
        QCOMPARE(int(summon.at(1).mode), int(PieMode::ChildRing));

        Matrix draft = read(CONTROLLER_DRAFT_FILE);
        QVERIFY(draft.useDevice("pc-handheld"));
        QCOMPARE(int(draft.row("controller")->mode), int(PieMode::ChildRing));
        QVERIFY(!draft.row("controller")->bindings.empty());

        // A row with nothing to take its bindings from is a mistake.
        QVERIFY(!readMatrix(R"({"format":"org.ticktock.input-matrix","version":16,"device":"desktop","rows":[{"input":"mouse","mode":"node-chain"}],
            "devices":[{"device":"pc-handheld","rows":[{"input":"controller","mode":"child-ring"}]}]})").matrix);
        QVERIFY(!readMatrix(R"({"format":"org.ticktock.input-matrix","version":16,"device":"desktop","rows":[{"input":"mouse","mode":"node-chain"}],
            "devices":[{"device":"desktop","rows":[]}]})").matrix);
    }

    // A pie its host opened in another input's mode than the active one's: the
    // first pointing input in it says its mode again, once.
    void aNewPieHearsTheModeAgain()
    {
        Matrix m = desktop();
        QVERIFY(m.useDevice("pc-handheld"));
        InputRouter router(m, "mouse");
        QCOMPARE(kinds(router.handle(ev("touch-screen", "press"), true)), QStringLiteral("SetMode,Press"));
        router.handle(ev("touch-screen", "release"), true);
        // Opened by the mouse, touched next: the finger was the active input all along.
        router.pieOpened();
        const auto finger = router.handle(ev("touch-screen", "press"), true);
        QCOMPARE(kinds(finger), QStringLiteral("SetMode,Press"));
        QCOMPARE(int(finger.at(0).mode), int(PieMode::ChildRing));
        QCOMPARE(kinds(router.handle(ev("touch-screen", "move", "", 5, 5), true)), QStringLiteral("Aim"));
        router.handle(ev("touch-screen", "release"), true);
        // Opened by a finger on the host's own widget, the mouse moved next.
        QCOMPARE(kinds(router.handle(ev("mouse", "move", "", 9, 9), true)), QStringLiteral("SetMode,Aim"));
        router.pieOpened();
        const auto mouse = router.handle(ev("mouse", "move", "", 10, 10), true);
        QCOMPARE(kinds(mouse), QStringLiteral("SetMode,Aim"));
        QCOMPARE(int(mouse.at(0).mode), int(PieMode::NodeChain));
        // A key says it only when it takes over, as on a desktop.
        QCOMPARE(kinds(router.handle(ev("keyboard", "key", "Right"), true)), QStringLiteral("SetMode,Step"));
        router.pieOpened();
        QCOMPARE(kinds(router.handle(ev("keyboard", "key", "Right"), true)), QStringLiteral("Step"));

        // On a desktop they are all alike, and nothing is said twice.
        InputRouter plain(desktop(), "mouse");
        for (const char *input : {"mouse", "touchpad", "pen", "touch-screen"}) {
            plain.handle(ev(input, "move", "", 1, 1), true);
            plain.pieOpened();
            QCOMPARE(kinds(plain.handle(ev(input, "move", "", 2, 2), true)), QStringLiteral("Aim"));
        }
    }

    // Which device's rows a program reads: the handheld's on one, the
    // desktop's elsewhere, unless TICKTOCK_INPUT_DEVICE says which.
    void handheldByDefaultOnAHandheld()
    {
        qputenv("TICKTOCK_INPUT_MATRIX", MATRIX_FILE);
        const auto touch = [] {
            return int(readInstalledMatrix().matrix->row("touch-screen")->mode);
        };
        for (const char *device : {"", "auto"}) { // empty is unset
            qputenv("TICKTOCK_INPUT_DEVICE", device);
            qputenv("TICKTOCK_HANDHELD", "1");
            QCOMPARE(rowsDevice(), std::string("pc-handheld"));
            QCOMPARE(touch(), int(PieMode::ChildRing));
            qputenv("TICKTOCK_HANDHELD", "0");
            QCOMPARE(rowsDevice(), std::string("desktop"));
            QCOMPARE(touch(), int(PieMode::NodeChain));
        }
        qputenv("TICKTOCK_INPUT_DEVICE", "pc-handheld");
        QCOMPARE(touch(), int(PieMode::ChildRing));
        qputenv("TICKTOCK_HANDHELD", "1");
        for (const char *device : {"desktop", "toaster"}) { // off, or no such rows
            qputenv("TICKTOCK_INPUT_DEVICE", device);
            QCOMPARE(touch(), int(PieMode::NodeChain));
        }
    }

    // A handheld is told by its DMI names.
    void handheldByTheMachine()
    {
        QVERIFY(handheldModel({"Valve", "Jupiter"}));
        QVERIFY(handheldModel({"Valve", "Galileo"}));
        QVERIFY(!handheldModel({"Valve", ""}));
        QVERIFY(!handheldModel({"", ""}));
        QTemporaryDir dmi;
        const auto write = [&](const char *name, const char *text) {
            QFile f(dmi.filePath(QLatin1String(name)));
            return f.open(QIODevice::WriteOnly) && f.write(text) > 0;
        };
        qputenv("TICKTOCK_DMI_DIR", dmi.path().toLocal8Bit());
        QVERIFY(!isHandheld()); // no names at all
        QVERIFY(write("sys_vendor", "Valve\n"));
        QVERIFY(write("product_name", "Galileo\n"));
        QVERIFY(isHandheld());
        qputenv("TICKTOCK_HANDHELD", "0"); // the override wins
        QVERIFY(!isHandheld());
        qputenv("TICKTOCK_HANDHELD", "maybe"); // and says 0 or 1
        QVERIFY(isHandheld());
        qunsetenv("TICKTOCK_HANDHELD");
        QVERIFY(write("product_name", "A Laptop\n"));
        QVERIFY(!isHandheld());
    }

    void rejectsBadDocuments()
    {
        QVERIFY(!readMatrix("{").matrix);
        QVERIFY(!readMatrix(R"({"format":"org.ticktock.input-matrix","version":3,"rows":[]})").matrix);
        const auto r = readMatrix(
            R"({"format":"org.ticktock.input-matrix","version":1,"rows":[{"input":"mouse","mode":"node-chain","bindings":[{"event":"wave","intent":"aim"}]}]})");
        QVERIFY(!r.matrix);
        QVERIFY(QString::fromStdString(r.errors.front()).contains(QStringLiteral("unknown event")));
    }
};

QTEST_GUILESS_MAIN(RouterTest)
#include "router_test.moc"
