// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The input layer's core: raw device events in, the engine's intents out
// (case study p. 30, "One intent model for every device"). Which event means
// what, per device and input, is data: the device and input matrix
// (docs/matrix-data.md, data/desktop-release1.json). A change to the matrix is
// an edit to that file, not to this code (README, "Done when").

#pragma once

#include "gesturevalues.h"

#include <map>
#include <set>
#include <optional>
#include <string>
#include <vector>

namespace ticktock::input
{

/// The pie modes (rule 1.9). Mirrors the engine's Mode without linking it.
enum class PieMode { NodeChain, ChildRing };

/// What the host saw. `device` is the matrix row's input ("mouse",
/// "touchpad", "keyboard", "pen", "touch-screen"); `event` and `control`
/// follow docs/matrix-data.md.
struct RawEvent {
    std::string device;
    std::string event; ///< "move", "press", "release", "key", "key-release", "key-tap", "scroll", "pinch", "rotate", "hold", "stick", "trigger", "gesture"
    std::string control; ///< Button, key combination or gesture: "left", "right", "barrel", "Meta", "Ctrl+X", "A", "pinch-out-4", ...
    double x = 0; ///< Pointer position on the pie's screen, for pointer events; for "stick", the axis from -1 (left) to 1 (right).
    double y = 0; ///< For "stick", the axis from -1 (up) to 1 (down).
    double amount = 0; ///< Scroll notches or pinch steps (positive grows); for "rotate", degrees clockwise; for "trigger", 0 to 1; for "drag", pixels moved down the screen.
    double pixels = 0; ///< For "scroll": the distance in pixels a high-resolution device reports (Qt's pixelDelta, positive up like the notches), 0 for none.
};

enum class IntentKind {
    SummonHome, ///< Open the home pie (rule 1.2).
    SummonContext, ///< Open the context pie of what is under the pointer or focus.
    Aim, ///< Pointer position (x, y).
    Press, ///< Pointer press at (x, y).
    Release, ///< Pointer release at (x, y).
    Step, ///< One slice around the ring: delta +1 clockwise, -1 counterclockwise.
    Select, ///< Choose the aimed slice.
    Back, ///< One level out, then close (rule 1.12).
    Zoom, ///< Grow (+) or shrink (-) by `delta` notches (rule 1.15).
    QuickSelect, ///< A Ctrl, Alt or Meta combination (`text`).
    Turn, ///< Turn the open control by `amount` scroll notches, clockwise positive (rule 2.9).
    Twist, ///< Turn the open control by `amount` degrees, clockwise positive (two-finger twist, rule 2.9).
    Jump, ///< A large step of the open control, `delta` +1 or -1 (Page Up and Page Down, plate p. 38).
    SetMode, ///< The active input changed (`mode`).
    AimAngle, ///< A stick's direction: `angle` 0 to 360 degrees clockwise from 12, `amount` the tilt 0 to 1 (version 3).
    Pull, ///< An analog trigger, `amount` 0 to 1 (pull past the rim; version 3).
    Step2, ///< A step on an open control's second axis, `delta` +1 or -1 (version 3).
    Overlay, ///< Open or close the widget overlay on the screen in use (rule 5.7; version 3).
    SummonMenuBar, ///< Open the focused app's menu bar as a pie at (x, y) (rule 2.36; version 6).
    ItemContext, ///< The context trigger on an open pie: the aimed item's context at (x, y), -1, -1 from the keyboard (version 9; else Back, rule 1.12).
    ScrollList, ///< Scroll the list under the input by `amount` in the unit `text` ("rows", "pixels", "pages", "ends"); positive toward older (version 7).
    Dismiss, ///< Close the open pie whole, from any level, as Esc pressed until it closes (version 11).
    SummonStatus, ///< Open the Timepiece's status pie (TP-15; version 12).
    StepStop, ///< To an open control's next or previous stop, `delta` +1 or -1 (Tab, Shift+Tab; version 13).
    Primary, ///< An open control's own main action, such as play or pause (Space; version 14).
    Secondary, ///< An open control's second action, such as opening the player's window (Ctrl+Enter; version 15).
};

struct Intent {
    IntentKind kind;
    double x = 0;
    double y = 0;
    int delta = 0;
    double amount = 0; ///< Turn and Twist; AimAngle's tilt; Pull.
    double angle = 0; ///< AimAngle.
    std::string text;
    PieMode mode = PieMode::NodeChain;
    bool held = false; ///< Summons: the summoning press is still held.
};

/// When a binding applies. Control: a control is open in the pie's place
/// (rule 2.7); Open also matches then. PullSlice: a pie is open and its aimed
/// slice is a pull slice (rule 2.14; version 4); Open also matches then.
/// Timepiece: no pie is open and the input is over the bare Timepiece
/// (version 5); Closed also matches then. List: no pie is open and the input
/// is over a scrollable list (version 7); Closed also matches then.
enum class When { Any, Open, Closed, Control, PullSlice, Timepiece, List };

struct Binding {
    std::string event;
    std::string control; ///< Empty matches any; "Ctrl+*" matches any Ctrl combination.
    When when = When::Any;
    std::string intent; ///< "summon-home", "summon-context", "aim", "press", "release", "step", "select", "back", "zoom", "quick-select", "turn", "twist", "jump", "pull", "step2", "overlay", "summon-menu-bar", "scroll-list", "item-context", "dismiss", "summon-status", "ignore"
    int delta = 0; ///< For "step", "zoom", "jump", "step2" and "scroll-list" with a fixed amount (0: from the event).
    std::string unit; ///< For "scroll-list" (version 7): "rows", "pixels", "pages" or "ends".
    bool activates = false; ///< Using this binding makes its row the active input.
    std::string note; ///< What the matrix says, or "GUESS: ...".
};

/// How long a press must stay put to count as press and hold, and how far it
/// may move meanwhile (version 4). Hosts read it instead of hard-coding.
struct HoldTiming {
    std::string timing; ///< The shared timing it is ("press-hold", "controller-hold"; version 16), whose value then counts; empty: its own.
    int ms = 0;
    double tolerance = 0; ///< Logical pixels; 0 for buttons.
    bool isGuess = false; ///< The design documents give no value.
    std::string note;
};

struct MatrixRow {
    std::string device; ///< "desktop"
    std::string input; ///< "mouse"
    PieMode mode = PieMode::NodeChain;
    bool modeIsGuess = false;
    std::string source;
    std::optional<HoldTiming> hold; ///< Rows with a press and hold (version 4).
    std::vector<Binding> bindings;
};

/// The devices a document can hold rows for (version 16). The first is the
/// document's own; the rest are under `devices`.
inline constexpr const char *DesktopDevice = "desktop";
inline constexpr const char *HandheldDevice = "pc-handheld";

/// Another device's rows, as far as they differ from the document's own.
struct DeviceRow {
    MatrixRow row; ///< Without `hold` or `bindings` of its own it takes those of the same input's row.
    bool ownBindings = false;
};
struct DeviceRows {
    std::string device;
    std::vector<DeviceRow> rows;
};

/// A gesture of the vocabulary (version 16) and how the rows spell it.
struct Gesture {
    std::string name; ///< "twist"
    std::vector<std::string> events; ///< The row events that carry it ("rotate"); empty: no row names it.
    std::vector<std::string> timings; ///< The shared timings that decide it.
    bool reserved = false; ///< A name kept for later: nothing recognises it.
};

struct Matrix {
    int release = 0;
    std::string device; ///< Whose rows are in `rows`.
    std::vector<MatrixRow> rows;
    std::vector<DeviceRows> devices; ///< Version 16.
    std::vector<Gesture> gestures; ///< Version 16.
    /// The shared timings and distances (version 16). An older document has
    /// the built-in ones, with its touch screen row's hold as the press and hold.
    GestureValues values;

    /// Puts `device`'s rows in place of the same inputs' rows; an input it
    /// does not list keeps its row. False, and nothing changed, when this
    /// matrix has no such device. Before addRows(), which adds to what is there.
    bool useDevice(const std::string &name);

    const MatrixRow *row(const std::string &input) const;
    /// The row's press and hold timing, or null when it has none.
    const HoldTiming *holdTiming(const std::string &input) const;
    /// Adds another document's rows, such as a draft row of a later release;
    /// a row for an input this matrix already has replaces it. The values
    /// stay this matrix's.
    void addRows(const Matrix &other);
};

inline constexpr const char *MatrixFormatName = "org.ticktock.input-matrix";
inline constexpr int MatrixFormatVersion = 16;

struct MatrixReadResult {
    std::optional<Matrix> matrix;
    std::vector<std::string> errors;
};

/// Reads a matrix document (UTF-8 JSON, docs/matrix-data.md).
MatrixReadResult readMatrix(const std::string &json);

/// What the router needs to know about the pie when an event comes.
struct PieState {
    bool open = false; ///< A pie is open.
    bool controlActive = false; ///< A control is open in its place.
    bool pullAimed = false; ///< Its aimed slice is a pull slice (rule 2.14).
    bool onTimepiece = false; ///< The input is over the Timepiece (only counts with no pie open).
    bool overList = false; ///< The input is over a scrollable list (only counts with no pie open; version 7).
    bool listOlderUp = false; ///< That list's older entries lie toward the top of the screen: scroll-list's sign flips.
};

/// Which inputs may zoom (the shell's settings, ticktockrc [Input]); the
/// matrix says what zooms, this switches a kind of input off.
struct ZoomInputs {
    bool wheel = true; ///< "scroll" bindings (Ctrl and the wheel).
    bool pinch = true;
    bool keys = true;
    bool triggers = true;
};

/// Turns raw events into intents with a matrix. Tracks the active input and
/// reports a mode change the moment it changes (rule 1.9; artbook p. 19).
class InputRouter
{
public:
    explicit InputRouter(Matrix matrix, std::string initialInput = "mouse");

    /// `pieOpen`: whether a pie is open now; `controlActive`: whether a control
    /// is open in its place (bindings can depend on both).
    std::vector<Intent> handle(const RawEvent &event, bool pieOpen, bool controlActive = false);
    std::vector<Intent> handle(const RawEvent &event, const PieState &pie);

    /// The activate input (left button, pen tip, finger, Enter, a controller's
    /// A: whatever the row binds to press or select) went down with a pie open
    /// and is not up yet. A notification only: choosing still happens as the
    /// matrix says.
    bool activateHeld() const
    {
        return !m_activate.empty();
    }
    /// The release will not come (the surface hid, the stroke was dropped).
    void dropActivate()
    {
        m_activate.clear();
    }
    /// The releases of `input`'s held presses will not come, or no longer
    /// belong to the pie they were made on (the surface hid or lost its grab,
    /// the pie closed): forget its held summon, its presses made while open
    /// and its held activate. An empty `input` forgets every input's.
    void cancelStroke(const std::string &input = {});

    /// A pie has opened. Its host may have given it another input's mode than
    /// the active one's: a finger on the clock opens a ring while the last
    /// thing here was the mouse. So the first pointer, pen or finger that does
    /// something in it says its mode again, also when it is the active input
    /// already. Only where those rows have different modes (a PC handheld);
    /// where they are all alike, as on a desktop, nothing is said twice.
    void pieOpened();

    /// The last event matched a binding, even one that gave no intent (an
    /// `ignore`, a zoom switched off in the settings, a fraction of a wheel
    /// notch): the input is held, not handed on to what lies below.
    bool matched() const
    {
        return m_matched;
    }

    const std::string &activeInput() const
    {
        return m_active;
    }
    void setZoomInputs(const ZoomInputs &z) { m_zoomInputs = z; }
    PieMode activeMode() const;
    const Matrix &matrix() const
    {
        return m_matrix;
    }

private:
    Matrix m_matrix;
    std::string m_active;
    bool m_matched = false;
    bool m_sayMode = false; ///< pieOpened(), and no input in the pie since.
    ZoomInputs m_zoomInputs;
    std::string m_heldSummon; ///< "<input>:<control>" of a press that summoned and is still held.
    std::set<std::string> m_pressedWhileOpen; ///< "<input>:<control>" of presses and keys made while a pie was open (version 8).
    std::string m_activate; ///< "<input>:<control>" of the held activate input.
    std::map<std::string, double> m_triggers; ///< Last amount per "<input>:<trigger>".
    /// Scroll toward the next zoom notch per input: high-resolution wheels and
    /// touchpads report fractions of a notch, and only whole notches zoom.
    std::map<std::string, double> m_scrollZoom;
    std::map<std::string, int> m_scrollZoomWhen; ///< What that scroll zooms (the binding's `when`): another target starts over.
    std::map<std::string, double> m_scrollRows; ///< Fractions of a row per input, for scroll-list.
};

} // namespace ticktock::input
