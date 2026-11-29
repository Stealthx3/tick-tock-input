// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The release 1 desktop rows turn device input into the engine's intents, and
// the mode switches the moment the active input changes (rule 1.9).

#include "input.h"

#include <QFile>
#include <QTest>

using namespace ticktock::input;

namespace
{
Matrix desktop()
{
    QFile f(QStringLiteral(MATRIX_FILE));
    if (!f.open(QIODevice::ReadOnly)) {
        qFatal("cannot open %s", MATRIX_FILE);
    }
    MatrixReadResult r = readMatrix(f.readAll().toStdString());
    if (!r.matrix) {
        qFatal("matrix refused: %s", r.errors.front().c_str());
    }
    return *r.matrix;
}

RawEvent ev(const char *device, const char *event, const char *control = "", double x = 0, double y = 0, double amount = 0)
{
    return {device, event, control, x, y, amount};
}

QString kinds(const std::vector<Intent> &intents)
{
    QStringList s;
    for (const Intent &i : intents) {
        static const char *names[] = {"SummonHome", "SummonContext", "Aim", "Press", "Release", "Step", "Select", "Back", "Zoom", "QuickSelect", "Turn", "Twist", "Jump", "SetMode"};
        s << QString::fromLatin1(names[int(i.kind)]);
    }
    return s.join(QLatin1Char(','));
}
} // namespace

class RouterTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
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
        QVERIFY(!m.row("controller")); // release 2 (plan section 2)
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
        QTest::newRow("Enter selects, no mode change") << "mouse" << true << "keyboard" << "key" << "Return" << "Select" << "mouse";
        QTest::newRow("quick-select") << "mouse" << true << "keyboard" << "key" << "Ctrl+X" << "QuickSelect" << "mouse";
        QTest::newRow("pen tip lift") << "pen" << true << "pen" << "release" << "tip" << "Release" << "pen";
        QTest::newRow("touch drag aims") << "touch-screen" << true << "touch-screen" << "move" << "" << "Aim" << "touch-screen";
        // Back and out.
        QTest::newRow("Esc goes back, mouse stays active") << "mouse" << true << "keyboard" << "key" << "Esc" << "Back" << "mouse";
        QTest::newRow("right-click goes back") << "mouse" << true << "mouse" << "release" << "right" << "Back" << "mouse";
        QTest::newRow("two-finger tap goes back") << "touchpad" << true << "touchpad" << "release" << "right" << "Back" << "touchpad";
        QTest::newRow("barrel goes back") << "pen" << true << "pen" << "press" << "barrel" << "Back" << "pen";
        QTest::newRow("touch hold goes back") << "touch-screen" << true << "touch-screen" << "hold" << "" << "Back" << "touch-screen";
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
        QCOMPARE(kinds(out), QStringLiteral("Back")); // a later right-click is Back
    }

    void zoomTakesTheDirection()
    {
        InputRouter router(desktop());
        auto out = router.handle(ev("mouse", "scroll", "Ctrl", 0, 0, -2), true);
        QCOMPARE(out.at(0).delta, -1);
        out = router.handle(ev("touchpad", "pinch", "", 0, 0, 0.3), true);
        QCOMPARE(out.back().delta, 1);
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
        QCOMPARE(int(one(ev("touch-screen", "rotate", "", 10, 10, 30), true).kind), int(IntentKind::Twist));
        i = one(ev("keyboard", "key", "Up"), true);
        QCOMPARE(int(i.kind), int(IntentKind::Step));
        QCOMPARE(i.delta, 1);
        QCOMPARE(one(ev("keyboard", "key", "Up"), false).delta, -1); // on a pie, Up steps counterclockwise
        QCOMPARE(one(ev("keyboard", "key", "Down"), true).delta, -1);
        QCOMPARE(one(ev("keyboard", "key", "Right"), true).delta, 1);
        i = one(ev("keyboard", "key", "PgDown"), true);
        QCOMPARE(int(i.kind), int(IntentKind::Jump));
        QCOMPARE(i.delta, -1);
        QCOMPARE(int(one(ev("keyboard", "key", "Esc"), true).kind), int(IntentKind::Back));
        QVERIFY(r.handle(ev("keyboard", "key", "PgUp"), true, false).empty() || r.handle(ev("keyboard", "key", "PgUp"), true, false).back().kind != IntentKind::Jump);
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
