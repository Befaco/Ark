#ifndef MENU_SYSTEM_H
#define MENU_SYSTEM_H

#define MAX_TITLE_LENGTH 20
#define MAX_MENU_DEPTH 10

// Qué hace una línea de menú al pulsarla; decide su icono (drawMenuLineIcon en tft.h)
enum MenuLineKind : uint8_t {
  MENU_LINE_PLAIN,   // parámetro o sin acción: sin icono (si tiene hijos se trata como OPENS)
  MENU_LINE_OPENS,   // abre otro menú o pantalla
  MENU_LINE_RUN,     // actúa directamente al pulsar
  MENU_LINE_ASK      // pide confirmación antes de actuar
};

// mas adelante quitaremos el callback,
class MenuItem {
  public:
    char title[MAX_TITLE_LENGTH];
    uint16_t id;
    void (*callback)();
    MenuItem* parent;
    MenuItem* firstChild;
    MenuItem* nextSibling;
    uint8_t childCount;
    MenuLineKind kind;

    MenuItem(const char* t = "", uint16_t i = 0, void (*cb)() = nullptr, MenuLineKind k = MENU_LINE_PLAIN) {
      strncpy(title, t, MAX_TITLE_LENGTH - 1);
      title[MAX_TITLE_LENGTH - 1] = '\0';
      id = i;
      callback = cb;
      kind = k;
      parent = nullptr;
      firstChild = nullptr;
      nextSibling = nullptr;
      childCount = 0;
    }

    void addChild(MenuItem* child) {
      child->parent = this;
      child->nextSibling = nullptr;
      if (firstChild == nullptr) {
        firstChild = child;
      } else {
        MenuItem* last = firstChild;
        while (last->nextSibling != nullptr) last = last->nextSibling;
        last->nextSibling = child;
      }
      childCount++;
    }

    // sustituye al antiguo children[index]; recorre la lista enlazada.
    // O(n) pero esto solo se usa desde la UI (menu/pantalla), no en audio.
    MenuItem* childAt(uint8_t index) const {
      MenuItem* c = firstChild;
      while (c != nullptr && index > 0) {
        c = c->nextSibling;
        index--;
      }
      return c;
    }
};

class MenuSystem {
  private:
    MenuItem* root;
    MenuItem* currentMenu;
    uint8_t selectedIndex;
    MenuItem* menuStack[MAX_MENU_DEPTH];
    uint8_t menuDepth;

    // busca la posicion (0-based) de child entre los hijos de parent
    int8_t indexOfChild(MenuItem* parent, MenuItem* child) {
      int8_t i = 0;
      for (MenuItem* c = parent->firstChild; c != nullptr; c = c->nextSibling, i++) {
        if (c == child) return i;
      }
      return -1;
    }

  public:

    MenuItem* getCurrentMenu() const { return currentMenu; }
    uint8_t getSelectedIndex() const { return selectedIndex; }
    void setSelectedIndex(uint8_t i) { selectedIndex = i; }

    MenuSystem() {
      root = new MenuItem("Main menu", 0);
      currentMenu = root;
      selectedIndex = 0;
      menuDepth = 0;
      menuStack[menuDepth] = root;
    }
    
    MenuItem* getRoot() {
      return root;
    }
    
    void navigateUp() {
      if (selectedIndex > 0) {
        selectedIndex--;
      }
    }
    
    void navigateDown() {
      if (currentMenu->childCount > 0 && selectedIndex < currentMenu->childCount - 1) {
        selectedIndex++;
      }
    }

    void enter() {
    if (currentMenu->childCount == 0 || selectedIndex >= currentMenu->childCount)
        return;

    MenuItem* selected = currentMenu->childAt(selectedIndex);

    if (selected->callback != nullptr) {
        selected->callback();
        return;  // <-- esto evita entrar al hijo
    }

    if (selected->childCount > 0 && menuDepth < MAX_MENU_DEPTH - 1) {
        menuStack[++menuDepth] = selected;
        currentMenu = selected;
        selectedIndex = 0;
    }
}

    
    
    MenuItem* getCurrentItem() {
      if (currentMenu->childCount > 0) {
        return currentMenu->childAt(selectedIndex);
      }
      return nullptr;
    }

    
    
    MenuItem* findById(uint16_t id) {
      return findByIdRecursive(root, id);
    }
    
    
    
    void goToId(uint16_t id) {
      MenuItem* item = findById(id);
      if (item == nullptr) return;
      
      // Limpiar el stack
      menuDepth = 0;
      
      // Construir el path desde root hasta el item
      MenuItem* path[MAX_MENU_DEPTH];
      int pathLength = 0;
      
      // Construir el path hacia atrás (desde item hacia root)
      MenuItem* current = item;
      while (current != nullptr) {
        path[pathLength++] = current;
        current = current->parent;
      }
      
      // Ahora path[pathLength-1] es root, path[0] es item
      // Invertir para tener root -> ... -> item
      for (int i = pathLength - 1; i >= 0; i--) {
        menuStack[menuDepth++] = path[i];
      }
      
      // Ajustar menuDepth: debe apuntar al menú actual, no al siguiente slot
      menuDepth--;

      // 🔧 NUEVO: si el item tiene callback, no entramos al submenú
      if (item->callback != nullptr) {
          // Establecer el padre como actual
          currentMenu = item->parent;
          selectedIndex = 0;

          // Encontrar el índice del item en su padre
          int8_t idx = indexOfChild(currentMenu, item);
          if (idx >= 0) selectedIndex = idx;

          // Ajustar menuDepth para apuntar al padre
          if (menuDepth > 0) {
              menuDepth--;
          }
      } else if (item->childCount > 0) {
          // Es un menú sin callback - entramos
          currentMenu = item;
          selectedIndex = 0;
      } else {
          // Es una hoja sin callback - seleccionar el padre
          currentMenu = item->parent;
          selectedIndex = 0;

          int8_t idx = indexOfChild(currentMenu, item);
          if (idx >= 0) selectedIndex = idx;

          if (menuDepth > 0) {
              menuDepth--;
          }
      }
    }
    

    
  private:
    MenuItem* findByIdRecursive(MenuItem* current, uint16_t id) {
      if (current->id == id) {
        return current;
      }
      
      for (MenuItem* c = current->firstChild; c != nullptr; c = c->nextSibling) {
        MenuItem* found = findByIdRecursive(c, id);
        if (found != nullptr) {
          return found;
        }
      }
      
      return nullptr;
    }
};

MenuSystem menu;

void syncAllBanksUSB(bool replaceAll = true);
void verifyTableIntegrity();
void importAllSamplesFromSD();
bool saveAudioTable();
void cleanOrphanedRawFiles();

FLASHMEM
void accessUsbStorage()
{
    syncAllBanksUSB(true);
    verifyTableIntegrity();
    cleanOrphanedRawFiles();
    saveAudioTable();
}

FLASHMEM
void addFromUSB()
{
    syncAllBanksUSB(false);
    verifyTableIntegrity();
    cleanOrphanedRawFiles();
    saveAudioTable();
}

FLASHMEM void updateSamples()
{
  printProgressDialog("Updating Samples ...............", "", 0, 0);
  importAllSamplesFromSD();
  verifyTableIntegrity();
  cleanOrphanedRawFiles();
  saveAudioTable();
}

void freeze();
void prepareCalOut();
void makeItSpecial();

// DEVICE CONFIG: sus líneas, en orden. initMenu() crea el menú con esta tabla y refreshDeviceConfigItems() (UI.h)
// la usa para devolver cada línea a su sitio al ocultar o mostrar las que dependen del device: para añadir o
// mover una línea, solo se toca aquí.
struct MenuLineDef { char title[MAX_TITLE_LENGTH]; uint16_t id; bool special; MenuLineKind kind; };
PROGMEM static const MenuLineDef deviceConfigLines[] = {
  {"Select Device", DEVICE_ADD, true, MENU_LINE_OPENS},
  {"Select FX", DEVICE_FX_ADD, true, MENU_LINE_OPENS},
  {"Gain", TRACK_GAIN, false, MENU_LINE_PLAIN},
  {"Sample Pool", SAMPLE_LOADER, true, MENU_LINE_PLAIN},     // con hijo: Samples on SD (initMenu)
  {"Wavetable", WAVETABLE_LOAD, true, MENU_LINE_OPENS},
};
const uint8_t DEVICE_CONFIG_LINES = sizeof(deviceConfigLines) / sizeof(deviceConfigLines[0]);
void computerLink();

FLASHMEM void editMainScale()
{
  specialUi = true;
  setMenu(SCALE_EDITOR, true);
}

FLASHMEM void editAuxScale()
{
  specialUi = true;
  setMenu(SCALE_EDITOR_2, true);
}

FLASHMEM
void askClearLane()
{
  printMsg("Clear lane?", true, false, DIALOG_CRITICAL);
}

FLASHMEM
void askClearLanes()
{
  printMsg("Clear all lanes?", true, false, DIALOG_CRITICAL);
}

FLASHMEM
void askCopyToAllScn()
{
  printMsg("Copy this scene to all scenes?", true, false, DIALOG_CRITICAL);
}

FLASHMEM
void askCopyTrackToAllScn()
{
  printMsg("Copy this track to all scenes?", true, false, DIALOG_CRITICAL);
}

FLASHMEM
void askInitProject()
{
  printMsg("Init project?", true, false, DIALOG_CRITICAL);
}

FLASHMEM
void askFreeze()
{
  printMsg("This will interrupt the audio, continue?", true, false, DIALOG_CRITICAL);
}

FLASHMEM
void askPrepareCalOut()
{
  printMsg("Are you sure? this will destroy the project", true, false, DIALOG_CRITICAL);
}

FLASHMEM void askDuplicateTrack()
{
  if(selTrack >= MAX_TRACKS - 1) // no hay track siguiente donde copiar
  {
    printMsg("Can't duplicate track 16", false);
    return;
  }
  char msg[52];
  snprintf(msg, sizeof(msg), "Duplicate track?\nWill overwrite track %d", selTrack + 2); // el track siguiente, contando desde 1
  printMsg(msg, true, false, DIALOG_CRITICAL);
}

FLASHMEM void askCalIn()
{
  printMsg("Remove all cables from the CV inputs", true, false, DIALOG_TEST);
}

FLASHMEM void askAutoTest()
{
  printMsg("Start Hardware Test?", true, false, DIALOG_TEST);
}

FLASHMEM
void halfTempo()
{
  // sin mensaje si no cabe o ya está pedido para el próximo compás
  if(seq.canTempoX(true) == false || todoList == TODO_HALF_TEMPO) return;
  if(seq.playIng == false)
  seq.applyTempoX(true);
  else
  todoList = TODO_HALF_TEMPO;

  printMsg("Half tempo", false);
}

FLASHMEM
void doubleTempo()
{
  if(seq.canTempoX(false) == false || todoList == TODO_DOUBLE_TEMPO) return;
  if(seq.playIng == false)
  seq.applyTempoX(false);
  else
  todoList = TODO_DOUBLE_TEMPO;

  printMsg("Double tempo", false);
}

FLASHMEM
void makeBackup()
{
  printMsg("Backup files to USB?", true);
}

FLASHMEM void askAddFromUsb()
{
  printMsg("Add Samples from USB?", true);
}
FLASHMEM void askReplaceFromUsb()
{
  printMsg("Replace Samples from USB?", true, false, DIALOG_CRITICAL);
}
FLASHMEM void askUpdateFromSd()
{
  printMsg("Update Sample Library?", true);
}

FLASHMEM
void restoreBackup()
{
  printMsg("Restore files from USB?", true, false, DIALOG_CRITICAL);
}

FLASHMEM
void startMidiMonitor()
{
  makeItSpecial();
  setMidiMonitor(true);
}

FLASHMEM
void startTuner()
{
  makeItSpecial();
  setTuner(true);
}

FLASHMEM
void startScope()
{
  makeItSpecial();
  setScope(true);
}

FLASHMEM
void enterMenu()
{
  selMenuControllerOld = selMenuController;
  selMenuController = selMenu;
}

FLASHMEM
void enterAndMake()
{
  selMenuControllerOld = selMenuController;
  selMenuController = selMenu;
  makeItSpecial();
}

FLASHMEM
void linkScene()
{
  uint8_t sceneLane = assignMasterLane(THIS_PATTERN_LANE, seq.actPatt[MASTER_TRACK], LINK_SCENE_PARAM);
  if(sceneLane < MAX_MOD_LANES) 
  {
    backupSystem.autoBackup(BACKUP_MASTER_TRACK, selTrack, seq.actPatt[MASTER_TRACK], selPart);
    if(pat[seq.actPatt[MASTER_TRACK]].master.step[0].lanes[sceneLane] != selScene)
      pat[seq.actPatt[MASTER_TRACK]].master.step[0].lanes[sceneLane] = selScene;
    else
      pat[seq.actPatt[MASTER_TRACK]].master.step[0].lanes[sceneLane] = USE_STORED_VALUE;
  }
  else
  {
    printMsg("No free lanes", false);
  }

}

RELATED_TO(AUDIO_USAGE)
FLASHMEM
void printCpu()
{
  tft.fillRect(0, 0, 160, 128, Black);
  // la de siempre (printHeader acaba en Arial_10); con un aviso en la cabecera sale antes con
  // Arial_12_Bold y las 8 líneas pisarían la barra de abajo
  tft.setFont(Arial_10);
  tft.setCursor(0, 4); // un poco más abajo: arriba está la barra de progreso
  tft.setTextColor(Green);

  tft.print("Firmware Version ");
  tft.println(firmwareVersion / 100.0f);

  float cpu = AudioProcessorUsage();
  if(cpu > 85.0f) tft.setTextColor(Red);
  tft.print("Current CPU: ");
  tft.println(cpu);
  tft.setTextColor(Green);
  
  float maxCpu = AudioProcessorUsageMax();
  if(maxCpu == 100.0) tft.setTextColor(Red);
  tft.print("Max CPU: ");
  tft.println(maxCpu);
  tft.setTextColor(Green);

  float temp = tempmonGetTemp();
  if(temp >= 90.0f) tft.setTextColor(Red);
  tft.print("CPU temp: ");
  tft.println(temp);
  tft.setTextColor(Green);
  
  uint16_t mem = AudioMemoryUsage();
  if(mem > TUKRA_AUDIO_MEMORY - 10) tft.setTextColor(Red);
  tft.print("Current memory: ");
  tft.println(mem);
  tft.setTextColor(Green);

  uint16_t maxMem = AudioMemoryUsageMax();
  if(maxMem == TUKRA_AUDIO_MEMORY) tft.setTextColor(Red);
  // máximo y total en una línea: así caben las 7 encima de la barra de abajo
  tft.print("Max memory: ");
  tft.print(maxMem);
  tft.print(" / ");
  tft.println(TUKRA_AUDIO_MEMORY);
  tft.setTextColor(Green);

  // SD desde el arranque, en una línea: slow = lecturas atascadas (aviso SD TOO SLOW; si sube,
  // cambiar la tarjeta); cut = bloques de audio con hueco en los SD SAMPLER (experimental: la tarjeta va
  // bien pero el buffer no se rellenó a tiempo y sonó silencio). Solo con SD_PERF_STATS (main.cpp)
#ifdef SD_PERF_STATS
  tft.print("SD slow: ");
  if(sdStallCount > 0) tft.setTextColor(Red);
  tft.print(sdStallCount);
  tft.setTextColor(Green);
  tft.print("  cut: ");
  uint16_t cuts = AudioPlaySdResmp::underruns;
  if(cuts > 0) tft.setTextColor(Red);
  tft.println(cuts);
  tft.setTextColor(Green);
#endif

  // abajo, como sus encoders (como en el MIDI Monitor y el afinador): el clic de los dos de la
  // izquierda resetea Max CPU y el de los dos de la derecha Max memory
  tft.drawFastHLine(0, 111, 160, DarkGrey);
  tft.drawFastVLine(79, 112, 14, DarkGrey);
  tft.setFont(Arial_10);
  tft.setTextColor(LightGrey);
  tft.setCursor(40, 119, true);
  tft.print("RST.CPU");
  tft.setCursor(120, 119, true);
  tft.print("RST.MEM");
}

FLASHMEM
void initMenu()
{
  MenuItem* root = menu.getRoot();

  // GLOBAL_MENU
  MenuItem* menuConfig = new MenuItem("CONFIG", CONFIG_MENU);
  root->addChild(menuConfig);
  MenuItem* menuOptions = new MenuItem("GLOBAL CONFIG", OPTIONS);
  menuConfig->addChild(menuOptions);
  
  menuOptions->addChild(new MenuItem("Synced Mutes", SYNCH_MUTES));
  menuOptions->addChild(new MenuItem("Track Follow", FOLLOW_ON_TRACK_CHANGE));
  menuOptions->addChild(new MenuItem("MIDI TRS Thru", MIDI_TRS_THRU));
  menuOptions->addChild(new MenuItem("MIDI Perform", MIDI_PERFORM));
  menuOptions->addChild(new MenuItem("MIDI Edit", MIDI_PERFORM_EDIT));
  menuOptions->addChild(new MenuItem("Chords MIDI In", CHORDS_MIDI_CHANNEL));
  menuOptions->addChild(new MenuItem("Chord In Offset", CHORDS_LIVE_OFFSET));
  menuOptions->addChild(new MenuItem("RGB Brightness", CONTROLLER_LED_BRIGHTNESS));
  menuOptions->addChild(new MenuItem("Accidentals", ACCIDENTALS_DISPLAY));
  menuOptions->addChild(new MenuItem("Global Pitch", GLOBAL_PITCH));
  menuOptions->addChild(new MenuItem("CPU Mode", CPU_OVERCLOCK));
  menuOptions->addChild(new MenuItem("Quantize REC", QUANTIZE_RECORD_TO_GRID));
  menuOptions->addChild(new MenuItem("Def.Euclidean", EUCLID_DEFAULT));
  menuOptions->addChild(new MenuItem("UI Theme", UI_THEME));
  
  // SAMPLES & FILES: en CONFIG, justo despues de GLOBAL CONFIG
  MenuItem* menuSampleLibrary = new MenuItem("SAMPLES & FILES", SAMPLE_LIBRARY);
  menuConfig->addChild(menuSampleLibrary);
  menuSampleLibrary->addChild(new MenuItem("Samples on SD", SAMPLES_ON_MICROSD, makeItSpecial, MENU_LINE_OPENS));
  menuSampleLibrary->addChild(new MenuItem("Add from USB", ADD_SAMPLES_USB, askAddFromUsb, MENU_LINE_ASK));
  menuSampleLibrary->addChild(new MenuItem("Replace from USB", IMPORT_SAMPLES, askReplaceFromUsb, MENU_LINE_ASK));
  menuSampleLibrary->addChild(new MenuItem("Update from SD", UPDATE_SAMPLES, askUpdateFromSd, MENU_LINE_ASK));
  menuSampleLibrary->addChild(new MenuItem("Computer Link", COMPUTER_LINK, computerLink, MENU_LINE_RUN));
  menuSampleLibrary->addChild(new MenuItem("Backup to USB", MAKE_BACKUP, makeBackup, MENU_LINE_ASK));
  menuSampleLibrary->addChild(new MenuItem("Restore from USB", RESTORE_BACKUP, restoreBackup, MENU_LINE_ASK));

  // UTILITIES (menuGlobal):
  MenuItem* menuGlobal = new MenuItem("UTILITIES", GLOBAL_MENU);
  menuConfig->addChild(menuGlobal);
  menuGlobal->addChild(new MenuItem("MIDI Monitor", MIDI_MONITOR, startMidiMonitor, MENU_LINE_OPENS));
  menuGlobal->addChild(new MenuItem("System Info", AUDIO_USAGE, makeItSpecial, MENU_LINE_OPENS));

  MenuItem* menuCvInCal = new MenuItem("CV In Monitor", CV_IN_CALIBRATION, makeItSpecial, MENU_LINE_OPENS);
  menuGlobal->addChild(menuCvInCal);
  menuGlobal->addChild(new MenuItem("Scale Editor", SCALE_EDITOR, makeItSpecial, MENU_LINE_OPENS));
  root->addChild(new MenuItem("Scale II Editor", SCALE_EDITOR_2, makeItSpecial));
  if(showDangerZone == true)
  {
    MenuItem* menuTest = new MenuItem("Test & Calibrate", TEST_AND_CALIBRATION);
    menuGlobal->addChild(menuTest);
    menuTest->addChild(new MenuItem("CV Out Calibration", CV_OUT_CALIBRATION, askPrepareCalOut, MENU_LINE_ASK));
    menuTest->addChild (new MenuItem("CV In Offset", CV_IN_CALIBRATION_2, askCalIn, MENU_LINE_ASK));
    menuTest->addChild(new MenuItem("Test SD Card Speed", SD_CARD_TESTER, []() { utilSdCardTest(); }, MENU_LINE_RUN));
    menuTest->addChild(new MenuItem("Test SD Max Voices", SD_CARD_TESTER_2, utilSdVoiceTest, MENU_LINE_RUN));
    menuTest->addChild(new MenuItem("MidiThingy Config", MIDI_THING_CONFIGURATOR, makeItSpecial, MENU_LINE_OPENS));
    menuTest->addChild(new MenuItem("Hardware Test", AUTOTEST_MENU, askAutoTest, MENU_LINE_ASK));
    menuTest->addChild(new MenuItem("Save Settings", SAVE_OPTIONS, saveEeprom, MENU_LINE_RUN));// ESTO PUEDE QUITARSE
  }
  // Tuner y Scope, siempre al final de UTILITIES
  menuGlobal->addChild(new MenuItem("Tuner", TUNER_MENU, startTuner, MENU_LINE_OPENS));
  menuGlobal->addChild(new MenuItem("Scope", SCOPE_MENU, startScope, MENU_LINE_OPENS));
  
  MenuItem* menuProjectConfig = new MenuItem("PROJECT CONFIG", PROJECT_CONFIG);
  menuConfig->addChild(menuProjectConfig);
  menuProjectConfig->addChild(new MenuItem("Routing", ROUTING_MATRIX, makeItSpecial, MENU_LINE_OPENS));
  menuProjectConfig->addChild(new MenuItem("Key", PROJECT_KEY));
  menuProjectConfig->addChild(new MenuItem("Scale I", PROJECT_SCALE, editMainScale, MENU_LINE_OPENS));
  menuProjectConfig->addChild(new MenuItem("Scale II", PROJECT_SCALE_2, editAuxScale, MENU_LINE_OPENS));
  menuProjectConfig->addChild(new MenuItem("Chords", CHORDS_MODE));
  menuProjectConfig->addChild(new MenuItem("Slide", SLIDE_MODE));
  menuProjectConfig->addChild(new MenuItem("Euclidean", EUCLID_MODE));

  // PROJECT_MENU
  MenuItem* menuProject = new MenuItem("PROJECT", PROJECT_MENU);
  root->addChild(menuProject);
  menuProject->addChild(new MenuItem("LOAD", LOAD_PROJECT, makeItSpecial, MENU_LINE_OPENS));
  menuProject->addChild(new MenuItem("SAVE", SAVE_PROJECT, makeItSpecial, MENU_LINE_OPENS));
  menuProject->addChild(new MenuItem("NEW PROJECT", CLEAR_PROJECT, askInitProject, MENU_LINE_ASK));
  menuProject->addChild(new MenuItem("LOAD AS TEMPLATE", LOAD_TEMPLATE, makeItSpecial, MENU_LINE_OPENS));
  menuProject->addChild(new MenuItem("DELETE PROJECT", ERASE_PROJECT, makeItSpecial, MENU_LINE_OPENS));
  menuProject->addChild(new MenuItem("EDIT NAME", PROJECT_NAME, makeItSpecial, MENU_LINE_OPENS));

  // necesitamos de jarlo aunque no esté en project:
  root->addChild(new MenuItem("CHORDS TRACK", CHORDS_TRACK, enterAndMake, MENU_LINE_OPENS));
  // segunda página de TRACK: solo se mira, el controller sigue como estaba
  root->addChild(new MenuItem("ALL TRACKS", ALL_TRACKS_VIEW, makeItSpecial, MENU_LINE_OPENS));

  MenuItem* menuSeq = new MenuItem("PATTERNS / PARTS", SEQUENCER_MENU);
  menuProject->addChild(menuSeq);
  // Pattern and Part Select menus
  menuSeq->addChild(new MenuItem("Pattern", PATTERN_SELECT_MENU));
  menuSeq->addChild(new MenuItem("Pattern Reset", MASTER_RESET));
  menuSeq->addChild(new MenuItem("Link to Scene", LINK_TO_SCENE, linkScene, MENU_LINE_RUN));
  menuSeq->addChild(new MenuItem("Part Select", PART_SELECT_MENU_NO_EDIT));
  menuSeq->addChild(new MenuItem("Part Mode", PART_PLAY_MODE));
  menuSeq->addChild(new MenuItem("Edit Part", PART_SELECT_MENU, makeItSpecial, MENU_LINE_OPENS));

  // SCENE_MENU
  MenuItem* menuScene = new MenuItem("SCENE", SCENE_MENU);
  root->addChild(menuScene);
  menuScene->addChild(new MenuItem("SCENE NUMBER", SCENE_NUMBER));
  menuScene->addChild(new MenuItem("LINK PATTERN", LINK_SCENE_TO_PATTERN, linkScene, MENU_LINE_RUN));
  menuScene->addChild(new MenuItem("COPY SCENE TO ALL", COPY_TO_ALL_SCENES, askCopyToAllScn, MENU_LINE_ASK));
  menuScene->addChild(new MenuItem("COPY TRACK TO ALL", COPY_TRACK_TO_ALL_SCENES, askCopyTrackToAllScn, MENU_LINE_ASK));

  // TEMPO_MENU
  MenuItem* menuTempo = new MenuItem("TEMPO", TEMPO_MENU);
  root->addChild(menuTempo);
  menuTempo->addChild(new MenuItem("TEMPO", PROJECT_TEMPO));
  MenuItem* menuTapTempo = new MenuItem("TAP-FINE", TAP_TEMPO);
  menuTempo->addChild(menuTapTempo);
  menuTempo->addChild(new MenuItem("TEMPO /2", HALF_TEMPO, halfTempo));
  menuTempo->addChild(new MenuItem("TEMPO X2", DOUBLE_TEMPO, doubleTempo));
  menuTempo->addChild(new MenuItem("HALF/DOUB", TEMPO_X));
  menuTempo->addChild(new MenuItem("SHUFFLE", SHUFFLE_AMOUNT));
  
  // TEMPO_CONFIG_MENU
  MenuItem* menuTempoConfig = new MenuItem("TEMPO CONFIG", TEMPO_CONFIG_MENU);
  menuConfig->addChild(menuTempoConfig);
  menuTempoConfig->addChild(new MenuItem("Clock In", CLOCK_IN_SET));
  menuTempoConfig->addChild(new MenuItem("Clock Out", CLOCK_OUT_SET));
  menuTempoConfig->addChild(new MenuItem("Reset In", RESET_IN_SET));
  menuTempoConfig->addChild(new MenuItem("Reset Out", RESET_OUT_SET));
  menuTempoConfig->addChild(new MenuItem("Shuffled Tracks", SHUFFLED_TRACKS, enterMenu));

  // TRACK_MENU
  MenuItem* menuTrack = new MenuItem("TRACK", TRACK_MENU);
  root->addChild(menuTrack);
  menuTrack->addChild(new MenuItem("EUCLIDEAN", EUCLIDEAN));
  menuTrack->addChild(new MenuItem("ROTATION", ROTATION));
  menuTrack->addChild(new MenuItem("PLAY MODE", PLAY_MODE));
  menuTrack->addChild(new MenuItem("SIZE", SIZE));
  menuTrack->addChild(new MenuItem("CLOCK DIV", CLOCK_DIV));
  menuTrack->addChild(new MenuItem("FILL TRACK", FILL_TRACK, fillTrack, MENU_LINE_RUN));
  menuTrack->addChild(new MenuItem("FILL PATTERN", FILL_PATTERN, fillPattern, MENU_LINE_RUN));
  
  menuTrack->addChild(new MenuItem("FREEZE TRACK", FREEZE_TRACK, askFreeze, MENU_LINE_ASK));
  
  // REPEATS - AKA MIDI DELAY
  MenuItem* menuRepeats = new MenuItem("REPEATS", REPEATS_MENU);
  menuTrack->addChild(menuRepeats);
  menuRepeats->addChild(new MenuItem("Enable", REPEATS_BYPASS));
  menuRepeats->addChild(new MenuItem("Repeats", REPEATS_REPEATS));
  menuRepeats->addChild(new MenuItem("Distance", REPEATS_LENGTH));
  menuRepeats->addChild(new MenuItem("Quantize Grid", REPEATS_NO_MICROSTEPS));
  menuRepeats->addChild(new MenuItem("Dist. Offset", REPEATS_LENGTH_OFFSET));
  menuRepeats->addChild(new MenuItem("Vel. Offset", REPEATS_VEL_OFFSET));
  menuRepeats->addChild(new MenuItem("Pitch Offset", REPEATS_NOTE_OFFSET));

  root->addChild(new MenuItem("Mute", MUTE_MENU));
  root->addChild(new MenuItem("Fill", FILL_MENU));

  // STEP_MENU_JON
  MenuItem* menuStepJon = new MenuItem("STEP", STEP_MENU_JON);
  root->addChild(menuStepJon);
  // Note 
  menuStepJon->addChild(new MenuItem("NOTE", NOTE));
  menuStepJon->addChild(new MenuItem("N.RNDM", NOTE_PROB));
  menuStepJon->addChild(new MenuItem("N.RANGE", NOTE_RANGE));
  // Velocity 
  menuStepJon->addChild(new MenuItem("VELOCITY", VELOCITY));
  menuStepJon->addChild(new MenuItem("V.RNDM", VEL_PROB));
  menuStepJon->addChild(new MenuItem("V.RANGE", VEL_RANGE));
  // Length 
  menuStepJon->addChild(new MenuItem("LENGTH", LENGTH));
  menuStepJon->addChild(new MenuItem("L.RNDM", LENGTH_PROB));
  menuStepJon->addChild(new MenuItem("L.RANGE", LENGTH_RANGE));
  // Chance
  menuStepJon->addChild(new MenuItem("CHANCE", STEP_CHANCE));
  menuStepJon->addChild(new MenuItem("S.CHANCE", SLIDE_CHANCE));
  menuStepJon->addChild(new MenuItem("R.CHANCE", ROLL_CHANCE));

  // STEP_MENU
  MenuItem* menuStep = new MenuItem("STEP", STEP_MENU);
  root->addChild(menuStep);
  menuStep->addChild(new MenuItem("STEP", STEP_ON));
  menuStep->addChild(new MenuItem("CHANCE", STEP_CHANCE));
  // Note 
  MenuItem* menuNote = new MenuItem("NOTE", NOTE);
  menuStep->addChild(menuNote);
  menuStep->addChild(new MenuItem("N.RANDOM", NOTE_PROB));
  menuStep->addChild(new MenuItem("N.RANGE", NOTE_RANGE));
  // Velocity 
  MenuItem* menuVelocity = new MenuItem("VELOCITY", VELOCITY);
  menuStep->addChild(menuVelocity);
  menuStep->addChild(new MenuItem("V.RANDOM", VEL_PROB));
  menuStep->addChild(new MenuItem("V.RANGE", VEL_RANGE));
  // Length 
  MenuItem* menuLength = new MenuItem("LENGTH", LENGTH);
  menuStep->addChild(menuLength);
  menuStep->addChild(new MenuItem("L.RANDOM", LENGTH_PROB));
  menuStep->addChild(new MenuItem("L.RANGE", LENGTH_RANGE));
  
  menuStep->addChild(new MenuItem("SLIDE", SLIDE_ON));
  menuStep->addChild(new MenuItem("S.CHANCE", SLIDE_CHANCE));
  menuStep->addChild(new MenuItem("ROLL", ROLL_ON));
  menuStep->addChild(new MenuItem("R.CHANCE", ROLL_CHANCE));
  menuStep->addChild(new MenuItem("MICRO STEPS", MICRO_GRID, makeItSpecial, MENU_LINE_OPENS));
  menuStep->addChild(new MenuItem("TRIPLETS", TRIPLETS, makeItSpecial, MENU_LINE_OPENS));

  // Device Settings submenu
  MenuItem* menuDeviceSettings = new MenuItem("DEVICE CONFIG", DEVICE_SETTINGS);
  menuConfig->addChild(menuDeviceSettings);
  // las líneas, de la tabla deviceConfigLines (arriba)
  for(uint8_t i = 0; i < DEVICE_CONFIG_LINES; i++)
  {
    const MenuLineDef& d = deviceConfigLines[i];
    MenuItem* line = new MenuItem(d.title, d.id, d.special ? makeItSpecial : nullptr, d.kind);
    menuDeviceSettings->addChild(line);
    if(d.id == SAMPLE_LOADER)
      line->addChild(new MenuItem("Samples on SD", SAMPLES_ON_MICROSD_2, makeItSpecial, MENU_LINE_OPENS));
  }
  
  // TRACK_CONFIG_MENU
  MenuItem* menuTrackConfig = new MenuItem("TRACK CONFIG", TRACK_CONFIG_MENU);
  menuConfig->addChild(menuTrackConfig);
  menuTrackConfig->addChild(new MenuItem("Quantize", FOLLOW_PROJECT_SCALE));
  menuTrackConfig->addChild(new MenuItem("Slide", SLIDE_TIME));
  menuTrackConfig->addChild(new MenuItem("MIDI Out", CONNECT_TO_MIDI));

  MenuItem* menuMonitor = new MenuItem("Monitor", MONITOR_MENU);
  menuTrackConfig->addChild(menuMonitor);
  menuMonitor->addChild(new MenuItem("MODE", TRACK_MONITOR_MODE));
  menuMonitor->addChild(new MenuItem("MONITOR", TRACK_MONITOR));
  menuMonitor->addChild(new MenuItem("SOURCE", TRACK_SOURCE));
  menuMonitor->addChild(new MenuItem("SOURCE N", TRACK_SOURCE_INDEX));

  menuTrackConfig->addChild(new MenuItem("Name", DEVICE_NAME, makeItSpecial, MENU_LINE_OPENS));
  menuTrackConfig->addChild(new MenuItem("Move Track", MOVE_TRACK, makeItSpecial, MENU_LINE_OPENS));
  menuTrackConfig->addChild(new MenuItem("Duplicate Track", DUPLICATE_TRACK, askDuplicateTrack, MENU_LINE_ASK));
  menuTrackConfig->addChild(new MenuItem("Load Preset", LOAD_DEVICE_2, makeItSpecial, MENU_LINE_OPENS));
  menuTrackConfig->addChild(new MenuItem("Save Preset", SAVE_DEVICE, makeItSpecial, MENU_LINE_OPENS));

  // LFO_MENU
  MenuItem* menuLfo = new MenuItem("LFO", LFO_MENU);
  root->addChild(menuLfo);
  menuLfo->addChild(new MenuItem("SPEED", LFO_FREQUENCY));
  menuLfo->addChild(new MenuItem("WAVE", LFO_WAVEFORM));
  menuLfo->addChild(new MenuItem("AMP", LFO_AMPLITUDE));
  menuLfo->addChild(new MenuItem("OFFSET", LFO_OFFSET));
  menuLfo->addChild(new MenuItem("PHASE", LFO_PHASE));
  menuLfo->addChild(new MenuItem("RANGE", LFO_RANGE));
  menuLfo->addChild(new MenuItem("RESET", LFO_RESET));
  menuLfo->addChild(new MenuItem("ARP", LFO_ARP_MODE));
  menuLfo->addChild(new MenuItem("LFO>NOTE", LFO_TO_NOTE));
  menuLfo->addChild(new MenuItem("INTERVAL", LFO_TO_NOTE_INTERVAL));
  menuLfo->addChild(new MenuItem("LFO>VEL", LFO_TO_VELOCITY));
  menuLfo->addChild(new MenuItem("LFO>LENG", LFO_TO_LENGTH));
  // MACRO_MENU
  MenuItem* menuMacro = new MenuItem("MACROS", MACRO_MENU, makeItSpecial);
  root->addChild(menuMacro);

  // MOD_MENU
  MenuItem* menuMod = new MenuItem("MODULATION", MOD_MENU);
  root->addChild(menuMod);
  menuMod->addChild(new MenuItem("TARGET", MOD_PARAM));
  MenuItem* modSource = new MenuItem("SOURCE", MOD_SOURCE, makeItSpecial);
  menuMod->addChild(new MenuItem("SOURCE N", MOD_SOURCE_INDEX));
  menuMod->addChild(new MenuItem("AMOUNT", MOD_AMOUNT));
  menuMod->addChild(modSource);
  root->addChild(new MenuItem("MOD LIST", MOD_LIST, makeItSpecial));

  MenuItem* plockList = new  MenuItem("PARAMETER LOCKS", MOD_LANE_LIST, makeItSpecial, MENU_LINE_OPENS);
  menuConfig->addChild(plockList);
  MenuItem* setModLaneVal = new MenuItem("P.LOCK LANE", SET_MOD_LANE_VAL);
  root->addChild(setModLaneVal);
  setModLaneVal->addChild(new MenuItem("LANE NUMBER", MOD_LANE_NUMBER));
  setModLaneVal->addChild(new MenuItem("LANE MODE", MOD_LANE_TYPE));
  setModLaneVal->addChild(new MenuItem("PARAMETER", MOD_LANE_PARAM));
  setModLaneVal->addChild(new MenuItem("VALUE", MOD_LANE_VAL));
  setModLaneVal->addChild(new MenuItem("CLEAR LANE", MOD_LANE_CLEAR, askClearLane, MENU_LINE_ASK));
  setModLaneVal->addChild(new MenuItem("CLEAR ALL LANES", MOD_LANE_CLEAR_THIS_PATT, askClearLanes, MENU_LINE_ASK));

  // MIXER_MENU
  MenuItem* menuMixer = new MenuItem("MIXER", MIXER_MENU, makeItSpecial);
  root->addChild(menuMixer);
  // MIXER_CONFIG
  MenuItem* mixerConfig = new MenuItem("MIXER CONFIG", MIXER_CONFIG);
  menuConfig->addChild(mixerConfig);
  mixerConfig->addChild(new MenuItem("Compressor", ENABLE_COMP));
  mixerConfig->addChild(new MenuItem("Limiter", ENABLE_LIMITER));
  mixerConfig->addChild(new MenuItem("Limiter Gain", LIMITER_GAIN));
  mixerConfig->addChild(new MenuItem("Delay", DELAY_MODE));
  mixerConfig->addChild(new MenuItem("Delay Time", DELAY_CONTROL_MODE));
  mixerConfig->addChild(new MenuItem("Reverb", REVERB_MODE));
  mixerConfig->addChild(new MenuItem("FX Pan", INVERT_FX_PAN));

  // FX SEND MENU:
  MenuItem* menuFx = new MenuItem("MIXER SETTINGS", FX_SEND_MENU);
  root->addChild(menuFx);

  menuFx->addChild(new MenuItem("THRESHOLD", COMP_THRESHOLD));
  menuFx->addChild(new MenuItem("RATIO", COMP_RATIO));
  menuFx->addChild(new MenuItem("ATTACK", COMP_ATTACK));
  menuFx->addChild(new MenuItem("RELEASE", COMP_DECAY));

  menuFx->addChild(new MenuItem("TIME", REVERB_TIME));
  menuFx->addChild(new MenuItem("PREDELAY", REVERB_PREDELAY));
  menuFx->addChild(new MenuItem("H.DAMP", REVERB_LP));
  menuFx->addChild(new MenuItem("L.DAMP", DELAY_TO_REVERB));

  menuFx->addChild(new MenuItem("TIME", DELAY_TIME));
  menuFx->addChild(new MenuItem("FEEDBACK", DELAY_FEEDBACK));
  menuFx->addChild(new MenuItem("HP", DELAY_HP));
  menuFx->addChild(new MenuItem("LP", DELAY_LP));

  // DEVICE_MENU
  MenuItem* menuDevice = new MenuItem("DEVICE", DEVICE_MENU, makeItSpecial);
  root->addChild(menuDevice);
}


const uint8_t MAX_CLUSTER_PAGES = 3; // 4 ANTES PERO NO SE USA...

struct ClusterPage
{
  uint8_t menuId[MAX_CLUSTER_PAGES][4] = {
    {DUMB_MENU, DUMB_MENU, DUMB_MENU, DUMB_MENU},
    {DUMB_MENU, DUMB_MENU, DUMB_MENU, DUMB_MENU},
    {DUMB_MENU, DUMB_MENU, DUMB_MENU, DUMB_MENU},
  };
  uint8_t pages = 0;
};

static uint8_t clusterPage;
static bool clusterMode;
static ClusterPage selCluster;

PROGMEM
const ClusterPage lfoCluster = 
{ 
  .menuId = {{LFO_FREQUENCY, LFO_WAVEFORM, LFO_AMPLITUDE, LFO_OFFSET}, 
    {LFO_PHASE, LFO_RANGE, LFO_RESET, LFO_ARP_MODE},
    {LFO_TO_NOTE, LFO_TO_NOTE_INTERVAL, LFO_TO_VELOCITY, LFO_TO_LENGTH}
  },
  .pages = 2
};

PROGMEM
const ClusterPage modCluster =
{ 
  .menuId = {{MOD_PARAM, MOD_AMOUNT, MOD_SOURCE, MOD_SOURCE_INDEX}}
};

PROGMEM
const ClusterPage monitorCluster =
{
  .menuId = {{TRACK_MONITOR_MODE, TRACK_MONITOR, TRACK_SOURCE, TRACK_SOURCE_INDEX}}
};

PROGMEM
const ClusterPage tempoCluster =
{ 
  .menuId = {{PROJECT_TEMPO, TAP_TEMPO, TEMPO_X, SHUFFLE_AMOUNT}}
};

PROGMEM
const ClusterPage mixCluster =
{
  .menuId = {
    {DELAY_TIME, DELAY_FEEDBACK, DELAY_HP, DELAY_LP},
    {REVERB_TIME, REVERB_PREDELAY, DELAY_TO_REVERB, REVERB_LP},
  },
  .pages = 1
};

PROGMEM
const ClusterPage repeatsCluster = 
{ 
  .menuId = {
    {REPEATS_BYPASS, REPEATS_REPEATS, REPEATS_LENGTH, REPEATS_NO_MICROSTEPS}, 
    {REPEATS_LENGTH_OFFSET, REPEATS_VEL_OFFSET, REPEATS_NOTE_OFFSET}
  },
  .pages = 1
};

#endif