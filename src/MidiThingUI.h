// =============================================================================
//  MidiThingUI.h  --  MIDI Thing configurator: MODEL ONLY
// -----------------------------------------------------------------------------
//  Owns no cursor and draws nothing. ARK keeps `uiSelect` (left encoder) and
//  asks this model what to print on each row.
//
//  Controls, as wired in ARK's list menus:
//    Enc L turn   -> ARK:  uiSelect = constrain(uiSelect + amount, 0, itemCount()-1)
//    Enc L click  -> onClick(uiSelect)  -> returns a ClickResult; ARK shows the
//                                          matching message with printMsg()
//    Enc R turn   -> onEncoderR(uiSelect, rawAmount, amount)   edit that row
//
//  "Back" is a menu row (last item) on the port pages, not an encoder click.
//  There is no edit mode: the right encoder always edits the selected row.
//
//  RAM1 cost: ~28 bytes. All code FLASHMEM, all strings PROGMEM.
// =============================================================================
#pragma once

#include "MidiThingSysEx.h"

namespace MidiThing {

enum Page : uint8_t {
    PAGE_GLOBAL = 0,   ///< module-wide commands
    PAGE_PORT_SELECT,  ///< list of the 12 ports + Back
    PAGE_PORT_EDIT     ///< one port: function / channel / func param + Back
};

/// What a click did, so ARK can show feedback with its own printMsg().
/// The ones marked (module replies) only mean "request sent" until RX works.
enum ClickResult : uint8_t {
    CLICK_NONE = 0,     ///< nothing worth announcing (navigation, page change)
    CLICK_DEF_LOADED,   ///< default config sent
    CLICK_SAVED,        ///< save-to-slot sent
    CLICK_LOADED,       ///< load-from-slot sent
    CLICK_PORT_SENT,    ///< one port status sent
    CLICK_ALL_SENT,     ///< all ports batch sent
    CLICK_READING,      ///< read-config request sent   (module replies)
    CLICK_IDENTIFYING   ///< identity request sent      (module replies)
};

/// Minimum gap between two auto-sent port status messages, in milliseconds.
/// MIDI serial is ~320 us/byte; a port status frame is 14 bytes (~4.5 ms).
constexpr uint32_t SEND_THROTTLE_MS = 20;

/// Longest string value() can produce, terminator included.
constexpr uint8_t VALUE_BUF = 16;

class Ui {
public:
    void begin(Client* client);

    // --- what to draw --------------------------------------------------------
    Page        page() const { return static_cast<Page>(_page); }
    const char* pageTitle() const;                  ///< PROGMEM string
    uint8_t     itemCount() const;                  ///< rows on this page
    const char* label(uint8_t i) const;             ///< left column, PROGMEM
    /// Right column. Returns either a PROGMEM string or `buf` (formatted).
    const char* value(uint8_t i, char* buf, uint8_t bufLen) const;

    bool isAction(uint8_t i) const;   ///< command row: draw ">", enc R does nothing
    bool isBackRow(uint8_t i) const;  ///< the "< BACK" row (last on port pages)
    uint8_t selPort() const { return _selPort; }

    /// True once after a page change; ARK should zero uiSelect and full-clear.
    bool takePageChanged() { const bool c = _pageChanged; _pageChanged = false; return c; }

    /// True once after device replies changed what's on screen; ARK should
    /// repaint the rows WITHOUT resetting uiSelect.
    bool takeRedraw() { const bool r = _redraw; _redraw = false; return r; }

    /// Call from the Client's RxFn callback: mirrors device replies into the
    /// model (_gval/_clockUs for general params; ports are already updated by
    /// the Client itself) and raises the redraw flag.
    void applyRx(RxEvent ev, uint8_t number, uint8_t param);

    // --- input ---------------------------------------------------------------
    /// Right encoder. `rawAmount` is +/-1; `amount` carries ARK's acceleration.
    /// Enum-like rows step by rawAmount, wide numeric rows use amount.
    void onEncoderR(uint8_t sel, int8_t rawAmount, int8_t amount);
    /// Left encoder click. Returns what happened so ARK can show a message.
    ClickResult onClick(uint8_t sel);

    // --- housekeeping --------------------------------------------------------
    void tick(uint32_t nowMs);        ///< flushes throttled port edits
    void setLiveSend(bool on) { _liveSend = on; }

private:
    void gotoPage(uint8_t p);
    ClickResult fireGlobal(uint8_t idx);
    /// Voices are managed in the background. Recomputes every voice-function
    /// port's anchor: all ports on the same MIDI channel share one voice,
    /// anchored at the lowest-numbered of them. Editing one output therefore
    /// never changes another output's function or channel.
    void normalizeVoices();
    /// Sends the config the module needs: batch for voice ports (or when
    /// `port` >= NUM_PORTS), single-port message otherwise, then reads back.
    void sendConfig(uint8_t port);
    /// True when the funcParam row is not shown: voice functions (handled
    /// automatically) and functions that don't use the parameter.
    bool hidesFuncParam() const;
    /// Maps a visible row index to its logical ROW_* constant.
    uint8_t logicalRow(uint8_t i) const;

    Client*  _mt = nullptr;

    uint8_t  _page        = PAGE_GLOBAL;
    uint8_t  _selPort     = 0;
    bool     _pageChanged = true;
    bool     _redraw      = false;

    bool     _liveSend    = true;
    bool     _portDirty   = false;
    uint32_t _lastSendMs  = 0;

    uint8_t  _gval[12] = {0};       ///< working values for the global page
    uint32_t _clockUs  = 500;
};

} // namespace MidiThing
