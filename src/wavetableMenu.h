#ifndef wavetable_menu_h
#define wavetable_menu_h 1

// DEVICE CONFIG > Wavetable: list the tables in /WAVETABLES and load the chosen one on the
// selected track (WAVETABLE device).
// The device keeps its parameters: only the table changes. Turning the list previews each table
// on the track (one track at a time); the click chooses it. Leaving with a preview: if the track
// had no table yet, the preview is chosen; otherwise "Load before leave?" comes up on the list
// (YES chooses it, NO goes back) and, once answered, it goes where it was going.

namespace wt
{

inline bool menuTrackOk() { return chan[selTrack].device == WAVETABLE && (deviceInfo[selTrack] & IS_DEVICE); }

// the WAVETABLE device of a track, or nullptr
inline WavetableSynth* trackDevice(uint8_t tr)
{
    return chan[tr].device == WAVETABLE && (deviceInfo[tr] & IS_DEVICE) && waves[tr] ? static_cast<WavetableSynth*>(waves[tr]) : nullptr;
}

// is the slot in the folder? (list read when the menu opened)
FLASHMEM bool slotExists(uint8_t slot)
{
    for (uint16_t i = 0; i < slotCount; i++) if (slotList[i] == slot) return true;
    return false;
}

// the track playing a preview (its table is not the chosen one, chan[].mixOut), or -1
FLASHMEM int8_t previewTrack()
{
    for (uint8_t tr = 0; tr < MAX_TRACKS; tr++)
    {
        const WavetableSynth* dev = trackDevice(tr);
        const Table* t = dev ? dev->getTable() : nullptr;
        if (t && t->slot != chan[tr].mixOut) return tr;
    }
    return -1;
}

FLASHMEM void menuPreview(int16_t sel);

// entering the menu: read the folder and select the track's current table. A track without
// a table yet plays the first one, which is chosen when leaving
FLASHMEM void menuEnter()
{
    scanSlots();
    uiSelect = 0;
    for (uint16_t i = 0; i < slotCount; i++)
        if (slotList[i] == chan[selTrack].mixOut) uiSelect = i;
    if (!slotExists(chan[selTrack].mixOut)) menuPreview(uiSelect);
}

// the list is drawn by printWavetableList() (tft.h)

// turning the list: the track plays the table under the cursor without choosing it
// (chan[].mixOut, what the project saves, stays). Another track left in preview goes back first
FLASHMEM void menuPreview(int16_t sel)
{
    if (!menuTrackOk() || sel < 0 || sel >= slotCount) return;
    const int8_t other = previewTrack();
    if (other >= 0 && other != selTrack) trackDevice(other)->setTable(chan[other].mixOut);
    WavetableSynth* dev = static_cast<WavetableSynth*>(waves[selTrack]);
    const Table* t = dev->getTable();
    if (t && t->slot == slotList[sel]) return;
    dev->setTable(slotList[sel]);
}

const uint16_t NO_LEAVE = 0xFFFF;
uint16_t leaveTo = NO_LEAVE;   // where the list was going when it asked: setMenu(menu, callBack) = menu | callBack << 8

// about to leave the list with a preview, on a track that already had a table: "Load before leave?"
// on the list (YES/NO answered by menuAnswer, see processUI); the menu stays. true if asked
FLASHMEM bool askBeforeLeaving(uint8_t newMenu, bool callBack)
{
    const int8_t tr = previewTrack();
    if (tr < 0 || !slotExists(chan[tr].mixOut)) return false;
    leaveTo = newMenu | (callBack << 8);
    printMsg("Load before leave?", true);
    return true;
}

// answer to "Load before leave?": YES chooses the preview, NO goes back to the chosen table.
// Returns where to go now (NO_LEAVE: nowhere)
FLASHMEM uint16_t menuAnswer(bool yes)
{
    const int8_t tr = previewTrack();
    if (tr >= 0)
    {
        WavetableSynth* dev = trackDevice(tr);
        if (yes) chan[tr].mixOut = dev->getTable()->slot;
        else dev->setTable(chan[tr].mixOut);
    }
    const uint16_t to = leaveTo;
    leaveTo = NO_LEAVE;
    return to;
}

// left the list: a track that had no table keeps the preview (it is chosen)
FLASHMEM void menuExit()
{
    const int8_t tr = previewTrack();
    if (tr < 0) return;
    WavetableSynth* dev = trackDevice(tr);
    if (slotExists(chan[tr].mixOut)) { dev->setTable(chan[tr].mixOut); return; }   // not asked: back
    chan[tr].mixOut = dev->getTable()->slot;
    printMsg("Loaded", false);
}

// click: load the selected table
FLASHMEM void menuLoad(int16_t sel)
{
    if (!menuTrackOk())
    {
        printMsg("Select WAVETABLE first", false);
        return;
    }
    if (sel < 0 || sel >= slotCount) return;
    const uint8_t slot = slotList[sel];

    chan[selTrack].mixOut = slot;
    WavetableSynth* dev = static_cast<WavetableSynth*>(waves[selTrack]);
    dev->setTable(slot);
    displayNeedsUpdate = true;

    if (dev->getTable()) printMsg("Loaded", false);
    else
    {
        char msg[20];
        snprintf(msg, sizeof(msg), "Can't load %03u", slot);
        printMsg(msg, false);
    }
}

} // namespace wt

#endif
