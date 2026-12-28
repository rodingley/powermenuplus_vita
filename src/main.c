/*
 * Power Menu Plus
 *
 * Adds Restart to the power-off screen of the PS Vita (hold the power button)
 * and of PlayStation TV, as if it had always been there. Everything on it is
 * Sony's own, taken from the system while it runs:
 * - The button is this screen's own (PlayStation TV's Standby), the same size,
 *   lettering and sound as Power Off's, in the blue of Sony's shared buttons:
 *   one colour on both systems, as green is Standby's on PlayStation TV.
 * - PS Vita: three buttons stand in a column, 24 apart, the way Sony's own
 *   three-button messages do. Sony's box spaces and centres them.
 * - PlayStation TV: Standby and Power Off stay side by side, and Restart is
 *   centred under them. The text about the highlighted button stays below.
 * - The words are the ones Sony uses for restarting in each of the 20 languages.
 * - It fades in with the other two, and pressing it runs SceShell's own
 *   restart: the same steps as Power Off, ending in a restart.
 *
 * On the PS Vita the screen also opens after half a second of holding the power
 * button, not Sony's two, through Sony's own setting for it.
 *
 * At boot it only sets that time and puts one hook in place. ScePaf (Sony's
 * interface library) isn't loaded yet then, and one unresolved import keeps a
 * plugin from starting, so its functions are looked up when the screen first
 * opens.
 * Anything not as expected leaves Sony's screen as it was, with a log line.
 *
 * Updates come from GitHub by themselves, once a boot (updater.cpp).
 *
 * Log: ur0:tai/PowerMenuPlus_log.txt (the boot before: ..._log_prev.txt).
 */

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/registrymgr.h>
#include <stdarg.h>
#include <taihen.h>

#include "paf_call.h"
#include "sony_code.h"
#include "updater.h"

// From SceVshBridge, which SceShell itself uses for both.
int vshSblAimgrIsDolce(void);
int vshPowerSetStandbyButtonPushTime(int microseconds);

#define LOG_PATH "ur0:tai/PowerMenuPlus_log.txt"
#define LOG_PREV "ur0:tai/PowerMenuPlus_log_prev.txt"

// No C runtime in SceShell: what the compiler may call, from the kernel's.
void* memcpy(void* d, const void* s, size_t n) { return sceClibMemcpy(d, s, n); }
void* memset(void* d, int c, size_t n) { return sceClibMemset(d, c, n); }

// Opened and closed for each line: a file left open isn't listed over FTP.
// (updater.cpp uses it too.)
void logLine(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = sceClibVsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(buf) - 2) n = sizeof(buf) - 2;
    buf[n++] = '\n';
    const SceUID fd = sceIoOpen(LOG_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
    if (fd < 0) return;
    sceIoWrite(fd, buf, n);
    sceIoClose(fd);
}

// ── ScePaf, looked up when the screen first opens ──────────────────────────
// NIDs: SHA-1 of the mangled name + "PAF" (ScePaf-RE's .emd files); Show and
// Hide are the two this screen itself calls.

typedef struct Widget Widget;

typedef struct {
    const char* name;
    uint32_t lib, nid;
    uintptr_t fn;
} PafFn;
static PafFn g_paf[] = {
    {"Plugin::Find", 0x4D9A9DD0, 0x004D98CC, 0},
    {"Plugin::CreateWidget", 0x4D9A9DD0, 0x923F763A, 0},
    {"Widget::FindChild", 0x073F8C68, 0x9D304F4A, 0},
    {"Widget::SetAdjust", 0x073F8C68, 0xCCD58ACB, 0},
    {"Widget::SetSize", 0x073F8C68, 0x046AA07D, 0},
    {"Widget::SetPos", 0x073F8C68, 0xE29AB31F, 0},
    {"Widget::ReorderChild", 0x073F8C68, 0x300564A9, 0},
    {"Widget::Hide", 0x073F8C68, 0x4588699E, 0},
    {"Handler::AddEventListener", 0x073F8C68, 0xFB7FE189, 0},
    {"Box::SetLayoutType", 0x073F8C68, 0x7AD706B6, 0},
    {"Box::SetLayoutVars", 0x073F8C68, 0x808221C2, 0},
};
enum {
    PAF_FIND, PAF_CREATE, PAF_FIND_CHILD, PAF_ADJUST, PAF_SIZE, PAF_POS, PAF_REORDER, PAF_HIDE, PAF_LISTEN,
    PAF_LAYOUT_TYPE, PAF_LAYOUT_VARS
};

typedef struct {  // paf::IDParam: an empty string, then the id's hash
    const char* str;
    uint32_t len, alloc, hash;
} ID;
typedef struct {  // paf::wstring
    const uint16_t* str;
    uint32_t len, alloc;
} WStr;

typedef void* (*FindFn)(const char*);
typedef Widget* (*CreateFn)(void* plugin, Widget* parent, const char* type, const ID* name, const ID* style);
typedef Widget* (*FindChildFn)(Widget*, const ID*, int);
typedef int (*AdjustFn)(Widget*, uint32_t, uint32_t, uint32_t);
typedef int (*V4Fn)(Widget*, const float* v4, void* timer, int id, int opt, float delay, void* cb, void* data) SONY_FLOATS;
typedef int (*ReorderFn)(Widget* parent, Widget* child, Widget* sibling);
typedef int (*HideFn)(Widget*, void* timer, int opt, float delay, void* cb) SONY_FLOATS;
typedef float (*TransitionFn)(Widget*, float delay, int atOnce) SONY_FLOATS;
typedef int (*ListenFn)(Widget*, int event, void* listener, int del);
typedef void (*LayoutTypeFn)(Widget* box, int);
typedef void (*LayoutVarsFn)(Widget* box, const void*);
typedef int (*SetStringFn)(Widget*, const WStr*);

static int findPaf(void) {
    static int found;
    if (found) return 1;
    for (unsigned i = 0; i < sizeof(g_paf) / sizeof(g_paf[0]); i++) {
        const int rc = taiGetModuleExportFunc("ScePaf", g_paf[i].lib, g_paf[i].nid, &g_paf[i].fn);
        if (rc < 0 || !g_paf[i].fn) {
            logLine("%s not found (0x%08X)", g_paf[i].name, (unsigned)rc);
            return 0;
        }
    }
    return found = 1;
}

// ── The word ───────────────────────────────────────────────────────────────
// In each language Sony's own word for restarting this system (from its
// messages in common_resource.rco), in the form its Power Off button takes.
// In the order of the Vita's language setting.

static const uint16_t* const kRestart[] = {
    u"再起動する",           // Japanese
    u"Restart",              // English (United States)
    u"Redémarrer",           // French
    u"Reiniciar",            // Spanish
    u"Neu starten",          // German
    u"Riavvia",              // Italian
    u"Opnieuw starten",      // Dutch
    u"Reiniciar",            // Portuguese (Portugal)
    u"Перезапустить",        // Russian
    u"재기동하기",           // Korean
    u"重新啟動",             // Chinese (traditional)
    u"重新启动",             // Chinese (simplified)
    u"Käynnistä uudelleen",  // Finnish
    u"Starta om",            // Swedish
    u"Genstart",             // Danish
    u"Start på nytt",        // Norwegian
    u"Uruchom ponownie",     // Polish
    u"Reiniciar",            // Portuguese (Brazil)
    u"Restart",              // English (United Kingdom)
    u"Yeniden Başlat",       // Turkish
};

// PlayStation TV tells what the highlighted button does. For Restart: two of
// Sony's own sentences (console_info_plugin.rco and reset_plugin.rco).
static const uint16_t* const kAbout[] = {
    u"使用中のすべてのアプリケーションを終了します。\n本機を再起動します。",
    u"The system will close all applications in use.\nThis system will restart.",
    u"Le système va fermer toutes les applications en cours d'utilisation.\nCe système va redémarrer.",
    u"El sistema cerrará todas las aplicaciones en uso.\nEl sistema se reiniciará.",
    u"Das System schließt alle geöffneten Anwendungen.\nDieses System wird neu gestartet.",
    u"Il sistema chiuderà tutte le applicazioni in uso.\nIl sistema verrà riavviato.",
    u"Het systeem zal alle applicaties, die in gebruik zijn, sluiten.\nDit systeem wordt opnieuw gestart.",
    u"O sistema fechará todas as aplicações em utilização.\nEste sistema será reiniciado.",
    u"Система закроет все используемые приложения.\nЭта система перезапустится.",
    u"사용중인 모든 애플리케이션을 종료합니다.\n본 기기를 재기동합니다.",
    u"結束所有使用中的應用程式。\n即將重新啟動本主機。",
    u"将关闭所有使用中的应用程序。\n本主机将重新启动。",
    u"Järjestelmä sulkee kaikki käytössä olevat sovellukset.\nTämä järjestelmä käynnistyy uudelleen.",
    u"Systemet kommer att stänga alla aktiva applikationer.\nDet här systemet startas om.",
    u"Systemet vil lukke alle programmer, der er i brug.\nSystemet genstartes.",
    u"Systemet vil lukke alle programmer som er i bruk.\nDette systemet vil starte på nytt.",
    u"System zamknie wszystkie używane aplikacje.\nSystem zostanie ponownie uruchomiony.",
    u"O sistema fechará todos os aplicativos em uso.\nEsse sistema será reiniciado.",
    u"The system will close all applications in use.\nThis system will restart.",
    u"Sistem, kullanımda olan tüm uygulamaları kapatacak.\nSistem yeniden başlatılacak.",
};
_Static_assert(sizeof(kAbout) == sizeof(kRestart), "one of each for every language");

static int g_lang = 1;

static void setWords(Widget* w, const uint16_t* words) {
    WStr s = {words, 0, 0};
    while (s.str[s.len]) s.len++;
    (*(SetStringFn*)((char*)*(void**)w + 0x11C))(w, &s);  // Widget::SetString
}

// ── The button ─────────────────────────────────────────────────────────────

// Sony's object for the screen: the widgets on it.
typedef struct {
    Widget *page, *powerOff;
    Widget* cancel;                    // the Vita's; empty on PlayStation TV
    Widget *standby, *close, *about;   // PlayStation TV's; empty on a Vita
} Screen;

static SonyCode g_sony;
static tai_hook_ref_t g_openRef;
static Screen* g_screen;

#define PRESSED 0x10000008
#define HIGHLIGHTED 0x40001
#define POWER_OFF_ABOUT 0x544D19AA  // Power Off's own text

// PlayStation TV: Sony's function fades in the new text, but only one of
// Sony's. So it is asked for Power Off's (never the one showing: ours is put
// there first), and ours takes its place before anything is drawn.
static void onHighlight(void) {
    if (!g_screen || !g_screen->about) return;
    setWords(g_screen->about, kAbout[g_lang]);
    ((void (*)(Screen*, uint32_t))g_sony.describe)(g_screen, POWER_OFF_ABOUT);
    setWords(g_screen->about, kAbout[g_lang]);
}

static void onRestart(void) {
    logLine("Restart pressed");
    // As the Power Off button's own code does, with the restart job.
    ((void (*)(uint32_t, uint32_t))g_sony.backRemove)(g_sony.back, 0);
    ((int (*)(int, int))g_sony.restart)(0, 0);
}

// A listener for ScePaf, laid out as paf::ui::EventCBListener but never freed.
// Eight in turn (two a screen): a screen still fading out may let go of its own
// after the next one has opened.
static void listenerFreed(void* self) { (void)self; }
static int listenerDo(void* self, int type, Widget* w, void* event) {
    (void)self, (void)w, (void)event;
    if (type == PRESSED) onRestart();
    if (type == HIGHLIGHTED) onHighlight();
    return 0;
}
static void* listenerFunc(void* self) { (void)self; return NULL; }
static const void* const kListenerClass[4] = {listenerFreed, listenerFreed, listenerDo, listenerFunc};
typedef struct {
    const void* const* cls;
    uint8_t flags;  // killed, deleted by ScePaf: neither
    void* data[2];
} Listener;
static Listener g_listeners[8];

static void listen(Widget* w, int event) {
    static unsigned turn;
    Listener* l = &g_listeners[turn++ % 8];
    l->cls = kListenerClass;
    l->flags = 0;
    ((ListenFn)g_paf[PAF_LISTEN].fn)(w, event, l, 0);
}

#define WORD(w, off) (*(uint32_t*)((char*)(w) + (off)))
#define BYTE(w, off) (*(uint8_t*)((char*)(w) + (off)))

// Sony's ids in power_manage_plugin.rco: the box the buttons are in, and the
// Standby button's look. The new button's own id: any not on the screen.
static const uint32_t kButtonBox = 0x22BCFCA7;
static const uint32_t kStandbyButton = 0xAA8FD8A1;
#define OUR_ID 0x5E57A127

// Sony's blue, from its shared buttons (common_resource.rco 0xAE45AF87): the
// same picture as this button's, in another colour.
static void makeBlue(Widget* b) {
    void* background = (*(void* (**)(Widget*, int))((char*)*(void**)b + 0xF8))(b, 0);  // Widget::GetDrawObj
    if (!background) {
        logLine("Restart has no background");
        return;
    }
    const float blue[4] __attribute__((aligned(16))) = {0, 0.5f, 0.9f, 1};
    (*(void (**)(void*, const float*))((char*)*(void**)background + 0x30))(background, blue);  // DrawObj::SetColor
}

// As Sony's own code hides Power Off, Cancel and Standby when the screen opens:
// marked as not shown (with the usual transition, 0xFF), that transition run
// backwards at once (Widget::DoTransitionReverse_core), then hidden.
static void hide(Widget* w) {
    BYTE(w, 0x196) &= 0x7F;
    BYTE(w, 0x184) = 0xFF;
    (*(TransitionFn*)((char*)*(void**)w + 0x94))(w, 0.0f, 1);
    ((HideFn)g_paf[PAF_HIDE].fn)(w, NULL, 2, 0.0f, NULL);
}

static void move(Widget* w, float y) {
    const float pos[4] __attribute__((aligned(16))) = {0, y, 0, 0};
    ((V4Fn)g_paf[PAF_POS].fn)(w, pos, NULL, 0x10000, 0, 0.0f, NULL, NULL);
}

// The Vita: Restart, Power Off, Cancel from top to bottom.
static void layOutVita(Screen* s, Widget* box) {
    // A column only sets how high each button is: across, it keeps their own
    // places, and Sony's file has these two 190 either side of the middle.
    move(s->powerOff, 0);
    move(s->cancel, 0);
    ((ReorderFn)g_paf[PAF_REORDER].fn)(box, s->powerOff, NULL);  // each moved to the end
    ((ReorderFn)g_paf[PAF_REORDER].fn)(box, s->cancel, NULL);
    uint32_t vars[18] __attribute__((aligned(16)));  // Box::LayoutVars
    memcpy(vars, (char*)box + 0x2D8, sizeof(vars));
    const float space = 24;
    memcpy(&vars[9], &space, 4);
    ((LayoutVarsFn)g_paf[PAF_LAYOUT_VARS].fn)(box, vars);
    ((LayoutTypeFn)g_paf[PAF_LAYOUT_TYPE].fn)(box, 1 /* a column */);
}

// PlayStation TV: Sony's two buttons (at 86) and its text (at -3) open up by one
// button and the 24 between them, half each way, and Restart goes in the middle.
static void layOutTv(Screen* s, Widget* box, Widget* b) {
    const float row = 92 + 24;
    move(box, 86 + row / 2);
    move(b, 86 - row / 2);
    move(s->about, -3 - row / 2);
}

static void addRestart(Screen* s) {
    const int vita = s->powerOff && s->cancel && !s->standby;
    const int tv = s->powerOff && !s->cancel && s->standby && s->about;
    if (!vita && !tv) {
        logLine("Not a power-off screen it knows, left as it is");
        return;
    }
    if (!findPaf()) return;
    const ID boxId = {"", 0, 0, kButtonBox}, style = {"", 0, 0, kStandbyButton}, name = {"", 0, 0, OUR_ID};
    void* plugin = ((FindFn)g_paf[PAF_FIND].fn)("power_manage_plugin");
    Widget* box = ((FindChildFn)g_paf[PAF_FIND_CHILD].fn)(s->page, &boxId, 0);
    // On PlayStation TV beside the box, not in it: the box is Sony's row of two.
    Widget* parent = tv ? s->page : box;
    Widget* b = plugin && box ? ((CreateFn)g_paf[PAF_CREATE].fn)(plugin, parent, "button", &name, &style) : NULL;
    if (!b) {
        logLine("Restart not added (plugin %p, box %p)", plugin, box);
        return;
    }

    const float size[4] __attribute__((aligned(16))) = {340, 92, 0, 0};  // as the other two
    ((AdjustFn)g_paf[PAF_ADJUST].fn)(b, 0, 0, 0);
    ((V4Fn)g_paf[PAF_SIZE].fn)(b, size, NULL, 0x10004, 0, 0.0f, NULL, NULL);

    int lang = 1;
    const int rc = sceRegMgrGetKeyInt("/CONFIG/SYSTEM", "language", &lang);
    if (rc < 0 || lang < 0 || lang >= (int)(sizeof(kRestart) / sizeof(kRestart[0]))) lang = 1;
    g_lang = lang;
    setWords(b, kRestart[lang]);
    makeBlue(b);

    // Power Off's sound, which Standby's is too (the same one in Sony's file).
    BYTE(b, 0x277) = BYTE(s->powerOff, 0x277);
    WORD(b, 0x278) = WORD(s->powerOff, 0x278);
    listen(b, PRESSED);

    // Hidden until Sony's own code fades the buttons in together: it does so
    // for Power Off, Cancel and Standby, and the one this system doesn't have
    // leaves its place to Restart.
    hide(b);
    g_screen = s;
    if (tv) {
        s->cancel = b;
        listen(b, HIGHLIGHTED);
        layOutTv(s, box, b);
    } else {
        s->standby = b;
        layOutVita(s, box);
    }
    logLine("Restart added (%s, language %d, 0x%X)", tv ? "PlayStation TV" : "PS Vita", lang, (unsigned)rc);
}

static void openHook(Screen* s) {
    const int wasOpen = s->page != NULL;
    TAI_CONTINUE(void, g_openRef, s);
    if (!wasOpen && s->page) addRestart(s);
}

// ── Starting up ────────────────────────────────────────────────────────────

static uint16_t half(const uint8_t* p) { return *(const uint16_t*)p; }

static void hookScreen(void) {
    tai_module_info_t ti;
    memset(&ti, 0, sizeof(ti));
    ti.size = sizeof(ti);
    if (taiGetModuleInfo("SceShell", &ti) < 0) return;
    uint32_t off = 0;
    for (unsigned i = 0; i < sizeof(kFw) / sizeof(kFw[0]); i++)
        if (kFw[i].nid == ti.module_nid) off = kFw[i].open;
    SceKernelModuleInfo mi;
    memset(&mi, 0, sizeof(mi));
    mi.size = sizeof(mi);
    if (!off || sceKernelGetModuleInfo(ti.modid, &mi) < 0) {
        logLine("SceShell 0x%08X: firmware not supported", (unsigned)ti.module_nid);
        return;
    }
    const SonyText text = {mi.segments[0].vaddr, (uint32_t)mi.segments[0].vaddr, mi.segments[0].memsz};
    const uint8_t* fn = text.text + off;
    const uint16_t h0 = half(fn), h1 = half(fn + 2), b0 = half(fn + 0x4FC), b1 = half(fn + 0x4FE);
    const int start = h0 == 0xE92D && (h1 & 0x4000);
    const int call = (b0 & 0xF800) == 0xF000 && (b1 & 0xC000) == 0xC000;
    const int step = start && call ? sonyFind(&text, off, &g_sony) : -1;
    if (step) {
        logLine("SceShell 0x%08X: not as expected (step %d), nothing changed", (unsigned)ti.module_nid, step);
        return;
    }
    const SceUID uid = taiHookFunctionOffset(&g_openRef, ti.modid, 0, off, 1, openHook);
    logLine("SceShell 0x%08X: %s (0x%08X)", (unsigned)ti.module_nid, uid < 0 ? "not hooked" : "ready", (unsigned)uid);
}

// How long the power button is held before the screen opens: half a second, as
// Quick Menu Plus has for the PS button, instead of Sony's two. The Vita keeps
// it until it restarts. Not on PlayStation TV: holding its power button turns
// it off at once, without this screen.
#define HOLD_TIME 500000  // microseconds

static void shortenHold(void) {
    if (vshSblAimgrIsDolce()) return;
    logLine("Power button held for %d ms (0x%X)", HOLD_TIME / 1000, (unsigned)vshPowerSetStandbyButtonPushTime(HOLD_TIME));
}

int module_start(SceSize args, const void* argp) {
    (void)args, (void)argp;
    sceIoRemove(LOG_PREV);
    sceIoRename(LOG_PATH, LOG_PREV);
    logLine("Power Menu Plus " PMP_VERSION);
    hookScreen();
    shortenHold();
    startUpdateCheck();
    return SCE_KERNEL_START_SUCCESS;
}

// Never unloaded: SceShell's plugins stay until the Vita restarts.
int module_stop(SceSize args, const void* argp) {
    (void)args, (void)argp;
    return SCE_KERNEL_STOP_SUCCESS;
}
