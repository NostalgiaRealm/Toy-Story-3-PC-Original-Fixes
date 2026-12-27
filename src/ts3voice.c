/*
 * Toy Story 3 PC Original Fixes (formerly: Toy Story 3 Voice Volume)
 * Mod for Toy Story 3: The Video Game (PC, 2010). The file names keep
 * "TS3VoiceVolume", so that updates replace the old mod and TS3Settings finds it.
 *
 * Adds a "Voice Volume" slider under Music Volume / Sound Effect Volume in
 * Options > Sound Settings, using the game's own slider widget.
 *
 *  - Voice slider drives only the FMOD "sfx/dialog" category (all voice lines).
 *  - Sound Effect slider no longer also scales the voices (the original game
 *    applied it up to three times to dialogue: parent category, dialog
 *    category and per-line volume).
 *  - Voice slider range 0..100% = 0..1.667x the original full voice level;
 *    the default 75% position = 1.25x (original voice level +25%).
 *  - New default Music / Sound Effect volume = 75% (was 100%); existing saves
 *    that still have the old 100%/100% defaults are lowered to 75% once.
 *  - Toy Box sound fix: loads the sound banks that the PC world list leaves
 *    out for the Haunted House, Space and Glen areas (Lightning Rod, ghosts,
 *    ambience, ...).
 *  - Flicker fix: moves the scene camera's near plane from 0.1 to 0.4, so
 *    close surfaces on characters stop flickering far from the world origin.
 *  - Frame rate: removes the 50 fps limit and corrects falling, the mouse
 *    camera and the aiming camera, which depended on it.
 *  - Display: offers every mode of the monitor (the game only knows 15 sizes
 *    up to 1600x900 and shows 8), at the desktop's refresh rate instead of
 *    75/60 Hz, and starts at the desktop resolution.
 *  - Gamepad: moves the cursor on the title and profile screens, where the
 *    game only listens to the mouse.
 *  - Stutter: the main thread may use every processor core, not only the first.
 *  - Save folder: works when the user name has characters outside the Windows
 *    code page, or when the Documents folder does not exist.
 *
 * Loaded as an .asi plugin by Ultimate ASI Loader (dinput8.dll).
 * Target: Game-TS3.exe 1.0 (PE timestamp 0x4BF5052D). Every patch site is
 * byte-verified first; on any mismatch the mod patches nothing and logs why.
 *
 * Build: i686-w64-mingw32-gcc (see build.sh)
 */
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <d3d9.h>
#include <xinput.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#define MOD_VERSION "1.4.0"
#define VOICE_KEY   "TS3VV_Scn_VoiceVolume"
#define VOICE_MAX   (5.0f / 3.0f)   /* slider 100% -> 1.667x, 75% -> 1.25x */
#define FPS_MAX     500              /* see "Frame rate" below            */
#define NEW_DEFAULT 0.75f           /* new default Music / SFX level       */

/* ------------------------------------------------------------------ */
/* Game addresses (Game-TS3.exe 1.0, image base 0x400000, no ASLR)     */
/* ------------------------------------------------------------------ */
#define A_AUDIOMGR_PTR      0x01284A1Cu  /* CAudioManager*                        */
#define A_CAT_SETVOLUME     0x007A8020u  /* AudioCategory::SetVolume(float)        */
#define A_DIALOG_DUCK       0x00B03870u  /* float f(x) = SFXvol*x (dialog players)  */
#define A_DLG_LOAD_1        0x00CE1A44u  /* movss xmm0,[ecx+0x474] -> DIALOG       */
#define A_DLG_LOAD_2        0x00CE1BA4u  /* movss xmm0,[edx+0x474] -> DIALOG       */
#define A_DLG_LOAD_3        0x00CE1D73u  /* movss xmm0,[edx+0x474] -> DIALOG       */
#define A_CONST_ONE         0x011033E4u  /* float 1.0f in .rdata                   */
#define A_SND_ADDITEM_CALL  0x0056D830u  /* call BaseMenu::AddItem (Sound slider)  */
#define A_ADDITEM           0x005864C0u
#define A_SND_SETINIT_CALL  0x0056D93Cu  /* call BaseMenuPC::SetSlider(1, sound)   */
#define A_SETSLIDER         0x0059EB30u
#define A_SND_VTABLE        0x010A3644u  /* ScreenSoundSettings vtable (.rdata)     */
#define A_SND_ONEXIT        0x0056D950u  /* vtable +0x90: leave screen             */
#define A_SND_TICK          0x0056DCB0u  /* vtable +0xD0: per-frame update         */
#define A_SND_ATTACH_THUNK  0x0056DA90u  /* jmp ScreenSoundSettings::AttachPCSliders */
#define A_SND_ATTACH        0x012D1750u  /* attaches PC slider widgets to rows 0,1.
                                          * Lies in the SecuROM section of the retail
                                          * exe (encrypted on disk), so it is only
                                          * called, never byte-checked: the thunk
                                          * signature below pins the jump target. */
#define A_MENU_GETROW       0x00585630u  /* BaseMenu::GetItemButton(idx, 0)       */
#define A_PC_ATTACHSLIDER   0x0059EE60u  /* BaseMenuPC::AttachSlider(button, idx)  */
#define A_LOCALIZE          0x00B02CF0u  /* Localizer::Get(key, flag)              */
#define A_DEF_SFX_LOAD      0x00CC2863u  /* CGameSettings::Reset: sound = 1.0      */
#define A_DEF_MUS_LOAD      0x00CC2873u  /* CGameSettings::Reset: music = 1.0      */
#define A_APPLY_SETTINGS    0x00CC2C30u  /* CGameSettings::Apply(flags)            */
#define A_RENDERER_PTR      0x012891CCu  /* -> +0xC display device                 */
#define A_APPLY_DEV         0x00CC2C5Cu  /* in Apply: mov eax,[0x12891CC]; mov ecx,[eax+0xC] */
#define A_DEV_MODELIST_FN   0x007DBC8Au  /* mov eax,[eax+0x214] (mode list)        */

#define A_LOADBANK          0x007A29F0u  /* AudioManager::LoadBank(name, permanent) */
#define A_SCENE_NEAR        0x01267810u  /* float SceneNearPlane = 0.1 (.data, only read) */
#define A_SCENE_FAR         0x01267814u  /* float SceneFarPlane = 10000                   */
#define A_SCENE_NEAR_LOAD   0x006918F0u  /* fld [SceneNearPlane]: scene camera setup      */
#define A_LIMITER           0x007BD670u  /* end of frame: Sleep(0) until 20 ms have passed */
#define A_FALL_GRAVITY      0x00A81C25u  /* character fall: v = g*dt + v (g in st0)       */
#define A_FALL_MOVE         0x00A81DF1u  /* same function: v.y -> position step           */
#define A_RIDE_GRAVITY      0x00A82706u  /* second movement mode: fstp gravity            */
#define A_MOUSE_STICK       0x007C3C90u  /* mouse counts of this frame -> stick value     */
#define A_FRAME_TIME        0x0124744Cu  /* float: frame time, average of 15 frames       */
#define A_AIM_CAMERA        0x006CA870u  /* shooter camera: speed += stick; speed *= 0.88 */
#define A_GAME_DT           0x01292D84u  /* float: game time step in seconds              */
#define A_RIDE_MOVE         0x00A82C94u  /* same function: v.y * dt                       */
#define A_BUILD_MODES       0x007DB7D0u  /* device: build the mode list(table, count)     */
#define A_SET_MODE          0x007DBF40u  /* device: SetMode(adapter, index) -> d3d params  */
#define A_MODE_PUSH         0x00855D70u  /* mode list: push_back(int **entry)             */
#define A_LIST_OPEN         0x0056E7A0u  /* graphics screen: open the drop-down (jump)     */
#define A_LIST_PICK         0x0056E9E0u  /* graphics screen: row clicked (jump)            */
#define A_LIST_TEXT         0x0056DE50u  /* text of mode i, "WxH" (jump)                   */
#define A_LIST_ADD          0x0059DA30u  /* drop-down: add a row, ten at most (jump)       */
#define A_LIST_ROW          0x0059DC80u  /* drop-down: clicked row, -1 = none (jump)       */
#define A_LIST_ITEM         0x00585670u  /* menu: selected line; +1 enabled, +8 number     */
#define A_SETTINGS          0x01299300u  /* profile settings*: +0x20 mode, +0x24 anti-alias */
#define A_START_MODE        0x010E23E8u  /* start size {w,h}[aspect 0..2][card class 0..2] */
#define A_START_MODE_LOAD   0x007DC7D9u  /* mov ecx,[ecx+eax*8+start size+4]              */
#define A_INPUT_MGR         0x01286CA8u  /* input manager*; vtable +0x68: assigned players */
#define A_INPUT_USERS_LOAD  0x0055D1D9u  /* title screen: that call, used as signature     */
#define A_PIN_MAIN          0x007CF5F8u  /* SetThreadAffinityMask(GetCurrentThread(), 1) */
#define A_SAVE_DIR_FN       0x007BDA40u  /* writes Documents\\...\\Toy Story 3\\ to:      */
#define A_SAVE_DIR          0x01286B98u  /* char[0x104]                                   */

/* AudioManager category slots: +0x29C + 4*i */
enum { CAT_MASTER, CAT_SFX, CAT_DIALOG, CAT_SFX2D, CAT_SFX3D, CAT_MUSIC };
/* AudioCategory wrapper: +4 FMOD::EventCategory*, +0x14 volume, +0x18 factor */

/* ------------------------------------------------------------------ */
/* FMOD Ex 4.28 C API (stdcall)                                        */
/* ------------------------------------------------------------------ */
typedef int FMOD_RESULT;
typedef struct { void *instance; void *plugindata; unsigned short speakermask; } FMOD_DSP_STATE;
typedef FMOD_RESULT (__stdcall *DSP_CB)(FMOD_DSP_STATE *);
typedef FMOD_RESULT (__stdcall *DSP_READ_CB)(FMOD_DSP_STATE *, float *, float *, unsigned int, int, int);
typedef struct {
    char name[32];
    unsigned int version;
    int channels;
    DSP_CB create, release, reset;
    DSP_READ_CB read;
    void *setposition;
    int numparameters;
    void *paramdesc, *setparameter, *getparameter, *config;
    int configwidth, configheight;
    void *userdata;
} FMOD_DSP_DESCRIPTION;

typedef FMOD_RESULT (__stdcall *pEC_GetNumCategories)(void *cat, int *n);
typedef FMOD_RESULT (__stdcall *pEC_GetCategoryByIndex)(void *cat, int i, void **out);
typedef FMOD_RESULT (__stdcall *pEC_SetVolume)(void *cat, float v);
typedef FMOD_RESULT (__stdcall *pEC_GetChannelGroup)(void *cat, void **cg);
typedef FMOD_RESULT (__stdcall *pCG_GetSystemObject)(void *cg, void **sys);
typedef FMOD_RESULT (__stdcall *pSys_CreateDSP)(void *sys, FMOD_DSP_DESCRIPTION *d, void **dsp);
typedef FMOD_RESULT (__stdcall *pCG_AddDSP)(void *cg, void *dsp, void **conn);

static pEC_GetNumCategories   fEC_GetNumCategories;
static pEC_GetCategoryByIndex fEC_GetCategoryByIndex;
static pEC_SetVolume          fEC_SetVolume;
static pEC_GetChannelGroup    fEC_GetChannelGroup;
static pCG_GetSystemObject    fCG_GetSystemObject;
static pSys_CreateDSP         fSys_CreateDSP;
static pCG_AddDSP             fCG_AddDSP;

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */
static HMODULE g_self;
static char    g_iniPath[MAX_PATH], g_logPath[MAX_PATH];
static float   g_voicePos  = 0.75f;          /* slider position 0..1          */
static volatile float g_voiceGain = 0.75f * VOICE_MAX;
static float   g_sfxLevel  = 1.0f;           /* game's requested SFX level    */
static float   g_dialogK   = 1.0f;           /* game's dialog modulation      */
static float   g_newDefault = NEW_DEFAULT;   /* referenced by patched code    */
static int     g_lowerOnce = 1, g_lowered = 0;
static volatile float g_dspGain = 1.0f;      /* gain of the dialog DSP        */
static int     g_dspState  = 0;              /* 0 untried, 1 ok, -1 failed    */
static int     g_dspTries  = 0;
static void   *g_pcMenu    = NULL;           /* BaseMenuPC of the open screen */
static int     g_active    = 0;              /* Sound Settings screen is open */
static volatile int   g_dirty = 0;
static volatile DWORD g_changeTick = 0;
static int     g_installed = 0;
static int     g_debug     = 0;
static int     g_fixSounds = 1;              /* load the missing Toy Box banks */
static int     g_fixFlicker = 1;             /* near plane 0.1 -> 0.4          */
static int     g_fpsLimit  = 0;              /* 0 = none, 50 = the game's own  */
static int     g_moreModes = 1;              /* all display modes + refresh    */
static int     g_padMenus  = 1;              /* gamepad on the start screens   */
static int     g_allCores  = 1;              /* do not pin the main thread     */
static int     g_fixSaveDir = 1;             /* Unicode-safe save folder       */

#pragma pack(push, 1)
typedef struct { BYTE isSlider, flag; BYTE pad[2]; float step; int value; } SliderState;
#pragma pack(pop)
static SliderState g_voiceState;

static DWORD WINAPI save_thread(LPVOID p);
static void logf_(const char *fmt, ...)
{
    FILE *f = fopen(g_logPath, "a");
    if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f);
    fclose(f);
}

/* ------------------------------------------------------------------ */
/* INI                                                                 */
/* ------------------------------------------------------------------ */
static float ini_float(const char *sec, const char *key, float def)
{
    char buf[64], d[32];
    snprintf(d, sizeof d, "%.4f", def);
    GetPrivateProfileStringA(sec, key, d, buf, sizeof buf, g_iniPath);
    float v = (float)atof(buf);
    return v;
}
static void ini_write_int(const char *sec, const char *key, int v)
{
    char b[32]; snprintf(b, sizeof b, "%d", v);
    WritePrivateProfileStringA(sec, key, b, g_iniPath);
}
static void save_ini(void)
{
    char b[32];
    snprintf(b, sizeof b, "%.3f", g_voicePos);
    WritePrivateProfileStringA("VoiceVolume", "Voice", b, g_iniPath);
    ini_write_int("VoiceVolume", "OldDefaultsLowered", g_lowered);
}
static void load_ini(void)
{
    if (GetFileAttributesA(g_iniPath) == INVALID_FILE_ATTRIBUTES) {
        FILE *f = fopen(g_iniPath, "w");
        if (f) {
            fputs("; Toy Story 3 PC Original Fixes " MOD_VERSION "\n"
                  "; Voice = voice slider position 0.0-1.0 (1.0 = 1.667x the original voice level,\n"
                  ";         0.75 = 1.25x, 0.6 = original level). Changed from the in-game slider.\n"
                  "; LowerOldDefaultsOnce = 1: if a save still has the old 100%/100% Music/Sound\n"
                  ";         levels, lower them to 75% once (OldDefaultsLowered records that it happened).\n"
                  "; FixMissingSounds = 1: load the sound banks the PC version forgets in the Toy Box\n"
                  ";         (Haunted House, Space, Glen). 0 = original behaviour.\n"
                  "; FixFlicker = 1: stop surfaces on characters flickering through each other.\n"
                  ";         0 = original behaviour.\n"
                  "; FrameRateLimit = 0: no 50 fps limit (the display's refresh rate still applies when\n"
                  ";         vsync is on; 500 is the most the game's millisecond clock can take).\n"
                  ";         50 = original behaviour, any other number (30-500) = limit to that rate.\n"
                  "; MoreResolutions = 1: offer all resolutions of the monitor, use the desktop's refresh\n"
                  ";         rate and start at the desktop resolution. 0 = original behaviour.\n"
                  "; GamepadInStartMenu = 1: use the gamepad on the title and profile screens too\n"
                  ";         (left stick = cursor, A = click). 0 = original behaviour.\n"
                  "; AllProcessorCores = 1: do not tie the game to the first processor core (less stutter).\n"
                  ";         0 = original behaviour.\n"
                  "; FixSaveFolder = 1: make saving work with any Windows user name and with a missing\n"
                  ";         Documents folder. 0 = original behaviour.\n"
                  "; Debug = 1: log volume changes and voice levels to TS3VoiceVolume.log.\n"
                  "; [Display] is written by the mod: the game's resolution list, for TS3Settings.\n"
                  "[VoiceVolume]\nVoice=0.750\nLowerOldDefaultsOnce=1\nOldDefaultsLowered=0\nFixMissingSounds=1\nFixFlicker=1\nFrameRateLimit=0\nMoreResolutions=1\nGamepadInStartMenu=1\nAllProcessorCores=1\nFixSaveFolder=1\nDebug=0\n", f);
            fclose(f);
        }
    }
    g_voicePos = ini_float("VoiceVolume", "Voice", 0.75f);
    if (!(g_voicePos >= 0.0f)) g_voicePos = 0.0f;
    if (g_voicePos > 1.0f) g_voicePos = 1.0f;
    g_voiceGain = g_voicePos * VOICE_MAX;
    g_lowerOnce = GetPrivateProfileIntA("VoiceVolume", "LowerOldDefaultsOnce", 1, g_iniPath);
    g_lowered   = GetPrivateProfileIntA("VoiceVolume", "OldDefaultsLowered", 0, g_iniPath);
    g_fixSounds = GetPrivateProfileIntA("VoiceVolume", "FixMissingSounds", 1, g_iniPath);
    g_fixFlicker = GetPrivateProfileIntA("VoiceVolume", "FixFlicker", 1, g_iniPath);
    g_fpsLimit  = GetPrivateProfileIntA("VoiceVolume", "FrameRateLimit", 0, g_iniPath);
    if (g_fpsLimit <= 0 || g_fpsLimit > FPS_MAX) g_fpsLimit = FPS_MAX;
    if (g_fpsLimit < 30) g_fpsLimit = 30;
    g_moreModes = GetPrivateProfileIntA("VoiceVolume", "MoreResolutions", 1, g_iniPath);
    g_padMenus  = GetPrivateProfileIntA("VoiceVolume", "GamepadInStartMenu", 1, g_iniPath);
    g_allCores  = GetPrivateProfileIntA("VoiceVolume", "AllProcessorCores", 1, g_iniPath);
    g_fixSaveDir = GetPrivateProfileIntA("VoiceVolume", "FixSaveFolder", 1, g_iniPath);
    g_debug     = GetPrivateProfileIntA("VoiceVolume", "Debug", 0, g_iniPath);
}

/* ------------------------------------------------------------------ */
/* Patching helpers                                                    */
/* ------------------------------------------------------------------ */
static int bytes_equal(DWORD addr, const BYTE *exp, size_t n)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery((void *)addr, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT) return 0;
    return memcmp((void *)addr, exp, n) == 0;
}
static void write_code(DWORD addr, const void *data, size_t n)
{
    DWORD old;
    VirtualProtect((void *)addr, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void *)addr, data, n);
    VirtualProtect((void *)addr, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)addr, n);
}
static void write_ptr(DWORD addr, const void *p)
{
    write_code(addr, &p, 4);
}
static void write_rel(DWORD addr, BYTE op, const void *target)
{
    BYTE b[5]; b[0] = op;
    *(LONG *)(b + 1) = (LONG)((DWORD)target - (addr + 5));
    write_code(addr, b, 5);
}
/* Detour a function whose first `stolen` bytes are position-independent
 * (verified prologue). Returns trampoline that runs the original. */
static void *detour(DWORD addr, size_t stolen, void *hook)
{
    BYTE *t = (BYTE *)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) return NULL;
    memcpy(t, (void *)addr, stolen);
    t[stolen] = 0xE9;
    *(LONG *)(t + stolen + 1) = (LONG)((addr + stolen) - ((DWORD)t + stolen + 5));
    BYTE p[16]; memset(p, 0x90, sizeof p);
    p[0] = 0xE9; *(LONG *)(p + 1) = (LONG)((DWORD)hook - (addr + 5));
    write_code(addr, p, stolen);
    return t;
}

/* ------------------------------------------------------------------ */
/* Game function types (thiscall emulated with fastcall + dummy edx)  */
/* ------------------------------------------------------------------ */
typedef char  (__fastcall *tCatSetVolume)(void *cat, void *edx, float v);
typedef void  (__fastcall *tAddItem)(void *menu, void *edx, const char *label, void *state, int flag);
typedef void  (__fastcall *tSetSlider)(void *pcm, void *edx, int idx, float v);
typedef void  (__fastcall *tOnExit)(void *scr, void *edx);
typedef void  (__fastcall *tTick)(void *scr, void *edx, int a, int b, int c);
typedef const char *(__fastcall *tLocalize)(void *loc, void *edx, const char *key, int flag);
typedef void  (__fastcall *tApply)(void *settings, void *edx, unsigned flags);
typedef void  (__fastcall *tAttach)(void *scr, void *edx);
typedef void *(__fastcall *tGetRow)(void *menu, void *edx, int idx, int b);
typedef void  (__fastcall *tAttachSlider)(void *pcm, void *edx, void *row, int idx);

static tCatSetVolume oCatSetVolume;
static const tOnExit oOnExit = (tOnExit)A_SND_ONEXIT;
static const tTick   oTick   = (tTick)A_SND_TICK;
static tLocalize     oLocalize;
static tApply        oApply;
static const tAddItem   gAddItem   = (tAddItem)A_ADDITEM;
static const tSetSlider gSetSlider = (tSetSlider)A_SETSLIDER;
static const tAttach       gAttach       = (tAttach)A_SND_ATTACH;
static const tGetRow       gGetRow       = (tGetRow)A_MENU_GETROW;
static const tAttachSlider gAttachSlider = (tAttachSlider)A_PC_ATTACHSLIDER;

static BYTE *audio_mgr(void) { return *(BYTE **)A_AUDIOMGR_PTR; }
static BYTE *cat_wrapper(BYTE *mgr, int i) { return *(BYTE **)(mgr + 0x29C + 4 * i); }
#define CAT_FMOD(w)   (*(void **)((w) + 4))
#define CAT_VOL(w)    (*(float *)((w) + 0x14))
#define CAT_FACTOR(w) (*(float *)((w) + 0x18))

/* ------------------------------------------------------------------ */
/* Dialog gain DSP (lets voices go above FMOD's 1.0 category cap)      */
/* ------------------------------------------------------------------ */
static volatile LONG  g_dspCalls;
static volatile float g_dspPeakIn, g_dspPeakOut;
static FMOD_RESULT __stdcall dsp_read(FMOD_DSP_STATE *st, float *in, float *out,
                                      unsigned int len, int inch, int outch)
{
    (void)st;
    const float g = g_dspGain;
    if (inch == outch) {
        unsigned int n = len * (unsigned int)outch;
        for (unsigned int i = 0; i < n; i++) {
            float x = in[i] * g, a = fabsf(x);
            if (a > 0.9f) {                      /* soft limiter above -0.9 dBFS */
                float y = 0.9f + 0.1f * tanhf((a - 0.9f) / 0.1f);
                x = x < 0 ? -y : y;
            }
            out[i] = x;
        }
        if (g_debug) {
            float pi = g_dspPeakIn, po = g_dspPeakOut;
            for (unsigned int i = 0; i < n; i++) {
                float ai = fabsf(in[i]), ao = fabsf(out[i]);
                if (ai > pi) pi = ai;
                if (ao > po) po = ao;
            }
            g_dspPeakIn = pi; g_dspPeakOut = po;
            InterlockedIncrement(&g_dspCalls);
        }
    } else {
        for (unsigned int s = 0; s < len; s++)
            for (int c = 0; c < outch; c++)
                out[s * outch + c] = c < inch ? in[s * inch + c] * g : 0.0f;
    }
    return 0;
}

static void ensure_dialog_dsp(BYTE *dlg)
{
    if (g_dspState != 0 || !fCG_AddDSP || !dlg || !CAT_FMOD(dlg)) return;
    if (++g_dspTries > 50) { g_dspState = -1; logf_("dialog DSP: giving up"); return; }
    void *cg = NULL, *sys = NULL, *dsp = NULL;
    FMOD_RESULT r = fEC_GetChannelGroup(CAT_FMOD(dlg), &cg);
    if (r || !cg) return;                        /* retry on a later call */
    r = fCG_GetSystemObject(cg, &sys);
    if (r || !sys) { logf_("dialog DSP: GetSystemObject failed %d", r); g_dspState = -1; return; }
    static FMOD_DSP_DESCRIPTION d;
    memset(&d, 0, sizeof d);
    strcpy(d.name, "TS3 Voice Gain");
    d.version = 0x00010000;
    d.channels = 0;
    d.read = dsp_read;
    r = fSys_CreateDSP(sys, &d, &dsp);
    if (r || !dsp) { logf_("dialog DSP: CreateDSP failed %d", r); g_dspState = -1; return; }
    r = fCG_AddDSP(cg, dsp, NULL);
    if (r) { logf_("dialog DSP: AddDSP failed %d", r); g_dspState = -1; return; }
    g_dspGain = VOICE_MAX;
    g_dspState = 1;
    logf_("dialog DSP installed on channel group %p (gain %.3f)", cg, (double)VOICE_MAX);
}

/* Apply the SFX level to every child of the SFX category except dialog. */
static void apply_sfx_children(BYTE *mgr)
{
    BYTE *sfx = cat_wrapper(mgr, CAT_SFX), *dlg = cat_wrapper(mgr, CAT_DIALOG);
    BYTE *s2d = cat_wrapper(mgr, CAT_SFX2D), *s3d = cat_wrapper(mgr, CAT_SFX3D);
    if (!sfx || !CAT_FMOD(sfx) || !fEC_GetNumCategories) return;
    int n = 0;
    if (fEC_GetNumCategories(CAT_FMOD(sfx), &n)) return;
    for (int i = 0; i < n; i++) {
        void *c = NULL;
        if (fEC_GetCategoryByIndex(CAT_FMOD(sfx), i, &c) || !c) continue;
        if (dlg && c == CAT_FMOD(dlg)) continue;
        float v = g_sfxLevel;
        if (s2d && c == CAT_FMOD(s2d))      v *= CAT_VOL(s2d) * CAT_FACTOR(s2d);
        else if (s3d && c == CAT_FMOD(s3d)) v *= CAT_VOL(s3d) * CAT_FACTOR(s3d);
        fEC_SetVolume(c, v);
    }
}

static char __fastcall hk_CatSetVolume(void *cat, void *edx, float v)
{
    BYTE *mgr = audio_mgr();
    BYTE *w = (BYTE *)cat;
    if (!mgr || !w) return oCatSetVolume(cat, edx, v);
    if (w == cat_wrapper(mgr, CAT_SFX)) {
        /* Keep the SFX parent at full so it no longer scales the dialog
         * child; push the level to the other children instead. */
        g_sfxLevel = v;
        static float lastS = -1.0f;
        if (g_debug && v != lastS) { lastS = v; logf_("SFX request %.3f -> SFX parent 1.0, other SFX categories %.3f", (double)v, (double)v); }
        char r = oCatSetVolume(cat, edx, 1.0f);
        CAT_VOL(w) = v;
        apply_sfx_children(mgr);
        return r;
    }
    if (w == cat_wrapper(mgr, CAT_SFX2D) || w == cat_wrapper(mgr, CAT_SFX3D)) {
        char r = oCatSetVolume(cat, edx, v * g_sfxLevel);
        CAT_VOL(w) = v;
        return r;
    }
    if (w == cat_wrapper(mgr, CAT_DIALOG)) {
        /* The game's dialog request is now only its own modulation
         * (1, 0 or a ducking factor); scale it by the voice slider. */
        ensure_dialog_dsp(w);
        g_dialogK = v;
        static float lastD = -1.0f, lastG = -1.0f;
        if (g_debug && (v != lastD || g_voiceGain != lastG)) lastD = v, lastG = g_voiceGain, logf_("DIALOG request %.3f -> category %.3f x DSP %.3f = %.3f", (double)v,
                           (double)(v * g_voiceGain / g_dspGain), (double)g_dspGain, (double)(v * g_voiceGain));
        char r = oCatSetVolume(cat, edx, v * g_voiceGain / g_dspGain);
        CAT_VOL(w) = v;
        return r;
    }
    static float lastM = -1.0f;
    if (g_debug && w == cat_wrapper(mgr, CAT_MUSIC) && v != lastM) { lastM = v; logf_("MUSIC request %.3f", (double)v); }
    return oCatSetVolume(cat, edx, v);
}

static void reapply_dialog(void)
{
    BYTE *mgr = audio_mgr();
    if (mgr && cat_wrapper(mgr, CAT_DIALOG))
        hk_CatSetVolume(cat_wrapper(mgr, CAT_DIALOG), NULL, g_dialogK);
}

/* ------------------------------------------------------------------ */
/* Sound Settings screen                                               */
/* ------------------------------------------------------------------ */
static void __fastcall hk_AddSoundItem(void *menu, void *edx, const char *label, void *state, int flag)
{
    gAddItem(menu, edx, label, state, flag);            /* Sound Effect Volume */
    memset(&g_voiceState, 0, sizeof g_voiceState);       /* same init as the game */
    g_voiceState.isSlider = 1;
    g_voiceState.flag = 0;
    g_voiceState.step = 1.0f;
    g_voiceState.value = 0;
    gAddItem(menu, edx, VOICE_KEY, &g_voiceState, 0);   /* Voice Volume */
}

/* The game attaches its PC slider widget (bar + knob) to rows 0 and 1 only;
 * attach the same widget to the new row 2. */
static void __fastcall hk_AttachSliders(void *scr, void *edx)
{
    gAttach(scr, edx);
    void *menu = *(void **)((BYTE *)scr + 0x1E0), *pcm = *(void **)((BYTE *)scr + 0x1E4);
    if (!menu || !pcm) return;
    void *row = gGetRow(menu, edx, 2, 0);
    if (row) gAttachSlider(pcm, edx, row, 2);
}

static void __fastcall hk_SetInitialSound(void *pcm, void *edx, int idx, float v)
{
    gSetSlider(pcm, edx, idx, v);
    gSetSlider(pcm, edx, 2, g_voicePos);
    g_pcMenu = pcm;
    g_active = 1;
}

/* BaseMenuPC slot i: slider widget at +0x2D08 + i*0x5D4; value float at
 * widget+0x5CC. */
#define PC_SLOT(pcm, i)   ((BYTE *)(pcm) + 0x2D08 + (i) * 0x5D4)

static void poll_voice_slider(void *scr)
{
    void *pcm = *(void **)((BYTE *)scr + 0x1E4);
    if (!g_active || !pcm || pcm != g_pcMenu) return;
    float p = *(float *)(PC_SLOT(pcm, 2) + 0x5CC);
    if (!(p >= 0.0f)) p = 0.0f;
    if (p > 1.0f) p = 1.0f;
    if (fabsf(p - g_voicePos) > 0.0005f) {
        g_voicePos = p;
        g_voiceGain = p * VOICE_MAX;
        reapply_dialog();
        g_changeTick = GetTickCount();
        g_dirty = 1;
    }
}

/* Sound Settings screen update (vtable +0xD0; the game applies its own
 * sliders here too). Runs on input events, not every frame. */
static void __fastcall hk_Tick(void *scr, void *edx, int a, int b, int c)
{
    oTick(scr, edx, a, b, c);
    poll_voice_slider(scr);
}

static void __fastcall hk_OnExit(void *scr, void *edx)
{
    poll_voice_slider(scr);
    if (g_dirty) {
        g_dirty = 0;
        save_ini();
        logf_("voice slider %.3f (gain %.3f) saved", (double)g_voicePos, (double)g_voiceGain);
    }
    g_active = 0;
    g_pcMenu = NULL;
    oOnExit(scr, edx);
}

/* ------------------------------------------------------------------ */
/* Label text                                                          */
/* ------------------------------------------------------------------ */
static const struct { const char *music, *voice; } k_labels[] = {
    { "Music Volume",                                     "Voice Volume" },
    { "Volume muziek",                                    "Volume stemmen" },
    { "Musiklautst\xC3\xA4rke",                           "Sprachlautst\xC3\xA4rke" },
    { "Volume musique",                                   "Volume voix" },
    { "Volume musica",                                    "Volume voci" },
    { "Volumen de la m\xC3\xBAsica",                      "Volumen de las voces" },
    { "Volume da M\xC3\xBAsica",                          "Volume das Vozes" },
    { "Lydstyrke for musik",                              "Lydstyrke for stemmer" },
    { "Musikkvolum",                                      "Stemmevolum" },
    { "Musikvolym",                                       "R\xC3\xB6stvolym" },
    { "\xC3\x84\xC3\xA4nenvoimakkuus",                    "Puhe\xC3\xA4\xC3\xA4nen voimakkuus" },
    { "G\xC5\x82o\xC5\x9Bno\xC5\x9B\xC4\x87 muzyki",      "G\xC5\x82o\xC5\x9Bno\xC5\x9B\xC4\x87 g\xC5\x82os\xC3\xB3w" },
    { "Hlasitost hudby",                                  "Hlasitost hlas\xC5\xAF" },
    { "\xD0\x93\xD1\x80\xD0\xBE\xD0\xBC\xD0\xBA\xD0\xBE\xD1\x81\xD1\x82\xD1\x8C \xD0\xBC\xD1\x83\xD0\xB7\xD1\x8B\xD0\xBA\xD0\xB8",
      "\xD0\x93\xD1\x80\xD0\xBE\xD0\xBC\xD0\xBA\xD0\xBE\xD1\x81\xD1\x82\xD1\x8C \xD0\xB3\xD0\xBE\xD0\xBB\xD0\xBE\xD1\x81\xD0\xBE\xD0\xB2" },
    { "\xEF\xBB\xA3\xEF\xBA\xB4\xEF\xBA\x98\xEF\xBB\xAE\xEF\xBB\xAF \xEF\xBA\x8D\xEF\xBB\x9F\xEF\xBA\xBC\xEF\xBB\xAE\xEF\xBA\x95 ",
      "\xEF\xBB\xA3\xEF\xBA\xB4\xEF\xBA\x98\xEF\xBB\xAE\xEF\xBB\xAF \xEF\xBA\xBB\xEF\xBB\xAE\xEF\xBA\x95 \xEF\xBA\x8D\xEF\xBB\x9F\xEF\xBA\xA4\xEF\xBB\xAE\xEF\xBA\x8D\xEF\xBA\xAD " },
};

static const char *__fastcall hk_Localize(void *loc, void *edx, const char *key, int flag)
{
    if (key && _stricmp(key, VOICE_KEY) == 0) {
        const char *m = oLocalize(loc, edx, "Win32Wii_Scn_MusicVolume", 1);
        if (m)
            for (size_t i = 0; i < sizeof k_labels / sizeof k_labels[0]; i++)
                if (strcmp(m, k_labels[i].music) == 0) return k_labels[i].voice;
        return "Voice Volume";
    }
    return oLocalize(loc, edx, key, flag);
}

/* ------------------------------------------------------------------ */
/* Settings: lower old 100%/100% defaults once                         */
/* ------------------------------------------------------------------ */
/* Write the game's display-mode list (the Graphic Settings > Resolution
 * entries, in order) to the ini, so external tools can show the real list:
 * the save stores the resolution as an index into this list. */
static void export_modes(int current)
{
    static char last[2048];
    char buf[2048];
    int n = 0, len = 0;
    BYTE *ren = *(BYTE **)A_RENDERER_PTR;
    if (!ren) return;
    BYTE *dev = *(BYTE **)(ren + 0xC);
    if (!dev) return;
    BYTE *list = *(BYTE **)(dev + 0x214);
    if (!list) return;
    int **b = *(int ***)(list + 0xC), **e = *(int ***)(list + 0x10);
    if (!b || e < b || e - b > 256) return;
    buf[0] = 0;
    for (int **it = b; it < e && len < (int)sizeof buf - 24; it++, n++) {
        if (!*it) break;
        len += snprintf(buf + len, sizeof buf - len, "%s%dx%d", n ? "," : "", (*it)[0], (*it)[1]);
    }
    char cur[16];
    snprintf(cur, sizeof cur, "%d", current);
    if (strcmp(buf, last) != 0) {
        strcpy(last, buf);
        WritePrivateProfileStringA("Display", "Modes", buf, g_iniPath);
        logf_("display modes (%d): %s", n, buf);
    }
    WritePrivateProfileStringA("Display", "CurrentModeIndex", cur, g_iniPath);
}

static void __fastcall hk_Apply(void *settings, void *edx, unsigned flags)
{
    if ((flags & 8) && settings && g_lowerOnce && !g_lowered) {
        float *music = (float *)((BYTE *)settings + 8);
        float *sound = (float *)((BYTE *)settings + 0xC);
        if (*music == 1.0f && *sound == 1.0f) {
            *music = NEW_DEFAULT;
            *sound = NEW_DEFAULT;
            *((BYTE *)settings + 0xC244) = 1;            /* settings dirty -> saved */
            g_lowered = 1;
            save_ini();
            logf_("old 100%%/100%% music/sound levels lowered to 75%%");
        } else if (!(*music == NEW_DEFAULT && *sound == NEW_DEFAULT)) {
            g_lowered = 1;                                /* player's own levels: leave them */
            save_ini();
            logf_("music/sound already customised (%.2f/%.2f): left unchanged",
                  (double)*music, (double)*sound);
        }
    }
    oApply(settings, edx, flags);
    if (settings) export_modes(*(int *)((BYTE *)settings + 0x20));
}

/* ------------------------------------------------------------------ */
/* Toy Box sound fix                                                   */
/* ------------------------------------------------------------------ */
/* The PC Toy Box runs on the Wii worlds and takes each world's sound banks
 * from FileList_wii.txt (in assets/data.zip). For three areas that list
 * leaves out a bank the area needs, or names one that is not on the disc.
 * The sounds themselves are on the disc, in other banks: load those right
 * after the listed one. LoadBank skips banks that are already loaded. */
typedef int (__fastcall *tLoadBank)(void *mgr, void *edx, const char *name, int permanent);
static tLoadBank oLoadBank;

static const struct { const char *listed, *extra[2]; } k_banks[] = {
    { "tb_haunted.fev",  { "westerntown.fev",      NULL } },
    { "WTWii_Space.fev", { "st_buzzgame_INT.fev",  "westerntown.fev" } },
    { "WTWii_Glen.fev",  { "tb_enchanted_int.fev", "westerntown.fev" } },
};

static int __fastcall hk_LoadBank(void *mgr, void *edx, const char *name, int permanent)
{
    /* match first: the original may change the caller's name buffer */
    int hit = -1;
    if (name) {
        const char *base = strrchr(name, '\\');
        base = base ? base + 1 : name;
        for (size_t i = 0; i < sizeof k_banks / sizeof k_banks[0]; i++)
            if (_stricmp(base, k_banks[i].listed) == 0) hit = (int)i;
    }
    int ret = oLoadBank(mgr, edx, name, permanent);
    for (int j = 0; hit >= 0 && j < 2 && k_banks[hit].extra[j]; j++) {
        char bank[64];                                    /* writable copy */
        snprintf(bank, sizeof bank, "%s", k_banks[hit].extra[j]);
        int ok = oLoadBank(mgr, edx, bank, permanent) & 0xFF;
        logf_("missing sounds: %s -> %s %s", k_banks[hit].listed, k_banks[hit].extra[j],
              ok ? "loaded" : "already loaded or not found");
    }
    return ret;
}

/* Checked on its own, so a mismatch here never disables the voice slider. */
static void install_sound_fix(void)
{
    static const BYTE sig[] = { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x7C, 0x0D, 0x00, 0x00,
                                0x89, 0x8D, 0x8C, 0xF2, 0xFF, 0xFF };
    if (!g_fixSounds) { logf_("missing-sounds fix off (FixMissingSounds=0)"); return; }
    if (memcmp((const void *)A_LOADBANK, sig, sizeof sig) != 0) {
        logf_("missing-sounds fix not active: unknown code at %08lX", (unsigned long)A_LOADBANK);
        return;
    }
    oLoadBank = (tLoadBank)detour(A_LOADBANK, 9, (void *)hk_LoadBank);
    logf_("missing-sounds fix %s", oLoadBank ? "installed" : "FAILED");
}

/* The game computes world positions in 32-bit floats. Far from the origin (the
 * Toy Box areas) the rounding error ends up in the depth value, and the near
 * plane of 0.1 magnifies it until close surfaces swap places every frame. A
 * near plane of 0.4 (what the game's own shooting-gallery camera uses) makes
 * the error four times smaller. The game reads this value for every scene
 * camera and for its depth-based shaders, so changing it once is enough. */
static void install_flicker_fix(void)
{
    static const BYTE sig[] = { 0xD9, 0x05, 0x10, 0x78, 0x26, 0x01, 0xD9, 0x1C, 0x24 };
    static const float oldNear = 0.1f, oldFar = 10000.0f, newNear = 0.4f;
    if (!g_fixFlicker) { logf_("flicker fix off (FixFlicker=0)"); return; }
    if (memcmp((const void *)A_SCENE_NEAR_LOAD, sig, sizeof sig) != 0 ||
        memcmp((const void *)A_SCENE_NEAR, &oldNear, 4) != 0 ||
        memcmp((const void *)A_SCENE_FAR, &oldFar, 4) != 0) {
        logf_("flicker fix not active: unknown camera values");
        return;
    }
    write_code(A_SCENE_NEAR, &newNear, sizeof newNear);
    logf_("flicker fix installed");
}

/* ------------------------------------------------------------------ */
/* Gamepad on the start screens                                        */
/* The title, profile and portrait screens and the question "keyboard  */
/* or gamepad?" only have mouse buttons. The game assigns a device to  */
/* player 1 when a profile is loaded; until then, let the pad move the */
/* mouse cursor (left stick, d-pad) and click (A).                     */
/* Called once per frame on the game's main thread.                    */
/* ------------------------------------------------------------------ */
static int g_padOn = 0;
static void __cdecl pad_tick(void)
{
    typedef DWORD (WINAPI *tGetState)(DWORD, XINPUT_STATE *);
    static tGetState getState;
    static DWORD nextScan, lastMove, pad = 4;
    static int held;
    static float restX, restY;
    void *in = *(void **)A_INPUT_MGR;
    if (!g_padOn || !in) return;
    XINPUT_STATE st;
    DWORD now = GetTickCount(), pid = 0;
    int start = ((int (__fastcall *)(void *, void *))(*(void ***)in)[0x68 / 4])(in, NULL) == 0;
    if (start) GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (pid != GetCurrentProcessId()) start = 0;
    if (!start && !held) { lastMove = now; return; }
    if (!getState) {
        HMODULE x = GetModuleHandleA("xinput1_3.dll");
        getState = x ? (tGetState)GetProcAddress(x, "XInputGetState") : NULL;
        if (!getState) { g_padOn = 0; return; }
    }
    memset(&st, 0, sizeof st);
    if (pad > 3 || getState(pad, &st) != ERROR_SUCCESS) {      /* asking for absent pads is slow */
        memset(&st, 0, sizeof st);
        pad = 4;
        if ((LONG)(now - nextScan) >= 0) {
            nextScan = now + 2000;
            for (DWORD i = 0; i < 4 && pad == 4; i++) if (getState(i, &st) == ERROR_SUCCESS) pad = i;
        }
    }
    WORD b = start ? st.Gamepad.wButtons : 0;
    float x = st.Gamepad.sThumbLX / 32767.0f, y = -st.Gamepad.sThumbLY / 32767.0f;
    float len = sqrtf(x * x + y * y);
    if (len < 0.25f) x = y = 0.0f;                             /* dead zone */
    else { float k = (len - 0.25f) / 0.75f; k = (k > 1.0f ? 1.0f : k) / len; x *= k; y *= k; }
    if (b & XINPUT_GAMEPAD_DPAD_LEFT)  x = -0.6f;
    if (b & XINPUT_GAMEPAD_DPAD_RIGHT) x = 0.6f;
    if (b & XINPUT_GAMEPAD_DPAD_UP)    y = -0.6f;
    if (b & XINPUT_GAMEPAD_DPAD_DOWN)  y = 0.6f;
    DWORD ms = now - lastMove; lastMove = now;
    if (ms > 50) ms = 50;
    if (start && (x != 0.0f || y != 0.0f)) {                   /* full stick: 0.8 screen height/s */
        float step = 0.0008f * (float)GetSystemMetrics(SM_CYSCREEN) * (float)ms;
        POINT c;
        restX += x * step; restY += y * step;
        int dx = (int)restX, dy = (int)restY;
        restX -= (float)dx; restY -= (float)dy;
        if ((dx || dy) && GetCursorPos(&c)) SetCursorPos(c.x + dx, c.y + dy);
    }
    int a = (b & XINPUT_GAMEPAD_A) != 0;
    if (a != held) { held = a; mouse_event(a ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP, 0, 0, 0, 0); }
}

/* ------------------------------------------------------------------ */
/* Frame rate                                                          */
/* The PC version waits at the end of every frame until 20 ms have     */
/* passed (50 fps). Its clock follows real time in whole milliseconds, */
/* and a frame of 0 ms is counted as 17 ms, so the game would run too  */
/* fast near 1000 fps: FPS_MAX keeps every frame at 2 ms or more.      */
/*                                                                     */
/* Falling characters: v += g*dt; y += v*dt. That makes a jump higher  */
/* and longer when dt gets smaller. Adding g*(0.02 - dt)/2 to v for    */
/* the position step gives the 50 fps curve for any frame time.        */
/* Rigid bodies also step with the frame time (parts of 20 ms at most);*/
/* the difference there is small and is not corrected.                 */
/* ------------------------------------------------------------------ */
static void __cdecl hk_FrameLimit(void)
{
    pad_tick();
    static LONGLONG freq, next;
    LARGE_INTEGER t;
    if (!freq) { QueryPerformanceFrequency(&t); freq = t.QuadPart; }
    LONGLONG step = freq / g_fpsLimit;
    QueryPerformanceCounter(&t);
    if (t.QuadPart - next > step) next = t.QuadPart;   /* late: do not catch up */
    while (t.QuadPart < next) {
        Sleep(0);
        QueryPerformanceCounter(&t);
    }
    next += step;
}

static float g_fallCorr;                     /* 0 = no gravity this step       */
static const float k_origStep = 0.02f, k_half = 0.5f;

/* st0 = g, [ebx+8] = dt; replaces fmul [ebx+8]; fadd [ebp-0x87C] */
static void __attribute__((naked)) stub_FallGravity(void)
{
    __asm__("flds %0\n fsubs 8(%%ebx)\n fmuls %1\n fmul %%st(1),%%st\n fstps %2\n"
            "fmuls 8(%%ebx)\n fadds -0x87C(%%ebp)\n ret"
            :: "m"(k_origStep), "m"(k_half), "m"(g_fallCorr));
}
/* replaces movss xmm0,[ebp-0x8C4]; movss [ebp-0x8D0],xmm0. No correction at
   terminal velocity: there the speed was cut from -0x884 to -0x848. */
static void __attribute__((naked)) stub_FallMove(void)
{
    __asm__("movss -0x8C4(%%ebp),%%xmm0\n"
            "pushl %%eax\n movl -0x884(%%ebp),%%eax\n cmpl -0x848(%%ebp),%%eax\n popl %%eax\n"
            "jne 1f\n addss %0,%%xmm0\n"
            "1: movss %%xmm0,-0x8D0(%%ebp)\n movl $0,%0\n ret"
            :: "m"(g_fallCorr));
}
/* st0 = g, [ebp+8] = dt; replaces fstp [ebp-0x1EC] */
static void __attribute__((naked)) stub_RideGravity(void)
{
    __asm__("flds %0\n fsubs 8(%%ebp)\n fmuls %1\n fmul %%st(1),%%st\n fstps %2\n"
            "fstps -0x1EC(%%ebp)\n ret"
            :: "m"(k_origStep), "m"(k_half), "m"(g_fallCorr));
}
/* replaces movss xmm0,[ebp-0x314]; mulss xmm0,[ebp+8]. [this+0xCC] = terminal
   velocity, [this+0x28] = velocity added from outside. */
static void __attribute__((naked)) stub_RideMove(void)
{
    __asm__("movss -0x314(%%ebp),%%xmm0\n"
            "pushl %%eax\n movl -0x43C(%%ebp),%%eax\n"
            "movss 0xCC(%%eax),%%xmm1\n addss 0x28(%%eax),%%xmm1\n popl %%eax\n"
            "comiss %%xmm1,%%xmm0\n jbe 1f\n addss %0,%%xmm0\n"
            "1: mulss 8(%%ebp),%%xmm0\n movl $0,%0\n ret"
            :: "m"(g_fallCorr));
}

/* The mouse is turned into a stick value: counts of this frame / range, times
   0.7 + 0.3 * clamp(33 ms / dt, 1, 10). The camera then uses about value^2 * dt,
   so the same hand movement turns it by another angle at every frame rate.
   Below 20 ms the camera gets the counts of the last 20 ms, which is what it saw
   at 50 fps. The aim cursor adds its value every frame without frame time, so
   it only needs the fixed 50 fps factor. */
#define MOUSE_RET_CURSOR 0x007C21F7u
#define MOUSE_RET_CAMERA 0x007C3775u
typedef void (__cdecl *tMouseStick)(int, int, float *, float *, float, int, char);
static tMouseStick oMouseStick;
typedef struct { LONGLONG t0, t1; int x, y; } MouseStep;
static struct { MouseStep s[16]; int n; } g_mouse[2];

static void mouse_window(int k, int dx, int dy, float *x, float *y)
{
    static LONGLONG win;
    LARGE_INTEGER t;
    if (!win) { QueryPerformanceFrequency(&t); win = t.QuadPart / 50; }
    QueryPerformanceCounter(&t);
    MouseStep *s = g_mouse[k].s;
    int last = g_mouse[k].n++ & 15, i;
    LONGLONG t0 = s[(last + 15) & 15].t1;
    if (t.QuadPart - t0 > win) t0 = t.QuadPart - win;
    s[last].t0 = t0; s[last].t1 = t.QuadPart; s[last].x = dx; s[last].y = dy;
    *x = *y = 0.0f;
    for (i = 0; i < 16; i++) {                 /* part of each step inside the window */
        LONGLONG a = t.QuadPart - win, len = s[i].t1 - s[i].t0;
        if (s[i].t1 <= a || len <= 0) continue;
        float part = s[i].t0 >= a ? 1.0f : (float)(s[i].t1 - a) / (float)len;
        *x += part * (float)s[i].x;
        *y += part * (float)s[i].y;
    }
}

static float clamp1(float v) { return v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v; }

static void __cdecl hk_MouseStick(int dx, int dy, float *ox, float *oy, float sens,
                                  int range, char comp)
{
    DWORD caller = (DWORD)__builtin_return_address(0);
    if (!comp || range == 0 || *(volatile float *)A_FRAME_TIME >= 0.02f) {
        oMouseStick(dx, dy, ox, oy, sens, range, comp);
        return;
    }
    float x = (float)dx, y = (float)dy;
    if (caller != MOUSE_RET_CURSOR)
        mouse_window(caller == MOUSE_RET_CAMERA ? 0 : 1, dx, dy, &x, &y);
    sens = sens < 0.0f ? 0.0f : sens > 1.0f ? 1.0f : sens;
    float k = (0.1f + 0.9f * sens) * (0.7f + 0.3f * (33.0f / 20.0f));
    *ox = clamp1(x / (float)range) * k;
    *oy = clamp1(y / (float)range) * k;
}

/* The aiming camera keeps 88% of its speed per frame (30% without input), so it
   would react faster at a higher frame rate. Convert both to the frame time and
   scale the stick so that the top speed, a*r/(1-r), stays the same. */
static float g_aimMove = 0.88f, g_aimStop = 0.3f;
static void (__fastcall *oAimCamera)(BYTE *);
static void __fastcall hk_AimCamera(BYTE *cam)
{
    float dt = *(volatile float *)A_GAME_DT, *gain = (float *)(cam + 0xA0), g = *gain;
    if (dt > 0.0f && dt < 0.02f) {
        double part = dt / 0.02, keep = pow(0.88, part);
        g_aimMove = (float)keep;
        g_aimStop = (float)pow(0.3, part);
        *gain = (float)(g * (0.88 / 0.12) * (1.0 - keep) / keep);
    } else {
        g_aimMove = 0.88f;
        g_aimStop = 0.3f;
    }
    oAimCamera(cam);
    *gain = g;
}

static void patch_call(DWORD addr, size_t n, const void *target)
{
    BYTE b[16];
    memset(b, 0x90, sizeof b);
    b[0] = 0xE8;
    *(DWORD *)(b + 1) = (DWORD)target - (addr + 5);
    write_code(addr, b, n);
}

static void install_frame_rate(void)
{
    static const BYTE lim[] = { 0xC7,0x45,0xE4,0x14,0,0,0, 0xE8 };
    static const BYTE lim2[] = { 0x83,0xFA,0x14, 0x73,0x12 };
    static const BYTE fg[] = { 0xD8,0x4B,0x08, 0xD8,0x85,0x84,0xF7,0xFF,0xFF, 0xD9,0x9D,0x7C,0xF7,0xFF,0xFF };
    static const BYTE fm[] = { 0xF3,0x0F,0x10,0x85,0x3C,0xF7,0xFF,0xFF, 0xF3,0x0F,0x11,0x85,0x30,0xF7,0xFF,0xFF };
    static const BYTE rg[] = { 0xD9,0x9D,0x14,0xFE,0xFF,0xFF };
    static const BYTE rm[] = { 0xF3,0x0F,0x10,0x85,0xEC,0xFC,0xFF,0xFF, 0xF3,0x0F,0x59,0x45,0x08 };
    static const BYTE ms[] = { 0x55,0x8B,0xEC,0x83,0xEC,0x24, 0x83,0x7D,0x08,0x00,0x75,0x06, 0x83,0x7D,0x0C,0x00 };
    static const BYTE ac[] = { 0x55,0x8B,0xEC,0x83,0xEC,0x20, 0x89,0x4D,0xE0, 0xF3,0x0F,0x10,0x05,0x84,0x2D,0x29,0x01 };
    static const DWORD aimStop[] = { 0x006CA9E2, 0x006CA9FA }, aimMove[] = { 0x006CAA14, 0x006CAA2C };
    static const BYTE as[] = { 0xF3,0x0F,0x59,0x05,0xAC,0xC5,0x07,0x01 }, am[] = { 0xF3,0x0F,0x59,0x05,0x48,0xB4,0x0C,0x01 };
    static const BYTE mc[] = { 0xE8,0x99,0x1A,0x00,0x00 };   /* the cursor's call */
    if (g_fpsLimit == 50) { logf_("frame rate: original 50 fps limit"); return; }
    if (memcmp((const void *)A_LIMITER, lim, sizeof lim) != 0 ||
        memcmp((const void *)(A_LIMITER + 0x18), lim2, sizeof lim2) != 0 ||
        memcmp((const void *)A_FALL_GRAVITY, fg, sizeof fg) != 0 ||
        memcmp((const void *)A_FALL_MOVE, fm, sizeof fm) != 0 ||
        memcmp((const void *)A_RIDE_GRAVITY, rg, sizeof rg) != 0 ||
        memcmp((const void *)A_RIDE_MOVE, rm, sizeof rm) != 0 ||
        memcmp((const void *)A_MOUSE_STICK, ms, sizeof ms) != 0 ||
        memcmp((const void *)A_AIM_CAMERA, ac, sizeof ac) != 0 ||
        memcmp((const void *)aimStop[0], as, 8) != 0 || memcmp((const void *)aimStop[1], as, 8) != 0 ||
        memcmp((const void *)aimMove[0], am, 8) != 0 || memcmp((const void *)aimMove[1], am, 8) != 0 ||
        memcmp((const void *)(MOUSE_RET_CURSOR - 5), mc, sizeof mc) != 0) {
        logf_("frame rate unlock not active: unknown code");
        return;
    }
    patch_call(A_FALL_GRAVITY, 9, (void *)stub_FallGravity);
    patch_call(A_FALL_MOVE, sizeof fm, (void *)stub_FallMove);
    patch_call(A_RIDE_GRAVITY, sizeof rg, (void *)stub_RideGravity);
    patch_call(A_RIDE_MOVE, sizeof rm, (void *)stub_RideMove);
    int i;
    for (i = 0; i < 2; i++) {
        write_ptr(aimStop[i] + 4, &g_aimStop);
        write_ptr(aimMove[i] + 4, &g_aimMove);
    }
    oAimCamera = (void (__fastcall *)(BYTE *))detour(A_AIM_CAMERA, 6, (void *)hk_AimCamera);
    oMouseStick = (tMouseStick)detour(A_MOUSE_STICK, 6, (void *)hk_MouseStick);
    static const BYTE skip[] = { 0xEB, 0x30 };         /* past the game's wait loop */
    write_code(A_LIMITER + 5, skip, sizeof skip);
    patch_call(A_LIMITER, 5, (void *)hk_FrameLimit);
    logf_("frame rate limit: %d", g_fpsLimit);
}

/* ------------------------------------------------------------------ */
/* Display modes                                                       */
/* The game only accepts sizes from its own table of 15 (640x480 up to */
/* 1600x900), needs them at 75 or 60 Hz, stops after eight, and always */
/* asks for 75 or 60 Hz. Its best defaults are for cards with pixel    */
/* shader 4, which Direct3D 9 never reports, so nobody gets them.      */
/*                                                                     */
/* The save stores the resolution as an index into the list, so the    */
/* game's own entries stay first and the monitor's others follow.      */
/* ------------------------------------------------------------------ */
#define DEV_D3D(d)     (*(IDirect3D9 **)((d) + 0x0C))
#define DEV_ADAPTER(d) (*(UINT *)((d) + 0x170))
#define DEV_CLASS(d)   (*(int *)((d) + 0x260))
#define MODES_MAX      40
typedef struct { int w, h, hz, fmt; } Mode;            /* as in the game's table */
static Mode g_modes[MODES_MAX];
static D3DDISPLAYMODE g_desktop;
typedef void (__fastcall *tBuildModes)(BYTE *dev, void *edx, const Mode *table, int n);
typedef void (__fastcall *tModePush)(void *list, void *edx, Mode **entry);
static tBuildModes oBuildModes;

static int mode_count(BYTE *dev, int ***items)
{
    BYTE *list = *(BYTE **)(dev + 0x214);
    *items = *(int ***)(list + 0xC);
    return (int)(*(int ***)(list + 0x10) - *items);
}

/* The drop-down has room for ten rows and cannot scroll. With more modes than
 * fit, show pages of eight and a "..." row that opens the next page. Sizes with
 * the shape of the desktop come first, large to small. */
#define PAGE_ROWS 8
typedef char *(__fastcall *tListText)(void *self, void *edx, int i);
typedef char (__fastcall *tListAdd)(void *drop, void *edx, const char *text);
typedef int  (__fastcall *tListRow)(void *drop);
typedef void (__fastcall *tListOpen)(BYTE *scr, void *edx, int item);
typedef void (__fastcall *tListPick)(BYTE *scr);
static tListText oListText;
static tListAdd  oListAdd;
static tListRow  oListRow;
static tListOpen oListOpen;
static tListPick oListPick;
static BYTE     *g_dev;
static int       g_pageMap[MODES_MAX + 16], g_pageN, g_page, g_pageBusy, g_pageNext;

static int mode_before(const int *a, const int *b)
{
    int dw = (int)g_desktop.Width, dh = (int)g_desktop.Height;
    int sa = abs(a[0] * dh - a[1] * dw) * 100 <= a[1] * dw, sb = abs(b[0] * dh - b[1] * dw) * 100 <= b[1] * dw;
    if (sa != sb) return sa;
    return a[0] != b[0] ? a[0] > b[0] : a[1] > b[1];
}
static int list_is_modes(BYTE *scr)
{
    BYTE *item = ((BYTE *(__fastcall *)(void *, void *, int))A_LIST_ITEM)(*(void **)(scr + 0x1EC), NULL, 0);
    return item && item[1] && *(int *)(item + 8) == 0;
}
static char *__fastcall hk_ListText(void *self, void *edx, int i)
{
    static char more[] = "...";
    if (g_pageBusy != 1) return oListText(self, edx, i);
    int k = g_page * PAGE_ROWS + i;
    int rows = g_pageN - g_page * PAGE_ROWS;
    if (rows > PAGE_ROWS) rows = PAGE_ROWS;
    if (i > rows) return NULL;
    return i == rows ? more : oListText(self, edx, g_pageMap[k]);
}
static char __fastcall hk_ListAdd(void *drop, void *edx, const char *text)
{
    if (g_pageBusy == 1 && !text) return 0;
    return oListAdd(drop, edx, text);
}
static int __fastcall hk_ListRow(void *drop)
{
    int row = oListRow(drop);
    if (g_pageBusy != 2 || row < 0) return row;
    int k = g_page * PAGE_ROWS + row;
    if (row >= PAGE_ROWS || k >= g_pageN) {
        /* the game copies the clicked row to the box: let it copy the current size */
        lstrcpynA((char *)drop + 0x2278 + row * 0x20, oListText(NULL, NULL, *(int *)(*(BYTE **)A_SETTINGS + 0x20)), 0x20);
        g_pageNext = 1;
        return -1;
    }
    return g_pageMap[k];
}
static void list_open(BYTE *scr, int item, int page)
{
    int **items, n, i, j;
    if (!g_dev || !list_is_modes(scr) || (n = mode_count(g_dev, &items)) <= PAGE_ROWS + 1 ||
        n > (int)(sizeof g_pageMap / sizeof *g_pageMap)) { g_pageN = 0; oListOpen(scr, NULL, item); return; }
    for (i = 0; i < n; i++) {
        for (j = i; j > 0 && mode_before(items[i], items[g_pageMap[j-1]]); j--) g_pageMap[j] = g_pageMap[j-1];
        g_pageMap[j] = i;
    }
    /* every page ends with "..."; the last one leads back to the first */
    g_pageN = n;
    g_page = page * PAGE_ROWS < n ? page : 0;
    g_pageBusy = 1;
    oListOpen(scr, NULL, item);
    g_pageBusy = 0;
}
static void __fastcall hk_ListOpen(BYTE *scr, void *edx, int item) { (void)edx; list_open(scr, item, 0); }
static void __fastcall hk_ListPick(BYTE *scr)
{
    g_pageNext = 0;
    g_pageBusy = g_pageN && list_is_modes(scr) ? 2 : 0;
    oListPick(scr);
    g_pageBusy = 0;
    if (g_pageNext) list_open(scr, 0, g_page + 1);
}
static void *swap_jump(DWORD addr, void *hook)
{
    void *old = (void *)(addr + 5 + *(LONG *)(addr + 1));
    write_rel(addr, 0xE9, hook);
    return old;
}
static void install_mode_list(void)
{
    static const DWORD jumps[] = { A_LIST_OPEN, A_LIST_PICK, A_LIST_TEXT, A_LIST_ADD, A_LIST_ROW };
    static const DWORD to[] = { 0x012D1B30u, 0x012D1F10u, 0x012D1830u, 0x012D5CB0u, 0x0051B750u };
    for (int i = 0; i < 5; i++)
        if (*(BYTE *)jumps[i] != 0xE9 || jumps[i] + 5 + *(LONG *)(jumps[i] + 1) != to[i]) {
            logf_("display list paging not active: unknown code");
            return;
        }
    oListOpen = (tListOpen)swap_jump(A_LIST_OPEN, (void *)hk_ListOpen);
    oListPick = (tListPick)swap_jump(A_LIST_PICK, (void *)hk_ListPick);
    oListText = (tListText)swap_jump(A_LIST_TEXT, (void *)hk_ListText);
    oListAdd  = (tListAdd)swap_jump(A_LIST_ADD, (void *)hk_ListAdd);
    oListRow  = (tListRow)swap_jump(A_LIST_ROW, (void *)hk_ListRow);
}

static void __fastcall hk_BuildModes(BYTE *dev, void *edx, const Mode *table, int n)
{
    g_dev = dev;
    oBuildModes(dev, edx, table, n);
    IDirect3D9 *d3d = DEV_D3D(dev);
    UINT ad = DEV_ADAPTER(dev), total = IDirect3D9_GetAdapterModeCount(d3d, ad, D3DFMT_X8R8G8B8);
    int **items, have = mode_count(dev, &items), add = 0, i;
    for (UINT m = 0; m < total && add < MODES_MAX; m++) {
        D3DDISPLAYMODE dm;
        if (FAILED(IDirect3D9_EnumAdapterModes(d3d, ad, D3DFMT_X8R8G8B8, m, &dm))) continue;
        int w = (int)dm.Width, h = (int)dm.Height, known = w < 1280 || h < 720;
        for (i = 0; i < have && !known; i++) known = items[i][0] == w && items[i][1] == h;
        for (i = 0; i < add && !known; i++) known = g_modes[i].w == w && g_modes[i].h == h;
        if (known) continue;
        for (i = add++; i > 0 && (g_modes[i-1].w > w || (g_modes[i-1].w == w && g_modes[i-1].h > h)); i--)
            g_modes[i] = g_modes[i-1];
        g_modes[i] = (Mode){ w, h, 60, D3DFMT_X8R8G8B8 };
    }
    for (i = 0; i < add; i++) {
        Mode *e = &g_modes[i];
        ((tModePush)A_MODE_PUSH)(*(void **)(dev + 0x214), NULL, &e);
    }
    /* start size and defaults of a new save: top class, at the desktop size */
    int known = SUCCEEDED(IDirect3D9_GetAdapterDisplayMode(d3d, ad, &g_desktop));
    if (DEV_CLASS(dev) == 1 && known) {
        have = mode_count(dev, &items);
        for (i = 0; i < have; i++) {
            if (items[i][0] != (int)g_desktop.Width || items[i][1] != (int)g_desktop.Height) continue;
            for (int a = 0; a < 3; a++) write_code(A_START_MODE + a * 0x18 + 0x10, items[i], 8);
            DEV_CLASS(dev) = 2;
            break;
        }
    }
    logf_("display modes: %d added, desktop %ux%u %u Hz", add, g_desktop.Width, g_desktop.Height,
          g_desktop.RefreshRate);
}

static char __fastcall hk_SetMode(BYTE *dev, void *edx, int adapter, int index)
{
    (void)edx; (void)adapter;
    int **items, n = mode_count(dev, &items);
    if (index < 0 || index >= n) return 0;
    int w = items[index][0], h = items[index][1];
    UINT ad = DEV_ADAPTER(dev), best = 0;
    UINT total = IDirect3D9_GetAdapterModeCount(DEV_D3D(dev), ad, D3DFMT_X8R8G8B8);
    for (UINT m = 0; m < total; m++) {                 /* desktop rate, else the highest */
        D3DDISPLAYMODE dm;
        if (FAILED(IDirect3D9_EnumAdapterModes(DEV_D3D(dev), ad, D3DFMT_X8R8G8B8, m, &dm))) continue;
        if ((int)dm.Width != w || (int)dm.Height != h) continue;
        if (dm.RefreshRate == g_desktop.RefreshRate) { best = dm.RefreshRate; break; }
        if (dm.RefreshRate > best) best = dm.RefreshRate;
    }
    if (!best) return 0;
    *(int *)(dev + 0x34) = *(int *)(dev + 0x190) = *(int *)(dev + 0x1C8) = w;
    *(int *)(dev + 0x38) = *(int *)(dev + 0x194) = *(int *)(dev + 0x1CC) = h;
    *(UINT *)(dev + 0x1F8) = best;
    logf_("display mode %d: %dx%d %u Hz", index, w, h, best);
    return 1;
}

static void install_display(void)
{
    static const BYTE bm[] = { 0x55,0x8B,0xEC,0x81,0xEC,0x4C,0x01,0,0, 0x89,0x8D,0xC0,0xFE,0xFF,0xFF };
    static const BYTE sm[] = { 0x55,0x8B,0xEC,0x83,0xEC,0x28,0x89,0x4D,0xD8,0x8B,0x45,0x08,0x50,0x8B,0x4D,0xD8 };
    static const BYTE st[] = { 0x8B,0x8C,0xC1,0xEC,0x23,0x0E,0x01 };
    static const BYTE pu[] = { 0x55,0x8B,0xEC };
    if (!g_moreModes) { logf_("display fix off (MoreResolutions=0)"); return; }
    if (memcmp((const void *)A_BUILD_MODES, bm, sizeof bm) != 0 ||
        memcmp((const void *)A_SET_MODE, sm, sizeof sm) != 0 ||
        memcmp((const void *)A_START_MODE_LOAD, st, sizeof st) != 0 ||
        memcmp((const void *)A_MODE_PUSH, pu, sizeof pu) != 0) {
        logf_("display fix not active: unknown code");
        return;
    }
    oBuildModes = (tBuildModes)detour(A_BUILD_MODES, 9, (void *)hk_BuildModes);
    write_rel(A_SET_MODE, 0xE9, (void *)hk_SetMode);
    install_mode_list();
    logf_("display fix installed");
}

/* With the 50 fps limit on, the frame hook is the call inside the game's wait
 * code; otherwise hk_FrameLimit does it. */
static void *g_origTimer;
static void (__cdecl *g_padTickPtr)(void) = pad_tick;
static void __attribute__((naked)) stub_FrameTimer(void)
{
    __asm__("pushal\n call *%0\n popal\n jmp *%1" :: "m"(g_padTickPtr), "m"(g_origTimer));
}
static void install_pad(void)
{
    static const BYTE sig[] = { 0x8B,0x0D,0xA8,0x6C,0x28,0x01, 0x89,0x4D,0xCC, 0x8B,0x55,0xCC, 0x8B,0x02,
                                0x8B,0x4D,0xCC, 0x8B,0x50,0x68, 0xFF,0xD2 };
    static const BYTE lim[] = { 0xC7,0x45,0xE4,0x14,0,0,0, 0xE8 };
    if (!g_padMenus) { logf_("gamepad fix off (GamepadInStartMenu=0)"); return; }
    if (memcmp((const void *)A_INPUT_USERS_LOAD, sig, sizeof sig) != 0) {
        logf_("gamepad fix not active: unknown code");
        return;
    }
    if (memcmp((const void *)A_LIMITER, lim, sizeof lim) == 0) {
        g_origTimer = (void *)(A_LIMITER + 12 + *(LONG *)(A_LIMITER + 8));
        write_rel(A_LIMITER + 7, 0xE8, (void *)stub_FrameTimer);
    }
    g_padOn = 1;
    logf_("gamepad fix installed");
}

/* The game ties its main thread to processor 0, where it has to share with
 * everything else that runs there. Under Wine the threads it starts inherit
 * that, so half the game ends up on one core. */
static void install_all_cores(void)
{
    static const BYTE sig[] = { 0x6A,0x01, 0xFF,0x15,0x58,0xB0,0x02,0x01, 0x50, 0xFF,0x15,0x5C,0xB0,0x02,0x01 };
    BYTE nop[sizeof sig];
    if (!g_allCores) { logf_("processor fix off (AllProcessorCores=0)"); return; }
    if (memcmp((const void *)A_PIN_MAIN, sig, sizeof sig) != 0) {
        logf_("processor fix not active: unknown code");
        return;
    }
    memset(nop, 0x90, sizeof nop);
    write_code(A_PIN_MAIN, nop, sizeof nop);
    logf_("processor fix installed");
}

/* ------------------------------------------------------------------ */
/* Save folder                                                         */
/* The game asks for the Documents path in the Windows code page and   */
/* ignores errors. Characters outside that code page become "?", which */
/* is not a valid path, so nothing can be saved. The path stays exactly */
/* as it was when it works; otherwise use the folder's short (8.3)     */
/* name, or Public Documents when there is none.                       */
/* ------------------------------------------------------------------ */
static int save_dir_in(int csidl, char *out)
{
    WCHAR w[MAX_PATH + 48], s[MAX_PATH + 48];
    BOOL lost = FALSE;
    if (SHGetFolderPathW(NULL, csidl | CSIDL_FLAG_CREATE, NULL, 0, w) != S_OK || !w[0]) return 0;
    wcscat(w, L"\\Disney Interactive Studios");
    CreateDirectoryW(w, NULL);
    wcscat(w, L"\\Toy Story 3\\");
    CreateDirectoryW(w, NULL);
    if (GetFileAttributesW(w) == INVALID_FILE_ATTRIBUTES) return 0;
    /* the game adds "savedata\savedata_1" and has room for 255 characters */
    if (WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w, -1, out, 220, NULL, &lost) && !lost) return 1;
    DWORD n = GetShortPathNameW(w, s, MAX_PATH);
    lost = FALSE;
    if (n && n < MAX_PATH &&
        WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, s, -1, out, 220, NULL, &lost) && !lost) return 2;
    return 0;
}

static void __cdecl hk_SaveDir(void)
{
    char dir[MAX_PATH];
    int how = save_dir_in(CSIDL_PERSONAL, dir);
    if (!how && save_dir_in(CSIDL_COMMON_DOCUMENTS, dir)) how = 3;
    if (!how) { dir[0] = 0; how = 4; }                 /* as the original: game folder */
    strcpy((char *)A_SAVE_DIR, dir);
    static const char *const k_how[] = { "", "Documents", "Documents (short name)",
                                         "Public Documents", "game folder" };
    logf_("save folder: %s", k_how[how]);
}

static void install_save_dir(void)
{
    static const BYTE sig[] = { 0x55,0x8B,0xEC,0x81,0xEC,0x10,0x01,0,0, 0x89,0x8D,0xF0,0xFE,0xFF,0xFF,
                                0x68,0x60,0xFE,0x0D,0x01 };
    if (!g_fixSaveDir) { logf_("save folder fix off (FixSaveFolder=0)"); return; }
    if (memcmp((const void *)A_SAVE_DIR_FN, sig, sizeof sig) != 0) {
        logf_("save folder fix not active: unknown code");
        return;
    }
    write_rel(A_SAVE_DIR_FN, 0xE9, (void *)hk_SaveDir);
    if (*(char *)A_SAVE_DIR) hk_SaveDir();             /* installed late: path already made */
    logf_("save folder fix installed");
}

/* ------------------------------------------------------------------ */
/* Install                                                             */
/* ------------------------------------------------------------------ */
typedef struct { DWORD addr; const char *hex; } Sig;
static const Sig k_sigs[] = {
    { A_CAT_SETVOLUME,    "558BEC83EC0C894DF48B45F4F30F104508F30F594018" },
    { A_DIALOG_DUCK,      "558BEC51A11C4A28018945FC6A018B4DFCE88AEAC9FFD84D08" },
    { A_DLG_LOAD_1,       "F30F108174040000F30F590564782601F30F5905E4331001" },
    { A_DLG_LOAD_2,       "F30F108274040000F30F5905E4331001" },
    { A_DLG_LOAD_3,       "F30F108274040000F30F5905E4331001" },
    { A_SND_ADDITEM_CALL, "E88B8C0100" },
    { A_SND_ADDITEM_CALL - 0x11, "68B86B0901" },          /* push "Win32Wii_Scn_SoundVolume" */
    { A_SND_SETINIT_CALL, "E8EF1103008BE55DC3" },
    { A_SND_VTABLE + 0x90, "50D95600" },                /* -> 0x0056D950 */
    { A_SND_VTABLE + 0xD0, "B0DC5600" },                /* -> 0x0056DCB0 */
    { A_SND_ATTACH_THUNK, "E9BB3CD600" },
    { A_PC_ATTACHSLIDER,  "558BEC81EC20010000898DE0FEFFFF" },
    { A_APPLY_DEV,        "A1CC9128018B480C" },
    { A_DEV_MODELIST_FN,  "8B8014020000" },
    { A_LOCALIZE,         "558BEC81EC14080000898DECF7FFFF6814AC1001" },
    { A_DEF_SFX_LOAD,     "F30F1005E4331001F30F11410C" },
    { A_DEF_MUS_LOAD,     "F30F1005E4331001F30F114208" },
    { A_APPLY_SETTINGS,   "558BEC81EC94000000898D74FFFFFF" },
};

static int hex2bytes(const char *h, BYTE *out)
{
    int n = 0;
    while (h[0] && h[1]) { unsigned v; sscanf(h, "%2x", &v); out[n++] = (BYTE)v; h += 2; }
    return n;
}

static int signatures_ok(int verbose)
{
    for (size_t i = 0; i < sizeof k_sigs / sizeof k_sigs[0]; i++) {
        BYTE b[64]; int n = hex2bytes(k_sigs[i].hex, b);
        if (!bytes_equal(k_sigs[i].addr, b, n)) {
            if (verbose) logf_("signature mismatch at %08lX", (unsigned long)k_sigs[i].addr);
            return 0;
        }
    }
    return 1;
}

static void resolve_fmod(void)
{
    HMODULE ev = GetModuleHandleA("fmod_event.dll"), ex = GetModuleHandleA("fmodex.dll");
    if (ev) {
        fEC_GetNumCategories   = (pEC_GetNumCategories)GetProcAddress(ev, "_FMOD_EventCategory_GetNumCategories@8");
        fEC_GetCategoryByIndex = (pEC_GetCategoryByIndex)GetProcAddress(ev, "_FMOD_EventCategory_GetCategoryByIndex@12");
        fEC_SetVolume          = (pEC_SetVolume)GetProcAddress(ev, "_FMOD_EventCategory_SetVolume@8");
        fEC_GetChannelGroup    = (pEC_GetChannelGroup)GetProcAddress(ev, "_FMOD_EventCategory_GetChannelGroup@8");
    }
    if (ex) {
        fCG_GetSystemObject = (pCG_GetSystemObject)GetProcAddress(ex, "FMOD_ChannelGroup_GetSystemObject");
        fSys_CreateDSP      = (pSys_CreateDSP)GetProcAddress(ex, "FMOD_System_CreateDSP");
        fCG_AddDSP          = (pCG_AddDSP)GetProcAddress(ex, "FMOD_ChannelGroup_AddDSP");
    }
    if (!fEC_GetNumCategories || !fEC_GetCategoryByIndex || !fEC_SetVolume)
        fEC_GetNumCategories = NULL, logf_("FMOD event API not found: SFX/voice separation disabled");
    if (!fEC_GetChannelGroup || !fCG_GetSystemObject || !fSys_CreateDSP || !fCG_AddDSP)
        fCG_AddDSP = NULL, logf_("FMOD DSP API not found: voice capped at the original full level");
}

static void install(void)
{
    if (g_installed) return;
    g_installed = 1;
    resolve_fmod();

    /* Dialog sources: use 1.0 instead of the SFX level */
    static const BYTE absOne[] = { 0xF3, 0x0F, 0x10, 0x05, 0xE4, 0x33, 0x10, 0x01 };
    write_code(A_DLG_LOAD_1, absOne, sizeof absOne);
    write_code(A_DLG_LOAD_2, absOne, sizeof absOne);
    write_code(A_DLG_LOAD_3, absOne, sizeof absOne);
    /* dialog players: volume = x (was SFX level * x):  fld [esp+4]; ret */
    static const BYTE duck[] = { 0xD9, 0x44, 0x24, 0x04, 0xC3 };
    write_code(A_DIALOG_DUCK, duck, sizeof duck);

    /* New default music/sound level */
    BYTE ld[8] = { 0xF3, 0x0F, 0x10, 0x05 };
    *(DWORD *)(ld + 4) = (DWORD)&g_newDefault;
    write_code(A_DEF_SFX_LOAD, ld, 8);
    write_code(A_DEF_MUS_LOAD, ld, 8);

    /* Menu */
    write_rel(A_SND_ADDITEM_CALL, 0xE8, (void *)hk_AddSoundItem);
    write_rel(A_SND_SETINIT_CALL, 0xE8, (void *)hk_SetInitialSound);
    write_rel(A_SND_ATTACH_THUNK, 0xE9, (void *)hk_AttachSliders);

    oCatSetVolume = (tCatSetVolume)detour(A_CAT_SETVOLUME, 6, (void *)hk_CatSetVolume);
    write_ptr(A_SND_VTABLE + 0x90, (void *)hk_OnExit);
    write_ptr(A_SND_VTABLE + 0xD0, (void *)hk_Tick);
    oLocalize     = (tLocalize)detour(A_LOCALIZE, 9, (void *)hk_Localize);
    oApply        = (tApply)detour(A_APPLY_SETTINGS, 9, (void *)hk_Apply);

    install_sound_fix();
    install_flicker_fix();
    install_frame_rate();
    install_display();
    install_pad();
    install_all_cores();
    install_save_dir();

    CreateThread(NULL, 0, save_thread, NULL, 0, NULL);
    logf_("installed (voice slider %.3f, gain %.3f)", (double)g_voicePos, (double)g_voiceGain);
}

/* Writes the ini once the voice slider has been still for 0.5 s (file I/O only). */
static DWORD WINAPI save_thread(LPVOID p)
{
    (void)p;
    for (;;) {
        Sleep(250);
        if (g_dirty && GetTickCount() - g_changeTick > 500) {
            g_dirty = 0;
            save_ini();
            logf_("voice slider %.3f (gain %.3f) saved", (double)g_voicePos, (double)g_voiceGain);
        }
        static DWORD lastStat;
        if (g_debug && g_dspState == 1 && GetTickCount() - lastStat > 5000) {
            lastStat = GetTickCount();
            LONG n = InterlockedExchange(&g_dspCalls, 0);
            if (g_dspPeakIn > 0.0f)
                logf_("dialog DSP: %ld blocks, peak in %.3f -> out %.3f", (long)n,
                      (double)g_dspPeakIn, (double)g_dspPeakOut);
            g_dspPeakIn = g_dspPeakOut = 0.0f;
        }
    }
    return 0;
}

static DWORD WINAPI wait_thread(LPVOID p)
{
    (void)p;
    for (int i = 0; i < 600; i++) {                  /* up to 60 s for packed exes */
        Sleep(100);
        if (signatures_ok(0)) { install(); return 0; }
    }
    signatures_ok(1);
    logf_("unsupported Game-TS3.exe: mod not active");
    MessageBoxA(NULL, "Toy Story 3 PC Original Fixes: this Game-TS3.exe version is not supported.\n"
                      "The game will run without the voice slider. See TS3VoiceVolume.log.",
                "Toy Story 3 PC Original Fixes", MB_OK | MB_ICONWARNING);
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    (void)r;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = h;
        DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, g_iniPath, MAX_PATH);
        char *dot = strrchr(g_iniPath, '.');
        if (dot) *dot = 0;
        snprintf(g_logPath, MAX_PATH, "%s.log", g_iniPath);
        strncat(g_iniPath, ".ini", MAX_PATH - strlen(g_iniPath) - 1);
        DeleteFileA(g_logPath);
        logf_("Toy Story 3 PC Original Fixes " MOD_VERSION);
        load_ini();
        if (signatures_ok(0)) install();
        else CreateThread(NULL, 0, wait_thread, NULL, 0, NULL);
    } else if (reason == DLL_PROCESS_DETACH) {
        if (g_dirty) save_ini();
    }
    return TRUE;
}
