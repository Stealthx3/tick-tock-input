// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The input layer's core: raw device events in, the engine's intents out
// (case study p. 30, "One intent model for every device"). Which event means
// what, per device and input, is data: the device and input matrix
// (docs/matrix-data.md, data/desktop-release1.json). A change to the matrix is
// an edit to that file, not to this code (README, "Done when").

#pragma once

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
    std::string event; ///< "move", "press", "release", "key", "key-tap", "scroll", "pinch", "hold"
    std::string control; ///< Button, key combination or gesture: "left", "right", "barrel", "Meta", "Ctrl+X", ...
    double x = 0; ///< Pointer position on the pie's screen, for pointer events.
    double y = 0;
    double amount = 0; ///< Scroll notches or pinch steps (positive grows).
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
    SetMode, ///< The active input changed (`mode`).
};

struct Intent {
    IntentKind kind;
    double x = 0;
    double y = 0;
    int delta = 0;
    std::string text;
    PieMode mode = PieMode::NodeChain;
    bool held = false; ///< Summons: the summoning press is still held.
};

/// When a binding applies.
enum class When { Any, Open, Closed };

struct Binding {
    std::string event;
    std::string control; ///< Empty matches any; "Ctrl+*" matches any Ctrl combination.
    When when = When::Any;
    std::string intent; ///< "summon-home", "summon-context", "aim", "press", "release", "step", "select", "back", "zoom", "quick-select", "ignore"
    int delta = 0; ///< For "step" and "zoom" with a fixed amount (0: from the event).
    bool activates = false; ///< Using this binding makes its row the active input.
    std::string note; ///< What the matrix says, or "GUESS: ...".
};

struct MatrixRow {
    std::string device; ///< "desktop"
    std::string input; ///< "mouse"
    PieMode mode = PieMode::NodeChain;
    bool modeIsGuess = false;
    std::string source;
    std::vector<Binding> bindings;
};

struct Matrix {
    int release = 0;
    std::string device;
    std::vector<MatrixRow> rows;

    const MatrixRow *row(const std::string &input) const;
};

inline constexpr const char *MatrixFormatName = "org.ticktock.input-matrix";
inline constexpr int MatrixFormatVersion = 1;

struct MatrixReadResult {
    std::optional<Matrix> matrix;
    std::vector<std::string> errors;
};

/// Reads a matrix document (UTF-8 JSON, docs/matrix-data.md).
MatrixReadResult readMatrix(const std::string &json);

/// Turns raw events into intents with a matrix. Tracks the active input and
/// reports a mode change the moment it changes (rule 1.9; artbook p. 19).
class InputRouter
{
public:
    explicit InputRouter(Matrix matrix, std::string initialInput = "mouse");

    /// `pieOpen`: whether a pie is open now (bindings can depend on it).
    std::vector<Intent> handle(const RawEvent &event, bool pieOpen);

    const std::string &activeInput() const
    {
        return m_active;
    }
    PieMode activeMode() const;
    const Matrix &matrix() const
    {
        return m_matrix;
    }

private:
    Matrix m_matrix;
    std::string m_active;
    std::string m_heldSummon; ///< "<input>:<control>" of a press that summoned and is still held.
};

} // namespace ticktock::input
