/* SPDX-License-Identifier: GPL-3.0-only */
/* DUB-1 UI: the panel and the screen. Part of the unity build (after gfx.c and project.c); the host
 * simulator includes it too.
 *
 *   keys           the scale: each key adds or removes its note from the pool (the root stays)
 *   PLAY           plays / rests                   EDIT  tapped: the CHORDS page (eight slots: KNOB 1 the slot, the
 *                  keys its root, KNOB 2 its kind, KNOB 3 its type, KNOB 4 Play: Endless or Loop); held: the next chord
 *   REC            tapped: DUB HOLD (the echo repeats what it holds, the chord holds); held: the EFFECTS grid, played
 *                  on the white keys while they're held
 *   OCT- / OCT+    on the Sequence's, the Lead's and Sequence 2's pages: its octave, a step a press (both held 5 s:
 *                  the update mode)
 *   SEL            PERFORM: the keys mute (white 1-5) and solo (black 1-5) the layers and, held, make the dub moves
 *                  (white 7-11); the knobs the master actions (Filter, Dub, Energy, Space), with white 6 held the mix
 *   SELECT         a layer's pages: its level (elsewhere nothing)   ALGORITHM the voice, the walk
 *                  (Chords), the noise's character                    PRESETS the piece
 *   FX ENV LFO GLO / HOME SAVE ARP SEQ   the pages: SPACE, CHORD, BASS, SETUP / DUB, NOISE, PINGS, DRUMS
 *   KNOB 1-4       the page's four values
 *   GLO held       saves (it also saves by itself a few seconds after a change, while resting);
 *                  held on 1.5 s: the piece back to its recipe */
#include "../dsp/fastmath.h"

/* the pages, one a layer (a button each, NPAGES; the Noise page, V_NSND, SAVE's); the header's dots show them in the
 * panel's order, PAGE_ORDER below (the view numbers stay as they were: the tests use them) */
/* (past NPAGES, on no button of their own: V_MIX, PERFORM's knobs, the four layers' levels; the layers' sound
 * pages, the layer's button pressed again) */
enum { V_DUB, V_CHORD, V_TEXTURE, V_BASS, V_DRUMS, V_SPACE, V_SETUP, NPAGES, V_MIX = NPAGES, V_CSND, V_PSND, V_BSND,
       V_DSND, V_CFM, V_PFM, V_BFM, V_CHORDS, V_PAT, V_PERF, V_KEY, V_NSND, V_ESND, V_NSND2, V_ARC, V_SMOVE, V_S2MOVE, V_AMOVE,
       V_LSTYLE, V_SET, V_TUNE, NVIEWS };    /* (1.4) V_SET: the journey's set list, GLO a third time; (1.11) V_TUNE:
                                             * the Bar and Just, HOME a third time */
/* (V_PERF: PERFORM's knobs, the master actions; V_MIX while white 6 is held. V_KEY: HOME again, the key and the
 * tempo, the Dub page's second) */
static const char *const VIEW_NAME[NVIEWS] = {"Aisling", "Drone", "Sequence", "Lead", "Sequence 2", "Space", "Setup",
                                              "Mix", "Drone sound", "Seq sound", "Lead sound", "Seq2 sound",
                                              "Drone move", "Repeats", "Lead move", "Chords", "Pattern", "Perform", "Key",
                                              "Atmosphere", "Echo", "Atmos sound", "Arc", "Seq move", "Seq2 move",
                                              "Atmos move", "Lead style",
#ifdef AISLING_FX
                                              "Pedals",
#else
                                              "Journey",
#endif
                                              "Bar & Just"};
#define B_NONE 0xFFu
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_ARP, B_LFO, B_SEQ, B_FX, B_GLO, B_NONE, B_NONE, B_NONE, B_NONE,
                                         B_NONE, B_NONE, B_NONE, B_NONE, B_NONE, B_NONE, B_NONE, B_NONE, B_SAVE, B_NONE, B_NONE,
                                         B_NONE, B_NONE, B_NONE, B_NONE, B_NONE, B_NONE, B_NONE};
static int sound_of(int v) { return v == V_CHORD ? V_CSND : v == V_TEXTURE ? V_PSND : v == V_BASS ? V_BSND : v == V_DRUMS ? V_DSND : -1; }
static int fm_of(int v) { return v == V_TEXTURE ? V_PFM : -1; }   /* (BERLIN: no FM pages; the Sequence's third, its
                                                                   * Repeats, in the Ping FM page's place) */
static int parent_of(int v)
{
    return v == V_CSND || v == V_CFM ? V_CHORD : v == V_PSND || v == V_PFM || v == V_SMOVE ? V_TEXTURE
         : v == V_BSND || v == V_LSTYLE || v == V_BFM ? V_BASS : v == V_DSND || v == V_PAT || v == V_S2MOVE ? V_DRUMS : -1;
}
static int next_page(int v)                      /* (BERLIN) a layer's button again: its next page, the last back to the
                                                  * first (the Move page, the filter motion's, last) */
{
    switch (v) {
    case V_CSND: return V_CFM;
    case V_PSND: return V_PFM;
    case V_PFM: return V_SMOVE;
    case V_BSND: return V_LSTYLE;                /* (AISLING: how it plays, Ornament's page, before its Move) */
    case V_LSTYLE: return V_BFM;
    case V_DSND: return V_PAT;
    case V_PAT: return V_S2MOVE;
    default: return parent_of(v);
    }
}
static int atm_view(int v) { return v == V_NSND || v == V_NSND2 || v == V_AMOVE; }   /* (the Atmosphere's pages) */
static int page_of(int v)                        /* a sound page: its layer's; the Echo page: Space's */
{
    return v == V_KEY || v == V_TUNE ? V_DUB : v == V_ESND ? V_SPACE : v == V_NSND2 || v == V_AMOVE ? V_NSND : v == V_ARC || v == V_SET ? V_SETUP
         : parent_of(v) >= 0 ? parent_of(v) : v;
}
/* the header's dots, as the buttons sit on the panel: FX ENV LFO GLO, then HOME SAVE ARP SEQ (SELECT's round once) */
#define NROUND 8
static const uint8_t PAGE_ORDER[NROUND] = {V_SPACE, V_CHORD, V_BASS, V_SETUP, V_DUB, V_NSND, V_TEXTURE, V_DRUMS};
/* (0.5) each round stop's pages, in the order its button steps through them: the dots at the knob rule's right end */
#define NO_PAGE 0xFFu
static const uint8_t PAGE_RUN[NROUND][4] = {
    {V_SPACE, V_ESND, NO_PAGE, NO_PAGE},   {V_CHORD, V_CSND, V_CFM, NO_PAGE},
#ifdef AISLING_FX                                /* (FX-1: no piece, so no Arc, and no Bar and Just page) */
    {V_BASS, V_BSND, V_LSTYLE, V_BFM},     {V_SETUP, V_SET, NO_PAGE, NO_PAGE},
    {V_DUB, V_KEY, NO_PAGE, NO_PAGE},
#else
    {V_BASS, V_BSND, V_LSTYLE, V_BFM},     {V_SETUP, V_ARC, V_SET, NO_PAGE},
    {V_DUB, V_KEY, V_TUNE, NO_PAGE},
#endif
    {V_NSND, V_NSND2, V_AMOVE, NO_PAGE},
    {V_TEXTURE, V_PSND, V_PFM, V_SMOVE},   {V_DRUMS, V_DSND, V_PAT, V_S2MOVE},
};
static int page_dots(int v, int *at)             /* how many pages v's button has (0: v is on none), and which is v */
{
    int r, j, n;
    for (r = 0; r < NROUND; r++)
        if (PAGE_ORDER[r] == page_of(v))
            break;
    if (r == NROUND || page_of(v) == V_MIX || page_of(v) == V_PERF)
        return 0;
    for (j = n = 0; j < 4; j++)
        if (PAGE_RUN[r][j] != NO_PAGE) {
            if (PAGE_RUN[r][j] == v)
                *at = j;
            n++;
        }
    return n;
}
/* the layer a page is (SELECT: its level; OCT- / OCT+: its octave): the Chord, Pings, Bass, Drums and Noise pages
 * and their sound, FM and Pattern pages; -1 elsewhere (the Chords page too) */
#define NLAYER 5
static int oct_layer(int v)
{
    v = parent_of(v) >= 0 ? parent_of(v) : v;
    return v == V_CHORD ? 0 : v == V_TEXTURE ? 1 : v == V_BASS ? 2 : v == V_DRUMS ? 3 : atm_view(v) ? 4 : -1;
}
/* the four knobs of each page: a parameter, or one of these; and what the knob is called there */
enum { K_LEDS = 200, K_CPU, K_NONE, K_SLOT, K_CQ, K_CX,    /* (the Chords page: the slot, and its kind and type) */
       K_LANE, K_LCH,                                        /* (the Pattern page: the lane, and its chance) */
       K_FILTER, K_DUB, K_ENERGY, K_SPACE,                   /* the master actions (EN_MAC_*), in that order */
       K_MODE,                                               /* (the Key page: the mode, as ALGORITHM sets it) */
       K_PLAY,                                               /* (the Chords page: Endless or Loop, P_PMODE's bit 2) */
       K_SAVE,                                               /* (Setup: a turn saves; it shows whether it's saved) */
       K_CHORUS,
       K_JRP, K_JRIN, K_DAY
#ifdef AISLING_FX
       , K_FXDRY                                              /* (AISLING FX-1: the computer's sound, undressed) */
       , K_PED0, K_PED1, K_PED2, K_PED3                      /* (.. a pedal's four knobs, on HOME) */
       , K_FXIN                                               /* (.. Setup: the sound from the computer, or a sound card) */
#endif
       , K_SCR                                               /* (1.4.1) the screen, dark or light: saved, as Lights */
     };
#define NDAY 4                                   /* (1.4) the day: off, or a whole day in 20 minutes, 1 hour, 3 hours */
static const char *const DAY_NAME[NDAY] = {"Off", "20 min", "1 hour", "3 hours"};
static void dy_set(int v);
enum { DUMMY_K_END = 0 };                                      /* (1.4, the Set list page: the piece, and whether it's in) */                                           /* (1.3, PERFORM: the output's chorus, never saved) */
static const char *const LANE_NAME[EN_NDRUM] = {"Steps", "Steps 2", "Octaves", "Octaves 2", "Skips"};   /* (BERLIN:
                                                  * the Sequence's and Sequence 2's) */
static int lane_seq(int d) { return d == 1 || d == 3; }   /* (a lane's sequence: its accents, its chance) */
_Static_assert(P_NPARAMS <= K_LEDS, "the knobs' own codes must come after the parameters");
static const uint16_t VIEW_KNOB[NVIEWS][4] = {
#ifdef AISLING_FX                                /* (nothing to evolve: the filter, the two sends and the dry) */
    {K_FILTER, P_ECHO, P_REVERB, K_FXDRY},
#else
    {K_FILTER, P_EVOLVE, P_MOTION, P_DRIFT},
#endif
    {P_PEDAL, P_CRES, P_PHASER, P_CATT},          /* (BERLIN) the Drone */
    {P_DENSITY, P_SEQOCT, P_SEQLEN, P_SEQGRID},  /* the Sequence */
    {P_LDENS, P_LOCT, P_ORN, P_VIB},             /* (the Lead; AISLING: Ornament for Glide, on Lead style) */
    {P_SCH1, P_SEQ2OCT, P_SEQ2LEN, P_SEQ2},      /* (Sequence 2) */
    {P_ECHO, P_ETIME, P_FEEDBACK, P_REVERB},
#ifdef AISLING_FX                                /* (no voice to tune: where the sound comes from) */
    {K_FXIN, K_SCR, K_LEDS, K_SAVE},
#else
    {P_TUNE, P_MIDI, K_LEDS, K_SAVE},
#endif
    {P_CHORD, P_SEQ, P_LEAD, P_SEQ2},
    {P_CCOL, P_DREL, P_DRREV, P_DRECHO},        /* the Drone's sound */
    {P_CUTOFF, P_DECAY, P_SQREV, P_SQECHO},      /* the Sequence's sound */
    {P_LTONE, P_LATT, P_LDREV, P_LDECHO},        /* the Lead's sound */
    {P_S2CUT, P_S2DEC, P_S2REV, P_S2ECHO},       /* Sequence 2's sound */
    {P_MW0, P_MT0, P_MR0, P_MI0},                /* the Drone's Move (ENV, a third time) */
    {P_TAPA, P_TAPAT, P_TAPB, P_TAPBT},          /* the Sequence's repeats (its third page) */
    {P_MW2, P_MT2, P_MR2, P_MI2},                /* the Lead's Move (LFO, a third time) */
    {K_SLOT, K_CQ, K_CX, K_PLAY},
    {K_LANE, P_SACCENT, K_LCH, P_SMODE},
    {K_FILTER, K_DUB, K_ENERGY, K_CHORUS},        /* (Wet, Energy: offsets for playing; (1.3) Chorus the same. Sweep,
                                                   * here till 1.3, is the Sequence's Move page's Width) */
    {P_TEMPO, P_ROOT, K_MODE, P_TRANS},
    {P_NGRAIN, P_NWIDTH, P_NDRIFT, P_NROOM},       /* the Atmosphere */
    {P_EBLUR, P_ETONE, P_EWIDTH, P_SIZE},
    {P_NCOL, P_NTUNE, P_NPLATE, P_NECHO},      /* its space */
    {P_LDIN, P_BRIDGE, P_ARC, P_LMEM},         /* the Arc (GLO again): how the piece builds (the intros are each
                                                  * layer's, on its Move page), and how much the Lead keeps its ideas */
    {P_MW1, P_MT1, P_MR1, P_MI1},                /* the Sequence's Move (ARP, a fourth time; its Width is Sweep) */
    {P_MW3, P_MT3, P_MR3, P_MI3},                /* Sequence 2's Move (SEQ, a fourth time) */
    {P_MW4, P_MT4, P_MR4, P_MI4},                /* the Atmosphere's Move (SAVE, a third time) */
    {P_ORN, P_GLIDE, P_VIB, P_LMEM},             /* (AISLING) Lead style (LFO, a third time): how it plays; Memory
                                                  * as on the Arc page */
#ifdef AISLING_FX
    {K_JRP, K_NONE, K_NONE, K_NONE},             /* (FX-1: the pedals' list) */
#else
    {K_JRP, K_JRIN, K_SCR, K_DAY},              /* (1.4) the Journey (GLO, a third time): its pieces; the day */
#endif
    {P_BAR, P_JUST, K_NONE, K_NONE},            /* (1.11) HOME a third time: the piece's bar, and Just */
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
#ifdef AISLING_FX
    {"Filter", "Echo", "Reverb", "Dry"},
#else
    {"Filter", "Evolve", "Motion", "Drift"},
#endif
    {"Pedal", "Reso", "Phaser", "Attack"},
    {"Density", "Octave", "Length", "Grid"},
    {"Phrases", "Octave", "Ornament", "Vibrato"},
    {"Chance", "Octave", "Length", "Level"},
    {"Echo", "Echo time", "Feedback", "Reverb"},
#ifdef AISLING_FX
    {"Input", "Screen", "Lights", "Save"},
#else
    {"Tune", "MIDI out", "Lights", "Save"},
#endif
    {"Drone", "Seq", "Lead", "Seq 2"},
    {"Colour", "Release", "Reverb", "Echo"},
    {"Cutoff", "Decay", "Reverb", "Echo"},
    {"Tone", "Attack", "Reverb", "Echo"},
    {"Cutoff", "Decay", "Reverb", "Echo"},
    {"Width", "Time", "Rate", "Intro"},
    {"Repeat A", "A time", "Repeat B", "B time"},
    {"Width", "Time", "Rate", "Intro"},
    {"Slot", "Chord", "Type", "Play"},
    {"Lane", "Accent", "Chance", "Play"},
    {"Filter", "Wet", "Energy", "Chorus"},
    {"Tempo", "Root", "Mode", "Transpose"},
    {"Density", "Width", "Drift", "Air"},
    {"Blur", "Tone", "Width", "Size"},
    {"Colour", "Ring", "Reverb", "Echo"},
    {"Lead in", "Bridge", "Arc", "Memory"},
    {"Width", "Time", "Rate", "Intro"},
    {"Width", "Time", "Rate", "Intro"},
    {"Width", "Time", "Rate", "Intro"},
    {"Ornament", "Glide", "Vibrato", "Memory"},
#ifdef AISLING_FX
    {"Pedal", "", "", ""},
#else
    {"Piece", "In set", "Screen", "Day"},
#endif
    {"Bar", "Just", "", ""},
};
/* what each knob does, a line: on the rule above the knobs while it's being turned (in capitals; each fits the
 * rule's 228 px, and every view has its row: the host's expect helpfit) */
_Static_assert(NVIEWS == 29, "a view added: its KNOB_HELP row too");
static const char *const KNOB_HELP[NVIEWS][4] = {   /* (BERLIN's, a row a view, V_DUB .. V_ARC) */
#ifdef AISLING_FX
    {"Down shuts, up opens; Off mid", "How much goes into the echo", "How much goes into the plate", "The sound itself; 0 is all wet"},
#else
    {"Down shuts, up opens; Off mid", "How often a step changes", "How much, and the sections' pace", "Bars before the chord moves on"},
#endif
    {"The root an octave under", "The filter's resonance", "The slow phaser's depth", "How slowly the chord swells in"},
    {"How many of the steps sound", "Two octaves down to two up", "Steps before it returns", "Eighths, or sixteenths"},
    {"How often it plays a phrase", "Two octaves down to one up", "Cuts, rolls, slides: how often", "How deep the late vibrato"},
    {"How likely each note plays", "Its octave (Motion moves it a while)", "Steps: a step short, it drifts", "Its level"},
    {"How much goes into the echo", "The echo's time: 1/8 to a bar", "How long the repeats go on", "How much goes into the plate"},
#ifdef AISLING_FX
    {"A computer, or a USB sound card", "Dark, on black; or light, on white", "The keys' and buttons' lights", "A turn saves the pedals"},
#else
    {"Fine tuning, in cents", "Notes and clock out over MIDI", "The keys' and buttons' lights", "A turn saves all eight pieces"},
#endif
    {"The Drone's level", "The Sequence's level", "The Lead's level", "Sequence 2's level"},
    {"Darker, or brighter and wider", "How long it fades at a change", "How much goes into the plate", "How much goes into the echo"},
    {"The filter: dark to bright", "How long each note rings", "How much goes into the plate", "How much goes into the echo"},
    {"Dark and soft, or bright", "How slowly a note swells in", "How much goes into the plate", "How much goes into the echo"},
    {"The filter: dark to bright", "How long each note rings", "How much goes into the plate", "How much goes into the echo"},
    {"How far its filter wanders", "How long one move takes", "How often a new move starts", "Bars its filter takes to open"},
    {"Each note again, as loud: 100", "When: a dotted eighth, classic", "A second repeat, into rests", "When the second comes"},
    {"How far its tone wanders: gently", "How long one move takes", "How often a new move starts", "Bars its tone takes to open"},
    {"The slot you're writing", "Its kind (Empty: a gap)", "Triad, 6, 7, Maj7, 9, 11, Add9", "Endless, or the slots in a loop"},
    {"The lane you're writing", "How much quieter off the root", "How likely the lane's steps play", "Auto patterns, or your own"},
    {"Down shuts, up opens; Off mid", "The whole music dry, or drowned", "Sparser, or busier", "The whole music, thickened"},
    {"Beats a minute", "The key's root note", "The scale: Minor, Major, ...", "How the steps follow the chord"},
    {"How busy it is", "Mono, to wide", "How quickly it changes", "The air under it"},
    {"Clean repeats, to a dissolving wash", "The repeats darker, or brighter", "The echo mono, to wide", "How long the plate rings"},
    {"Darker, or brighter", "How much it rings", "How much goes into the plate", "How much goes into the echo"},
    {"Bars before the Lead may start", "How far the bridge moves filters", "The Sequence's long rise: 0 none", "How much the Lead keeps its ideas"},
    {"How far its filter wanders", "How long one move takes", "How often a new move starts", "Bars its filter takes to open"},
    {"How far its filter wanders", "How long one move takes", "How often a new move starts", "Bars its filter takes to open"},
    {"How far its filter wanders", "How long one move takes", "How often a new move starts", "Bars its filter takes to open"},
    {"Cuts, rolls, slides: how often", "How long it slides, note to note", "How deep the late vibrato", "How much the Lead keeps its ideas"},
#ifdef AISLING_FX
    {"Which pedal you play through", "", "", ""},
#else
    {"Which piece: the journey's list", "The journey plays it, or passes", "Dark, on black; or light, on white", "Dawn to night: light and weather"},
#endif
    {"4/4, or nine: slip jig, aksak", "Notes in tune with the drone", "", ""},
};
#ifdef AISLING_FX
#define FX_CARD_MS 20000u                        /* a start on Card: how long the card is looked for */
uint8_t fx_card_keep;
static uint8_t fx_card_wait;
static uint32_t fx_card_t;
/* a pedal's knobs in place of HOME's while it is in use */
#define NPED EN_NPED
static const char *const PED_NAME[NPED] = {"FX-1", "Undertoad", "Snailmale", "Man-Moth", "Pygmalion", "Newtral", "L-ion", "Mogpie", "Satyr"};
static const char *const MOTH_TYPE[EN_MOTHS] = {"Chorus", "Flange", "Phase", "Trem", "Vibrato", "Warble", "Lo-fi"};
static const char *const LION_VOICE[EN_LIONS] = {"Organ", "Neon", "Robot", "Choir"};
static const char *const MOG_TRICK[EN_MOGS] = {"Back", "Stutter", "Chirp", "All"};
static const char *const PED_LABEL[NPED][4] = {{0}, {"Sink", "Decay", "Wah", "Dry"}, {"Hold", "Fade", "Tone", "Dry"},
                                                 {"Type", "Speed", "Depth", "Dry"}, {"Drive", "Fuzz", "Tone", "Dry"},
                                                 {"Time", "Repeats", "Wear", "Dry"}, {"Voice", "Glow", "Tail", "Dry"},
                                                 {"Trick", "Size", "Chance", "Dry"}, {"Buzz", "Ring", "Drone", "Dry"}};
static const char *const PED_HELP[NPED][4] = {{0},
    {"How far the tail sinks: 100, an octave", "How long the tail rings",
     "Left rocks slowly, right by the pluck", "The sound itself; 0 is all wet"},
    {"How loud the held chord is", "How long it lasts; 100, for ever",
     "Left dark, right bright", "The sound itself; 0, the drone alone"},
    {"Seven ways to sway", "How fast it sways", "How far it sways; 0, not at all", "The sound itself; 0 is all wet"},
    {"How hard it is pushed", "Left warm and round, right buzzing", "Left dark, right bright", "The clean sound under it"},
    {"How far apart the repeats are", "How many; 100, for ever", "Worn tape: dull and wobbly", "The sound itself; 0, echo only"},
    {"Four synths, played by your strings", "Left dim, right bright", "How long a note rings on", "The sound itself; 0, synth only"},
    {"How he throws your notes back", "How big a bit he takes", "How often he takes one", "The sound itself; 0, his bits only"},
    {"How much the bridge buzzes", "How long the other strings ring", "Low strings, plucked as you pluck", "The sound itself; 0, all sitar"}};
/* its own colours, by night and by day alike: soft ones on a light panel, 0xRRGGBB, shaded and dithered to the screen's
 * 565 so a gradient has no bands */
static const struct {
    uint32_t top, bot;
    uint16_t ink, hot, lit, off, edge, well, wel2, in, in2;
} PED_SKIN[NPED] = {
    {0},
    {0xDFF6E7, 0x9CCFBF, RGB(14, 44, 40), RGB(190, 50, 36), RGB(20, 116, 90), RGB(126, 176, 160), RGB(246, 255, 249),
     RGB(116, 168, 152), RGB(138, 188, 172), RGB(34, 146, 112), RGB(232, 116, 78)},
    {0xFFF2E4, 0xECB3AE, RGB(60, 22, 58), RGB(196, 44, 50), RGB(146, 52, 124), RGB(208, 156, 162), RGB(255, 252, 247),
     RGB(200, 144, 150), RGB(216, 164, 168), RGB(208, 96, 74), RGB(136, 78, 180)},
    {0x64646E, 0x0A0A0E, RGB(244, 244, 248), RGB(255, 255, 255), RGB(236, 236, 242), RGB(28, 28, 34), RGB(150, 150, 160),
     RGB(20, 20, 24), RGB(40, 40, 46), RGB(200, 200, 208), RGB(255, 255, 255)},
    {0xE0FBFA, 0x4CB3BB, RGB(12, 47, 61), RGB(204, 40, 82), RGB(168, 72, 15), RGB(64, 159, 166), RGB(250, 252, 255),
     RGB(58, 146, 153), RGB(67, 168, 175), RGB(217, 47, 98), RGB(217, 47, 98)},
    {0xFFF8DE, 0xE9C680, RGB(66, 38, 20), RGB(200, 52, 32), RGB(22, 124, 122), RGB(208, 176, 118), RGB(255, 253, 244),
     RGB(196, 160, 100), RGB(214, 180, 122), RGB(40, 146, 138), RGB(226, 104, 52)},
    {0x303F6F, 0x080E26, RGB(223, 246, 255), RGB(255, 176, 84), RGB(98, 220, 255), RGB(50, 74, 130), RGB(98, 220, 255),
     RGB(34, 45, 90), RGB(38, 50, 96), RGB(116, 204, 234), RGB(255, 162, 74)},
    {0xF5F5F7, 0xA3A9B2, RGB(28, 30, 42), RGB(196, 36, 84), RGB(0, 117, 139), RGB(154, 159, 168), RGB(253, 251, 255),
     RGB(140, 145, 154), RGB(159, 164, 174), RGB(16, 141, 164), RGB(31, 122, 209)},
    {0xFFEEB8, 0xE2A420, RGB(67, 22, 15), RGB(176, 28, 60), RGB(164, 35, 80), RGB(203, 143, 32), RGB(255, 250, 232),
     RGB(192, 137, 24), RGB(206, 151, 38), RGB(15, 125, 120), RGB(176, 31, 92)},
};
#define PED_S PED_SKIN[en_pedal]
static const char *const PED_NO[8] = {"1", "2", "3", "4", "5", "6", "7", "8"};
_Static_assert(NPED - 1 <= 8, "a number a pedal");
static uint16_t ped_rgb(uint32_t c) { return RGB(c >> 16 & 255u, c >> 8 & 255u, c & 255u); }
static int view_knob(int v, int i) { return v == V_DUB && en_pedal ? K_PED0 + i : VIEW_KNOB[v][i]; }
static const char *knob_label(int v, int i) { return v == V_DUB && en_pedal ? PED_LABEL[en_pedal][i] : KNOB_LABEL[v][i]; }
static const char *knob_help(int v, int i) { return v == V_DUB && en_pedal ? PED_HELP[en_pedal][i] : KNOB_HELP[v][i]; }
#else
#define view_knob(v, i) VIEW_KNOB[v][i]
#define knob_label(v, i) KNOB_LABEL[v][i]
#define knob_help(v, i) KNOB_HELP[v][i]
#endif

/* (AISLING 1.8) the screen's colours: green, white and orange, with dark blue for the panels and rules. Off-white text,
 * an orange accent; the layers in their own colours, the Drone green, the Sequence orange, the Lead white, Sequence 2
 * blue, the Atmosphere a warm grey; each with a dark tint for the shapes at rest. (Was Cosmic: lavender, cyan, pink.)
 * (The names stay DUB-1's: K_PAD the Drone, K_BELL the Sequence, K_BASS the Lead, K_PULSE Sequence 2, K_NOISE the
 * Atmosphere.) */
/* (1.4.1) the colours by night (on black) and by day (on bainin white: the same hues, darker, so each reads on it; a
 * tint is pale, not dark; the Lead's white turns a warm dark grey). The Journey page's Screen sets which; proj.light
 * keeps it. */
enum { KC_BG, KC_PANEL, KC_LINE, KC_DIM, KC_TEXT, KC_ACC, KC_BELL, KC_BELL_T, KC_PAD, KC_PAD_T, KC_PULSE, KC_PULSE_T, KC_BASS, KC_BASS_T, KC_FROST, KC_FROST_T, KC_RIM, KC_RIM_T, KC_CLAP, KC_CLAP_T, KC_EIRE, KC_EIRE_O, KC_NOISE, KC_SEA, KC_HEATHER, KC_GORSE, KC_BAININ, KC_N };
static const uint16_t KPAL[2][KC_N] = {
    {RGB(0, 0, 0), RGB(18, 26, 58), RGB(36, 48, 74), RGB(154, 168, 156), RGB(245, 241, 230), RGB(243, 154, 61), RGB(240, 138, 44), RGB(74, 42, 16), RGB(63, 168, 100), RGB(18, 61, 36), RGB(178, 142, 234), RGB(44, 28, 84), RGB(233, 228, 214), RGB(58, 56, 48), RGB(232, 92, 84), RGB(128, 56, 52), RGB(150, 170, 220), RGB(40, 50, 90), RGB(232, 206, 98), RGB(108, 98, 48), RGB(63, 168, 100), RGB(243, 154, 61), RGB(165, 159, 144), RGB(63, 168, 100), RGB(178, 142, 234), RGB(240, 138, 44), RGB(245, 241, 230)},
    {RGB(250, 247, 240), RGB(222, 228, 242), RGB(196, 204, 222), RGB(96, 110, 100), RGB(20, 26, 48), RGB(200, 100, 10), RGB(200, 96, 10), RGB(246, 222, 198), RGB(20, 130, 70), RGB(204, 232, 212), RGB(112, 62, 172), RGB(228, 214, 244), RGB(90, 84, 70), RGB(228, 224, 212), RGB(200, 50, 44), RGB(246, 208, 204), RGB(70, 90, 160), RGB(214, 220, 240), RGB(150, 124, 0), RGB(238, 230, 190), RGB(20, 140, 80), RGB(200, 90, 10), RGB(120, 110, 96), RGB(20, 130, 70), RGB(112, 62, 172), RGB(200, 96, 10), RGB(40, 34, 30)},
};
static const uint16_t *kpal = KPAL[0];
static void pal_sync(void);                      /* kpal as proj.light says, and all drawn again when it changed */
#define K_BG kpal[KC_BG]
#define K_PANEL kpal[KC_PANEL]
#define K_LINE kpal[KC_LINE]
#define K_DIM kpal[KC_DIM]
#define K_TEXT kpal[KC_TEXT]
#define K_ACC kpal[KC_ACC]         /* the accent: the page, the knob being turned, a message's word */
#define K_BELL kpal[KC_BELL]
#define K_BELL_T kpal[KC_BELL_T]
#define K_PAD kpal[KC_PAD]
#define K_PAD_T kpal[KC_PAD_T]
#define K_PULSE kpal[KC_PULSE]
#define K_PULSE_T kpal[KC_PULSE_T]
#define K_BASS kpal[KC_BASS]
#define K_BASS_T kpal[KC_BASS_T]
#define K_FROST kpal[KC_FROST]         /* dub hold */
#define K_FROST_T kpal[KC_FROST_T]
#define K_RIM kpal[KC_RIM]         /* the rim */
#define K_RIM_T kpal[KC_RIM_T]
#define K_CLAP kpal[KC_CLAP]         /* the clap */
#define K_CLAP_T kpal[KC_CLAP_T]
#define K_EIRE kpal[KC_EIRE]         /* (AISLING) the triskele's green */
#define K_EIRE_O kpal[KC_EIRE_O]       /* (AISLING) and the flag's orange: the launch screen's "by" */
#define K_NOISE kpal[KC_NOISE]       /* the noise (its level ring) */

static struct {
    uint8_t view;
    uint8_t perf, perf_from;           /* PERFORM (SEL): the keys play the mutes and the moves, the knobs
                                        * the mix; the page it was started from */
    uint32_t mutes, moves;             /* the layers muted (EN_M_*), the moves held (EN_PF_*) */
    uint32_t solo;                     /* the layers soloed (EN_M_*): the others muted while any is */
    uint8_t chorus;                    /* (1.3) PERFORM's Chorus, 0..100, never saved */
    int8_t mac[EN_NMAC];               /* the master actions (HOME's Filter, PERFORM's knobs): -50..50, never saved */
    uint32_t pheld, platch;            /* (1.3) PERFORM's keys held, and latched (a bit a key, PKEY's) */
    uint32_t pcc;                      /* (1.3) the effects a CC holds, on any page (a bit a key, PKEY's) */
    uint8_t pamt[32], psent[34];       /* (1.4) each key's amount as its CC last had it (64..127), and what the
                                        * engine was last sent (by the engine's numbers; 0: nothing yet, full) */
    uint32_t pnow, pout;               /* every effect sounding (the link's STATE); those by hand, as last sent out */
    uint32_t fx;                       /* the effects held (EN_FX_*), REC's grid */
    uint32_t bfx;                      /* (BERLIN) the grid's effects held on the black keys (EN_FX_*) */
    uint8_t mv;                        /* (BERLIN) the black keys' moves held (EN_MV_*) */
    uint8_t day, shower;               /* (1.4) the day (DAY_NAME's); its shower falling (Fras, lightly) */
    uint8_t jr_out, jr_cur;            /* (1.4) the Set list: the pieces left out (a bit each), the one looked at */
    uint8_t slot, chords_from;         /* the Chords page: the slot edited; the page it was opened from */
    uint8_t noise_from;                /* the Noise page (SAVE): the page it was opened from */
    int8_t oct_home[NLAYER];           /* each layer's octave as its piece was loaded (OCT- / OCT+ lit away from it) */
    uint8_t oct_ring;                  /* the level ring in the middle (SELECT): its layer + 1 (0: none) */
    uint8_t s2_hand;                   /* Sequence 2's Octave set by hand while Motion had it shifted: the shift not
                                        * shown till the engine has dropped it (a block later) */
    uint32_t card_until, card_t0;      /* a nudge's card in the middle: up until, then fading; when it came */
    uint32_t flash_until;              /* (0.5) a button's new page: its name large, up until, then fading */
    uint8_t card_shake;                /* the card a big move's (red: a shake, new chords, a reset) or not */
    uint16_t card_col;                 /* its colour */
    uint8_t lock;                      /* Lock (SEL held): each phrase keeps what it has */
    char card_head[16], card_text[24];
    uint32_t oct_until, oct_pulse;     /* the ring: up until, then fading; its last step (a pulse) */
    uint32_t sel_until;                /* (HOME) SELECT's Energy on the knobs' rule, up until */
    float oct_v;                       /* the ring's arc, gliding to the level */
    uint32_t prog_gen;                 /* the engine's slots, as last taken (en_prog_gen) */
    uint8_t lane;                      /* the Pattern page: the lane edited */
    uint8_t grid_said;
    uint32_t btn, keys, btn_used;
    uint32_t enc_t[NE];
    uint8_t enc_run[NE];               /* detents in the current quick run, per knob (accel) */
    uint32_t down_t[NB];               /* when each button went down */
    uint32_t turn_t;                   /* the last knob turn */
    uint8_t reset_done;                /* SAVE held: the piece went back to its recipe this hold */
    uint8_t dirty;                     /* the project changed since the last save */
    uint32_t act_t, saved_t;
    char msg[2][24];
    uint32_t msg_until;
    int8_t touched;                    /* the knob turned last (0..3), shown bright for a moment */
    uint32_t touch_until;
    uint32_t frame;
    uint32_t sig[3];                   /* what each band shows: redrawn when it changes */
} ui;

/* the screen reader (announce.c; speak() below): a message went to it this frame, so speak() leaves what it
 * changed be; and the transport as last said (PLAY says its own: the engine takes it a block later) */
static uint8_t sp_said;
static char sp_buf[ANN_MAX + 1];                 /* (the screen reader's text, built below) */
static uint32_t sp_n;
static void sp_cat(const char *s);
/* the reader's SysEx is 7-bit: a Turkish letter on the screen (ISO 8859-9: Uşşak, Düyek) goes to it as its plain
 * one, and nothing past 126 at all */
static char sp_plain(char ch)
{
    static const char FROM[] = "\xc7\xd0\xd6\xdc\xdd\xde\xe7\xf0\xf6\xfc\xfd\xfe", TO[] = "CGOUIScgouis";
    uint32_t k;
    if ((uint8_t)ch < 127u)
        return ch;
    for (k = 0; k < 12u; k++)
        if (ch == FROM[k])
            return TO[k];
    return '?';
}
static struct {
    uint8_t playing;
    uint32_t play_t;                   /* when PLAY (or the start) set it: the engine catches up within ms */
} sp_tp;
static void sp_piece(void);
static void msg_text(const char *a, const char *b, char *t)   /* the message as a reader gets it: "a b" */
{
    uint32_t i, k = 0;
    for (i = 0; i < 23u && a && a[i]; i++)
        t[k++] = a[i];
    if (b && b[0])
        t[k++] = ' ';
    for (i = 0; i < 23u && b && b[i]; i++)
        t[k++] = b[i];
    while (k && t[k - 1] == '.')               /* "UPDATE MODE IN 3..": the dots are for the eye */
        k--;
    t[k] = 0;
}
/* a message for a moment in the header; flags: how a screen reader gets it (0: the caller tells it) */
static void say_as(const char *a, const char *b, uint32_t flags)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    if (flags && ann_on()) {
        msg_text(a, b, t);
        for (i = 0; t[i]; i++)
            t[i] = sp_plain(t[i]);
        ann_say(t, 0, flags);
        sp_said = 1;
    }
}
static void say(const char *a, const char *b) { say_as(a, b, ANN_NOW); }
/* a long press's card in the middle (a nudge, a shake, the next chord, new chords, saved, a reset): what it did, in
 * big, outlined in its colour; it fades out CARD_SHOW after (draw_card) */
#define CARD_SHOW 1500u
#define CARD_FADE 300u
static int str_begins(const char *s, const char *p)   /* (the firmware's libc has no strcmp, strncmp) */
{
    while (*p && *s == *p)
        s++, p++;
    return !*p;
}
static int card_on(uint32_t now) { return ui.card_until && now < ui.card_until + CARD_FADE; }
#define FLASH_SHOW 700u
#define FLASH_FADE 200u
static int flash_on(uint32_t now) { return ui.flash_until && now < ui.flash_until + FLASH_FADE; }
static void card_show(const char *head, const char *text, uint16_t col, int big)
{
    int i;
    for (i = 0; head && head[i] && i < (int)sizeof ui.card_head - 1; i++)
        ui.card_head[i] = head[i];
    ui.card_head[i] = 0;
    for (i = 0; text && text[i] && i < (int)sizeof ui.card_text - 1; i++)
        ui.card_text[i] = text[i];
    ui.card_text[i] = 0;
    ui.card_col = col;
    ui.card_shake = (uint8_t)big;
    ui.card_t0 = plat_ms();
    ui.card_until = ui.card_t0 + CARD_SHOW;
}
/* something did not happen: a screen reader says it whole (what follows does not cut it off) */
static void warn(const char *a, const char *b) { say_as(a, b, ANN_NOW | ANN_KEEP); }
void ui_say(const char *a, const char *b) { say(a, b); }

static void itoa_u(uint32_t v, char *b)
{
    char t[12];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
        *b++ = t[--n];
    *b = 0;
}

/* (0.5) undo: the piece's settings as they were before an edit, UNDO_N times back, in RAM only, and gone with a
 * change of piece. Every edit ends in mark_dirty, when the piece has already changed, so the state before it is
 * kept all the time (shadow, each frame while nothing is under way) and the first edit after UNDO_GAP of quiet
 * pushes it. What was undone sits at the top of the same array, growing down, as the redo (un + rn <= UNDO_N).
 * Evolve's own moves aren't edits. The sequences' patterns aren't in it: taking them back restarts them. */
/* the USB link (link.c): buttons and keys held from the other end, what's lit, and a count that moves when the pieces
 * themselves change */
static uint32_t link_v_btn, link_v_keys, link_lit_b, link_lit_k;
static uint8_t link_gen;

#define UNDO_N 16
#define UNDO_GAP 800u
typedef struct {
    int16_t par[P_NPARAMS];
    uint16_t pool;
} undo_t;
static struct {
    undo_t hist[UNDO_N], shadow;
    uint8_t un, rn;
    uint8_t open;                                /* an edit under way: the state before it is pushed */
    uint8_t evolve;                              /* (Evolve moving: not an edit) */
    uint32_t t;                                  /* the last edit */
} ud;
static void undo_capture(undo_t *s)
{
    int p;
    for (p = 0; p < P_NPARAMS; p++)
        s->par[p] = proj.par[p];
    s->pool = proj.pool;
}
static int undo_skip(int p, int endless)         /* Tune and MIDI out aren't the piece's; Endless moves the chords itself */
{
    return global_par(p) || (endless && p >= P_CR0 && p <= P_CX7);
}
static int undo_same(const undo_t *s)            /* the piece as s has it? */
{
    const int endless = !(proj.par[P_PMODE] & EN_PLOOP);
    int p;
    for (p = 0; p < P_NPARAMS; p++)
        if (!undo_skip(p, endless) && s->par[p] != proj.par[p])
            return 0;
    return s->pool == proj.pool;
}
static void undo_close(void)                     /* the edit under way is over; up and back again leaves no entry */
{
    if (!ud.open)
        return;
    ud.open = 0;
    if (ud.un && undo_same(&ud.hist[ud.un - 1]))
        ud.un--;
    undo_capture(&ud.shadow);
}
static void undo_push(void)
{
    int i;
    if (ud.un == UNDO_N) {                       /* (full: the oldest goes) */
        for (i = 1; i < UNDO_N; i++)
            ud.hist[i - 1] = ud.hist[i];
        ud.un--;
    }
    ud.hist[ud.un++] = ud.shadow;
    ud.rn = 0;
    ud.open = 1;
    ud.t = plat_ms();
}
static void undo_clear(void)
{
    ud.un = ud.rn = ud.open = 0;
    undo_capture(&ud.shadow);
}
static void undo_tick(void)
{
    if (!ud.open)
        undo_capture(&ud.shadow);
    else if (plat_ms() - ud.t >= UNDO_GAP)
        undo_close();
}
static void mark_dirty(void)
{
    ui.dirty = 1;
    if (ud.evolve)
        return;
    if (ud.open)
        ud.t = plat_ms();
    else if (!undo_same(&ud.shadow))             /* (Lights, Tune, MIDI out, the screen's view: no entry) */
        undo_push();
}
int ui_dirty(void) { return ui.dirty != 0; }

static uint32_t pool_abs(void)                 /* the pool as absolute pitch classes */
{
    uint32_t p = proj.pool, r = (uint32_t)proj.par[P_ROOT];
    return ((p << r) | (p >> (12u - r))) & 0xFFFu;
}
static const char *mode_name(void)
{
    return proj.pool == EN_MODE_POOL[proj.par[P_MODE]] ? EN_MODE_NAME[proj.par[P_MODE]] : "Custom";
}

/* ------------------------------------------------------------ values --- */
/* the modes as they're stepped through (ALGORITHM, the Key page's Mode): the most common first; AISLING's two
 * hexatonics last, so the eight keep their places. (The values kept are the engine's, MODE_*) */
static const uint8_t MODE_ORDER[EN_NMODES] = {MODE_AEOLIAN, MODE_IONIAN, MODE_DORIAN, MODE_MIXOLYDIAN, MODE_PENT_MIN,
                                              MODE_PENT_MAJ, MODE_PHRYGIAN, MODE_LYDIAN, MODE_HEX_MAJ, MODE_HEX_MIN,
                                              MODE_BLUES, MODE_HICAZ, MODE_HARM_MIN, MODE_RAST, MODE_USSAK,
                                              MODE_MIYAKO, MODE_HIRAJOSHI, MODE_BATI, MODE_ANCHIHOYE};
static int mode_pos(int m)
{
    int i;
    for (i = 0; i < EN_NMODES && MODE_ORDER[i] != m; i++)
        ;
    return i < EN_NMODES ? i : 0;
}
/* the Chords page's slots (amb.h): written (a kind), the walk's (no kind, a degree + 1 as the root) or a gap */
static int slot_is_walk(int i) { return !proj.par[P_CQ0 + i] && proj.par[P_CR0 + i]; }
static int slot_is_gap(int i) { return !proj.par[P_CQ0 + i] && !proj.par[P_CR0 + i]; }
static int scale_steps(void)
{
    int n = 0, i;
    for (i = 0; i < 12; i++)
        n += (int)(proj.pool >> i & 1u);
    return n ? n : 1;
}
static void walk_written(int i, int *r, int *q, int *x)   /* a walk slot's chord, as it would be written */
{
    en_walk_chord(proj.pool, proj.par[P_ROOT], (proj.par[P_CR0 + i] - 1) % scale_steps(), r, q, x);
}
#ifdef AISLING_FX
static void ped_pick(int p);
#endif
static void knob_set(int k, int v);
static void oct_home_take(void);
static void slot_write(int i)                    /* a walk slot about to be edited: written as it sounds */
{
    int r, q, x;
    if (!slot_is_walk(i))
        return;
    walk_written(i, &r, &q, &x);
    knob_set(P_CR0 + i, r);
    knob_set(P_CX0 + i, x);
    knob_set(P_CQ0 + i, q);
}
static int s2_shift(void) { return ui.s2_hand ? 0 : en_s2oct_shift; }   /* (Motion's move of Sequence 2's octave) */
static int knob_get(int k)
{
    if (k < P_NPARAMS)                           /* (Sequence 2's Octave: its home and Motion's shift, as it plays;
                                                  * the project keeps home) */
        return proj.par[k] + (k == P_SEQ2OCT ? s2_shift() : 0);
    if (k == K_LEDS)
        return proj.leds;
#ifdef AISLING_FX
    if (k == K_SCR)
        return screen_light();                   /* (as shown: an AISLING's Auto, kept on this FM-1, is dark) */
#else
    if (k == K_SCR)                              /* (packs) the knob: Auto, Dark, Light; kept: 2, 0, 1 */
        return (proj.light + 1) % 3;
#endif
    if (k == K_CPU)
        return (int)plat_cpu_pct();
    if (k == K_SLOT)
        return ui.slot;
    if (k == K_CQ || k == K_CX) {
        if (slot_is_walk(ui.slot)) {             /* the walk's: its chord as it would be written */
            int r, q, x;
            walk_written(ui.slot, &r, &q, &x);
            return k == K_CQ ? q : x;
        }
        return proj.par[(k == K_CQ ? P_CQ0 : P_CX0) + ui.slot];
    }
    if (k == K_LANE)
        return ui.lane;
    if (k == K_LCH)
        return proj.par[P_SCH0 + lane_seq(ui.lane)];
    if (k >= K_FILTER && k <= K_SPACE)
        return ui.mac[k - K_FILTER];
    if (k == K_MODE)
        return mode_pos(proj.par[P_MODE]);
    if (k == K_PLAY)
        return proj.par[P_PMODE] & EN_PLOOP ? 1 : 0;
    if (k == K_SAVE)
        return ui.dirty ? 1 : 0;
    if (k == K_CHORUS)
        return ui.chorus;
    if (k == K_DAY)
        return ui.day;
    if (k == K_JRP)
#ifdef AISLING_FX
        return en_pedal ? en_pedal - 1 : 0;
#else
        return ui.jr_cur;
#endif
    if (k == K_JRIN)
        return !(ui.jr_out >> ui.jr_cur & 1u);
#ifdef AISLING_FX
    if (k == K_FXDRY)
        return en_fx_dry;
    if (k >= K_PED0 && k <= K_PED3)
        return en_ped[k - K_PED0];
    if (k == K_FXIN)
        return plat_fx_is_card();
#endif
    return 0;
}
static void knob_range(int k, int *lo, int *hi)
{
    if (k < P_NPARAMS) {
        *lo = en_param_info(k)->lo;
        *hi = en_param_info(k)->hi;
    } else if (k >= K_FILTER && k <= K_SPACE) {
        *lo = -50;
        *hi = 50;
    } else {
        *lo = 0;
#ifdef AISLING_FX
        if (k == K_FXDRY) {
            *hi = 100;
            return;
        }
        if (k >= K_PED0 && k <= K_PED3) {
            *lo = EN_PED_LO(en_pedal, k - K_PED0);
            *hi = EN_PED_HI(en_pedal, k - K_PED0);
            return;
        }
        if (k == K_FXIN) {
            *hi = 1;
            return;
        }
        if (k == K_JRP) {
            *hi = NPED - 2;
            return;
        }
        if (k == K_SCR) {                        /* (FX-1: no piece to follow, so no Auto) */
            *hi = 1;
            return;
        }
#endif
        *hi = k == K_SCR ? 2 : k == K_DAY ? NDAY - 1 : k == K_JRP ? NPIECES - 1 : k == K_JRIN ? 1 : k == K_CHORUS ? 100 : k == K_PLAY ? 1 : k == K_MODE ? EN_NMODES - 1 : k == K_LEDS ? 2 : k == K_CPU ? 100 : k == K_SLOT ? EN_NPROG - 1 : k == K_CQ ? EN_NCQ - 1 : k == K_CX ? EN_NCX - 1
            : k == K_LANE ? EN_NDRUM - 1 : k == K_LCH ? 100 : 0;
    }
}
static const char *knob_name(int k)
{
    if (k < P_NPARAMS)
        return en_param_info(k)->name;
#ifdef AISLING_FX
    if (k == K_FXIN)
        return "Input";
    if (k >= K_PED0 && k <= K_PED3)
        return en_pedal ? PED_LABEL[en_pedal][k - K_PED0] : "";
#endif
    return k == K_LEDS ? "Lights" : k == K_CPU ? "CPU" : k == K_SLOT ? "Slot" : k == K_CQ ? "Chord" : k == K_CX ? "Type"
         : k == K_LANE ? "Lane" : k == K_LCH ? "Chance" : k == K_FILTER ? "Filter" : k == K_DUB ? "Wet"
         : k == K_ENERGY ? "Energy" : k == K_SPACE ? "Duck" : k == K_MODE ? "Mode" : k == K_PLAY ? "Play" : k == K_SAVE ? "Save" : k == K_CHORUS ? "Chorus" : k == K_DAY ? "Day" : k == K_SCR ? "Screen" : k == K_JRP ? "Piece" : k == K_JRIN ? "In set" : "";
}
static void knob_text(int k, char *b)
{
    int v = knob_get(k);
    if (k < P_NPARAMS) {
        en_param_text(k, v, b);
    } else if (k == K_LEDS) {                    /* On: the keys, and the unlit buttons glow; Keys: no glow */
        const char *n = v == 2 ? "Keys" : v ? "On" : "Off";
        while ((*b++ = *n++))
            ;
    } else if (k == K_CPU) {
        itoa_u((uint32_t)v, b);
        while (*b)
            b++;
        *b++ = '%';
        *b = 0;
    } else if (k == K_JRP || k == K_JRIN || k == K_DAY || k == K_SCR) {
#ifdef AISLING_FX
        const char *n = k == K_SCR ? (v ? "Light" : "Dark") : k == K_DAY ? DAY_NAME[v] : k == K_JRP ? PED_NO[v] : v ? "In" : "Out";
#else
        const char *n = k == K_SCR ? (v == 2 ? "Light" : v ? "Dark" : "Auto") : k == K_DAY ? DAY_NAME[v] : k == K_JRP ? piece_name(v) : v ? "In" : "Out";
#endif
        while ((*b++ = *n++))
            ;
    } else if (k == K_SLOT) {
        itoa_u((uint32_t)v + 1u, b);
    } else if (k == K_CQ || k == K_CX) {
        en_param_text((k == K_CQ ? P_CQ0 : P_CX0) + ui.slot, v, b);
    } else if (k == K_LANE) {
        const char *n = LANE_NAME[(unsigned)v < EN_NDRUM ? v : 0];
        while ((*b++ = *n++))
            ;
    } else if (k == K_LCH) {
        itoa_u((uint32_t)v, b);
        while (*b)
            b++;
        *b++ = '%';
        *b = 0;
    } else if (k == K_FILTER) {                  /* Off in the middle; Shut (the low-pass) down, Open up, 0..100 */
        const char *n = v < 0 ? "Shut " : "Open ";
        if (!v) {
            n = "Off";
            while ((*b++ = *n++))
                ;
            return;
        }
        while (*n)
            *b++ = *n++;
        itoa_u((uint32_t)(v < 0 ? -v : v) * 2u, b);
    } else if (k >= K_DUB && k <= K_SPACE) {     /* 0: the piece as it is; more or less of it, -100..+100 */
        if (v)
            *b++ = v < 0 ? '-' : '+';
        itoa_u((uint32_t)(v < 0 ? -v : v) * 2u, b);
    } else if (k == K_MODE) {
        const char *n = mode_name();
        while ((*b++ = *n++))
            ;
    } else if (k == K_PLAY) {
        const char *n = v ? "Loop" : "Endless";
        while ((*b++ = *n++))
            ;
    } else if (k == K_CHORUS) {
        if (v)
            itoa_u((uint32_t)v, b);
        else
            b[0] = 'O', b[1] = 'f', b[2] = 'f', b[3] = 0;
#ifdef AISLING_FX
    } else if (k == K_PED0 && en_pedal == EN_MOTH) {
        const char *n = MOTH_TYPE[v < EN_MOTHS ? v : 0];
        while ((*b++ = *n++) != 0)
            ;
    } else if (k == K_FXDRY || (k >= K_PED0 && k <= K_PED3)) {
        if (k == K_PED2 && v == 0 && en_pedal == 1) {
            *b++ = 'O', *b++ = 'f', *b++ = 'f', *b = 0;
            return;
        }
        if (v < 0)
            *b++ = '-', v = -v;
        itoa_u((uint32_t)v, b);
    } else if (k == K_FXIN) {
        const char *n = v ? "Card" : "Mac/PC";
        while ((*b++ = *n++) != 0)
            ;
#endif
    } else if (k == K_SAVE) {                    /* changed since the last save: "Save" (turn it); else "Saved" */
        const char *n = v ? "Save" : "Saved";
        while ((*b++ = *n++))
            ;
    } else {
        b[0] = 0;
    }
}

static void set_mode(int m);
static void do_save(void)                       /* SAVE or GLO held, or Setup's KNOB 4 turned */
{
    if (project_save() == 0) {
        ui.dirty = 0;
        say("SAVED", 0);
    } else {
        warn("NOT SAVED", "FLASH ERROR");
    }
}
static void knob_set(int k, int v)
{
    int lo, hi;
    if (k == K_CPU || k == K_NONE)
        return;
    knob_range(k, &lo, &hi);
    v = v < lo ? lo : v > hi ? hi : v;
    if (v == knob_get(k) && !(k == P_SEQ2OCT && s2_shift()))   /* (Sequence 2's Octave, shifted: the hand makes what
                                                               * it shows home, even unchanged) */
        return;
    if (k < P_NPARAMS) {
        int was = proj.par[k];
        if (k == P_SEQ2OCT && en_s2oct_shift)
            ui.s2_hand = 1;
        proj.par[k] = (int16_t)v;
        en_set(k, v);
        if (k == P_PMODE && (was & EN_PLOOP) && !(v & EN_PLOOP))
            en_prog_rotate();                    /* (from Loop, by hand: the slot playing up to slot 1) */
    } else if (k == K_LEDS) {
        proj.leds = (uint8_t)v;
    } else if (k == K_SCR) {                     /* (kpal follows it at the next frame: pal_sync) */
#ifdef AISLING_FX
        proj.light = (uint8_t)(v != 0);
#else
        proj.light = (uint8_t)(((v < 0 ? 0 : v > 2 ? 2 : v) + 2) % 3);   /* (packs: 2, as the piece is) */
#endif
    } else if (k == K_SLOT) {
        ui.slot = (uint8_t)v;
        return;                                  /* (only where the page looks: nothing saved) */
    } else if (k == K_DAY) {                     /* (not saved: off at every start) */
        dy_set(v);
        return;
    } else if (k == K_JRP) {
#ifdef AISLING_FX
        ped_pick(v + 1);
#else
        ui.jr_cur = (uint8_t)v;
#endif
        return;
    } else if (k == K_JRIN) {                    /* (not saved, as the stay. The last one in stays in) */
        const uint8_t o = v ? ui.jr_out & (uint8_t)~(1u << ui.jr_cur) : ui.jr_out | (uint8_t)(1u << ui.jr_cur);
        if (o != (uint8_t)((1u << NPIECES) - 1u))
            ui.jr_out = o;
        return;
    } else if (k == K_CQ || k == K_CX) {
        slot_write(ui.slot);
        knob_set((k == K_CQ ? P_CQ0 : P_CX0) + ui.slot, v);
        if (k == K_CQ && !v) {                   /* Empty: a gap (the chord before it held) */
            knob_set(P_CR0 + ui.slot, 0);
            knob_set(P_CX0 + ui.slot, 0);
        }
        return;
    } else if (k == K_LANE) {
        ui.lane = (uint8_t)v;
        return;
    } else if (k == K_LCH) {
        knob_set(P_SCH0 + lane_seq(ui.lane), v);
        return;
    } else if (k >= K_FILTER && k <= K_SPACE) {
        ui.mac[k - K_FILTER] = (int8_t)v;
        en_macro(k - K_FILTER, v);
        return;                                  /* (for playing: nothing saved) */
    } else if (k == K_CHORUS) {
        ui.chorus = (uint8_t)v;
        en_chorus(v);
        return;                                  /* (for playing: nothing saved) */
#ifdef AISLING_FX
    } else if (k >= K_PED0 && k <= K_PED3) {
        en_ped[k - K_PED0] = v;
        project_pedal();
        ui.dirty = 1;                            /* (saved by GLO held; undo is the piece's) */
        return;
    } else if (k == K_FXDRY) {
        en_fx_dry = v;
        return;                                  /* (not saved: full at every start) */
    } else if (k == K_FXIN) {
        plat_fx_card(v);
        fx_card_keep = (uint8_t)(v != 0);
        fx_card_wait = 0;                        /* (picked by hand: it stays) */
        ui.dirty = 1;                            /* (saved by GLO held) */
        return;
#endif
    } else if (k == K_MODE) {                    /* (the knob: the place in MODE_ORDER) */
        set_mode(MODE_ORDER[v]);
        return;
    } else if (k == K_PLAY) {                    /* (the walk's character kept) */
        knob_set(P_PMODE, (proj.par[P_PMODE] & 3) | (v ? EN_PLOOP : 0));
        return;
    }
    mark_dirty();
}

/* knob acceleration by speed (X0X's): a few clicks are one step each however quick, so small
 * corrections stay exact; a longer quick turn speeds up to 8 a detent, so half a turn sweeps 0-100.
 * Small ranges never accelerate. */
static uint8_t accel_off;              /* the host simulator's "spin": exact steps */
static int32_t accel(int role, int32_t s, int range)
{
    uint32_t now = plat_ms(), dt = now - ui.enc_t[role], a = (uint32_t)(s < 0 ? -s : s), m;
    ui.enc_t[role] = now;
    if (!a)
        return s;
    if (a > 1)
        dt /= a;                                      /* per detent */
    ui.enc_run[role] = (uint8_t)(dt < 60u ? (ui.enc_run[role] + a > 255u ? 255u : ui.enc_run[role] + a) : a);
    if (range <= 24 || accel_off || ui.enc_run[role] < 4u)
        return s;
    m = dt < 12u ? 8u : dt < 25u ? 5u : dt < 45u ? 3u : 1u;
    if (range < 100 && m > 3u)
        m = 3u;
    return s * (int32_t)m;
}

static void turn(int role, int k, int32_t e)
{
    int lo, hi;
    if (!e || k == K_NONE || k == K_CPU)
        return;
    if (k == K_SAVE) {                           /* a turn, either way: saved */
        do_save();
        return;
    }
    knob_range(k, &lo, &hi);
    if (lo < 0 && hi > 0 && hi - lo >= 10) {     /* (1.3.0) a centred knob: a notch at 0, three clicks to leave it */
#define NOTCH 2                                  /* (the clicks out of 0 held back) */
        static int8_t held[16];
        static uint32_t held_t[16];
        int v = knob_get(k), n, r = role & 15;
        if (v == 0) {                            /* (clicks out of 0 held back, NOTCH of them, one way, close together) */
            int32_t a = e > 0 ? e : -e, dir = e > 0 ? 1 : -1;
            if (plat_ms() - held_t[r] > 700u || (held[r] > 0) != (dir > 0))
                held[r] = 0;
            held_t[r] = plat_ms();
            while (a > 0 && (held[r] > 0 ? held[r] : -held[r]) < NOTCH)
                held[r] = (int8_t)(held[r] + dir), a--;
            if (!a)
                return;
            e = dir * a;
            held[r] = 0;
        }
        n = v + accel(role, e, hi - lo);
        knob_set(k, (v > 0 && n < 0) || (v < 0 && n > 0) ? 0 : n);   /* (and it stops at 0 on the way through) */
        return;
    }
    knob_set(k, knob_get(k) + accel(role, e, hi - lo));
}

/* ------------------------------------------------------------- the pool --- */
static void set_mode(int m)
{
    m = (m % EN_NMODES + EN_NMODES) % EN_NMODES;
    proj.par[P_MODE] = (int16_t)m;
    proj.pool = EN_MODE_POOL[m];
    en_set(P_MODE, m);
    en_pool(proj.pool);
    say("MODE", EN_MODE_NAME[m]);
    mark_dirty();
}

/* the voices: ALGORITHM on a layer's page steps through that layer's (round: after the last, the first) */
/* (BERLIN) the page's brightness knob (the filter motion's): its knob index, its layer, its units an octave; -1: none */
static int bright_of(int v, int *layer, float *per_oct)
{
    switch (v) {
    case V_CSND: *layer = 0, *per_oct = 25.0f; return 0;   /* the Drone's Colour (2 octaves a 50) */
    case V_PSND: *layer = 1, *per_oct = 18.18f; return 0;  /* the Sequence's Cutoff (0.055 an octave a unit) */
    case V_BSND: *layer = 2, *per_oct = 25.0f; return 0;   /* the Lead's Tone */
    case V_DSND: *layer = 3, *per_oct = 18.18f; return 0;  /* Sequence 2's Cutoff */
    case V_NSND2: *layer = 4, *per_oct = 50.0f; return 0;  /* the Atmosphere's Colour */
    default: return -1;
    }
}
static int knob_dot(int v)                       /* the knob's value where its filter is now (-999: no such knob) */
{
    int layer, p, lo, hi;
    float per;
    const int k = bright_of(v, &layer, &per);
    if (k < 0)
        return -999;
    p = view_knob(v, k);
    lo = en_param_info(p)->lo, hi = en_param_info(p)->hi;
    {
        const float x = (float)proj.par[p] + en_fo[layer] * per;
        return x < (float)lo ? lo : x > (float)hi ? hi : (int)(x + (x >= 0.0f ? 0.5f : -0.5f));
    }
}

static int view_voice(int v)
{
    v = page_of(v);
    return v == V_CHORD ? P_CVOICE : v == V_TEXTURE ? P_SVOICE : v == V_BASS ? P_LVOICE : v == V_DRUMS ? P_S2VOICE : -1;
}
static void set_voice(int p, int v)
{
    const en_param_t *pi = en_param_info(p);
    char t[12];
    int n = pi->hi - pi->lo + 1;
    v = ((v - pi->lo) % n + n) % n + pi->lo;
    proj.par[p] = (int16_t)v;
    en_set(p, v);
    en_param_text(p, v, t);
    say("VOICE", t);
    mark_dirty();
}

static void mac_home(void)                       /* (the user, 2026-10-28) a piece from the master actions at 0 (the
                                                  * engine's own, at its regrow) */
{
    int i;
    for (i = 0; i < EN_NMAC; i++)
        ui.mac[i] = 0;
    if (ui.chorus) {                             /* ((1.3) and the Chorus) */
        ui.chorus = 0;
        en_chorus(0);
    }
}

#ifdef AISLING_FX
static void ped_pick(int p)                      /* a pedal, by PRESETS or by its key */
{
    en_pedal = p;
    en_chain = (uint16_t)(1u << p);
    project_pedal();
    ui.dirty = 1;
    say_as("PEDAL", PED_NAME[p], 0);             /* (no card: a pedal has its name on its face) */
}
static void ped_show(int p)                      /* one of those on: its face and its knobs; the chain as it is */
{
    en_pedal = p;
    project_pedal();
    ui.dirty = 1;
    say_as("PEDAL", PED_NAME[p], 0);
}
static int ped_order(int i)                      /* the i-th pedal on, in the order they play; 0: no more */
{
    int s, p;
    for (s = 0; s < 4; s++)
        for (p = 1; p < EN_NPED; p++)
            if ((en_chain >> p & 1u) && en_ped_slot(p) == s && !i--)
                return p;
    return 0;
}
static void ped_add(int p)                       /* a pedal's key with another's held: into the chain, or out of it. One of
                                                  * a kind at a time: it takes its kind's place */
{
    int q;
    if (en_chain == 1u << p) {                   /* (the only one: it stays) */
        ped_show(p);
        return;
    }
    if (en_chain >> p & 1u) {
        en_chain &= (uint16_t)~(1u << p);
        if (en_pedal == p)                       /* (it was the one shown: the first of the rest) */
            en_pedal = ped_order(0);
        project_pedal();
        ui.dirty = 1;
        say(PED_NAME[p], "OFF");
        return;
    }
    for (q = 1; q < EN_NPED; q++)
        if (en_ped_slot(q) == en_ped_slot(p))
            en_chain &= (uint16_t)~(1u << q);
    en_chain |= (uint16_t)(1u << p);
    en_pedal = p;
    project_pedal();
    ui.dirty = 1;
    say("+", PED_NAME[p]);
}
#define PED_CLICKS 4                             /* (his word, 28 Dec: a pedal a click was too touchy) */
static void ped_turn(int32_t e)                  /* PRESETS: four clicks a pedal; a stray click is forgotten after a pause,
                                                  * or when the knob turns back */
{
    static int32_t acc;
    static uint32_t last;
    const uint32_t now = plat_ms();
    int32_t n;
    if (now - last > 1200u || (acc ^ e) < 0)
        acc = 0;
    last = now, acc += e;
    n = acc / PED_CLICKS, acc %= PED_CLICKS;
    if (n && ped_order(1)) {                     /* (a chain: from one of its pedals to the next) */
        int k = 0, m = 0;
        while (ped_order(m))
            k = ped_order(m) == en_pedal ? m : k, m++;
        ped_show(ped_order((int)(((k + n % m) + m) % m)));
    } else if (n)
        ped_pick((int)(((en_pedal - 1 + n % (NPED - 1)) + NPED - 1) % (NPED - 1)) + 1);
}
#endif
static void set_piece(int i)                    /* the piece playing kept as it is; piece i as it was left */
{
    mac_home();
    project_piece(i);                            /* (after a change of bank: nothing kept, project.c's bank_stale) */
    project_apply();
    oct_home_take();
    en_seed(plat_ms());
    en_regrow();
    say_as("PIECE", piece_name(proj.piece), 0);
    sp_piece();                                  /* a screen reader: the piece with its key and tempo */
    mark_dirty();
    undo_clear();                                /* (0.5) another piece: nothing to go back to */
}
static void set_piece_bank(int b, int i)        /* (packs) piece i of bank b (0 the eight, 1 the pack's) */
{
    if (project_bank(b))
        memset(ui.sig, 0, sizeof ui.sig);        /* (other names, perhaps another screen: all drawn again) */
    set_piece(i);
}
#ifndef AISLING_FX                                /* (FX-1: the knob goes on round the pedals, in input) */
static void set_piece_ring(int e)               /* PRESET's turn by e: past the eighth, the pack's first, and round.
                                                  * (1.6) A place the pack left empty is passed over. */
{
    const int all = NPIECES * (pack_have() ? 2 : 1), d = e < 0 ? -1 : 1, was = proj.piece + NPIECES * bank;
    int n = was, k;
    for (e = e < 0 ? -e : e; e > 0; e--)
        for (k = 0; k < all; k++) {              /* (the eight are never empty: it ends) */
            n = (n + d + all) % all;
            if (!piece_empty(n / NPIECES, n % NPIECES))
                break;
        }
    if (n != was)
        set_piece_bank(n / NPIECES, n % NPIECES);
}
#endif

/* ----------------------------------------------------------- PERFORM --- */
/* (1.3, the Performance release; the user: "stay on perform and manipulate the track while it generates melody ...
 * I don't really care about the mutings. I'd prefer lots of effects") SEL's mode: every key from F3 up an effect,
 * as long as the key is held, several together; no REC to hold, no layer's mute. The white keys four groups of four
 * (rhythm, echo, space, colour), the black keys a fifth in the keyboard's own groups (3 2 3 2 1). REC tapped with
 * keys held: those stay on (latched; all of them latched already: let go); REC alone: every latch let go.
 * A key that does something is lit, dark while held, blinking while latched.
 * What a key does (d): under 100 one of the grid's effects (EN_FX_*), 100 + a move (EN_MV_*), 200 + one of the old
 * PERFORM's moves (EN_PF_*), PK_SOON: an effect 1.3 has yet to build (the key dark, nothing said) */
#define PERF_N 27
#define PK_SOON 255
enum { PG_RHYTHM, PG_ECHO, PG_SPACE, PG_COLOUR, PG_BLACK, PG_N };
static const struct {
    const char *name;
    uint8_t d, g;
} PKEY[PERF_N] = {
    {"Stutter", EN_FX_STUTTER, PG_RHYTHM},                 {"Ceo", EN_FX_TAKEOFF, PG_BLACK},
    {"Half time", EN_FX_HALF, PG_RHYTHM},            {"Fras", EN_FX_TWITTER, PG_BLACK},
    {"Gate", EN_FX_GATE, PG_RHYTHM},                 {"Sweep", EN_FX_SWEEP, PG_BLACK},
    {"Roll", EN_FX_ROLL, PG_RHYTHM},
    {"Repeat", EN_FX_REPEAT, PG_ECHO},               {"Rise", 100 + EN_MV_RISE, PG_BLACK},
    {"Macalla", EN_FX_SUPERNOVA, PG_ECHO},           {"Close", 100 + EN_MV_CLOSE, PG_BLACK},
    {"Tape stop", EN_FX_TAPESTOP, PG_ECHO},
    {"Reverse", EN_FX_REVERSE, PG_ECHO},                   {"Octave", EN_FX_OCTAVE, PG_BLACK},
    {"Reverb", EN_FX_REVERB, PG_SPACE},              {"Dive", EN_FX_DIVE, PG_BLACK},
    {"Shimmer", EN_FX_SHIMMER, PG_SPACE},            {"Ring", EN_FX_RING, PG_BLACK},
    {"Freeze", EN_FX_FREEZE, PG_SPACE},
    {"Wash", EN_FX_WASH, PG_SPACE},                  {"Vinyl", EN_FX_VINYL, PG_BLACK},
    {"Flange", EN_FX_FLANGE, PG_COLOUR},                  {"Comb", EN_FX_COMB, PG_BLACK},
    {"Phaser", EN_FX_PHASER, PG_COLOUR},
    {"Drive", EN_FX_DRIVE, PG_COLOUR},               {"Drop", 200 + EN_PF_DROP, PG_BLACK},
    {"Crush", EN_FX_CRUSH, PG_COLOUR},
};
/* (1.3) an effect's CC: the low octave's twelve keys 20-31, the fifteen above 102-116 (both runs undefined in MIDI,
 * so no keyboard's own pedal or wheel lands on one). 64 and over: held; under: let go */
static int pkey_cc(int k) { return k < 12 ? 20 + k : 102 + k - 12; }
static int cc_pkey(int n) { return n >= 20 && n < 32 ? n - 20 : n >= 102 && n < 102 + PERF_N - 12 ? n - 102 + 12 : -1; }
/* (1.2's PERFORM, kept for the USB link alone: LK_PERF's fifteen, the layers muted (0-4), the moves held (5-9), the
 * layers soloed (10-14), and LK_FORGET. No key reaches them now) */
#define LPERF_N 15
static const char *const LPERF_NAME[LPERF_N] = {"DRONE", "SEQ", "LEAD", "SEQ 2", "ATMOS", "SWEEP", "OPEN", "SHUT",
                                                "DROP", "ECHO", "DRONE", "SEQ", "LEAD", "SEQ 2", "ATMOS"};
/* each layer's mute (EN_M_*), in the meters' order: Sequence 2 is two of the engine's bits (DUB-1's kick and hats) */
static const uint32_t LAYER_MUTE[NLAYER] = {EN_M_CHORD, EN_M_PINGS, EN_M_BASS, EN_M_KICK | EN_M_HATS, EN_M_NOISE};
#define DAY_SHOWER 84                            /* (the shower's amount, as a CC) */
#define ALL_MUTE (EN_M_CHORD | EN_M_PINGS | EN_M_BASS | EN_M_KICK | EN_M_HATS | EN_M_NOISE)
static void fx_send(void)                        /* all that is held, to the engine: the grid's (ui.fx), the black
                                                  * keys' (ui.bfx, ui.mv), the link's moves, and PERFORM's keys,
                                                  * held or latched */
{
    uint32_t on = (ui.perf ? ui.pheld | ui.platch : 0u) | ui.pcc, fx = 0, mv = 0, pf = 0, hand;
    int i;
    /* (1.3) by hand (PERFORM's keys, the grid's that PERFORM has too): each change a CC out, on channel 16, with
     * MIDI out on. A CC's own are not sent back */
    hand = ui.perf ? ui.pheld | ui.platch : 0u;
    for (i = 0; i < PERF_N; i++)
        if (PKEY[i].d < 100 && ((ui.fx | ui.bfx) >> PKEY[i].d & 1u))
            hand |= 1u << i;
    if (proj.par[P_MIDI])
        for (i = 0; i < PERF_N; i++)
            if ((hand ^ ui.pout) >> i & 1u)
                plat_midi_out(0x0Bu | 0xBFu << 8 | (uint32_t)pkey_cc(i) << 16 | (hand >> i & 1u ? 127u : 0u) << 24);
    ui.pout = hand;
    ui.pnow = hand | ui.pcc;
    for (i = 0; i < PERF_N; i++)
        if (on >> i & 1u) {
            const int d = PKEY[i].d;
            /* (1.4) its amount, sent before it is held: full by hand (a key, the grid, a black key), a CC's by its
             * value. Half time, Freeze and Octave are switches: the engine makes nothing of theirs; Drop has none */
            const int e = d < 100 ? d : d == 100 + EN_MV_RISE ? 32 : d == 100 + EN_MV_CLOSE ? 33 : -1;
            const int byhand = (hand >> i & 1u) || (e == 32 && ui.mv & EN_MV_RISE) || (e == 33 && ui.mv & EN_MV_CLOSE);
            const int want = byhand || ui.pamt[i] < 64 ? 127 : ui.pamt[i];
            if (d == PK_SOON)
                continue;
            if (e >= 0 && want != (ui.psent[e] ? ui.psent[e] : 127)) {
                ui.psent[e] = (uint8_t)want;
                en_amt(e, want);
            }
            if (d < 100)
                fx |= 1u << d;
            else if (d < 200)
                mv |= (uint32_t)(d - 100);
            else
                pf |= (uint32_t)(d - 200);
        }
    if (ui.shower && !((ui.fx | ui.bfx | fx) >> EN_FX_TWITTER & 1u)) {   /* (1.4) the day's shower: Fras, lightly,
                                                  * unless a hand or a CC has it */
        if (ui.psent[EN_FX_TWITTER] != DAY_SHOWER)
            ui.psent[EN_FX_TWITTER] = DAY_SHOWER, en_amt(EN_FX_TWITTER, DAY_SHOWER);
        fx |= 1u << EN_FX_TWITTER;
    }
    en_fx(ui.fx | ui.bfx | fx);
    en_move(ui.mv | mv);
    en_perf(ui.moves | pf);
}
/* (1.4) THE JOURNEY's glide: one piece into the next without two playing at once (there isn't the load for a
 * crossfade). Over 16 bars the layers thin out into the echo and the plate (the Lead, Sequence 2, Sequence 1, then the
 * Drone and the Atmosphere eased), the tempo eases across under the tail, the piece changes with nothing sounding but
 * that tail, and the new piece's layers come in: the Drone and the Atmosphere, Sequence 1, Sequence 2, the Lead. The
 * layers held out are laid over the hand's mutes, never stored in them. A touch ends it: before the change, the piece
 * stays; after, the new one whole at once. The change is set_piece's without its save: nothing is marked to be
 * saved, so a journey never writes the flash */
#define JR_THIN (EN_M_CHORD | EN_M_NOISE)        /* (eased by the engine: en_thin; the rest stop sounding new notes) */
static struct {
    uint8_t on, to, changed, n;                  /* gliding; the piece it goes to; changed yet; bars into it */
    int16_t tempo;                               /* the tempo sent last, easing */
    uint32_t mask;                               /* the layers held out now (EN_M_*) */
    uint32_t bar, six;                           /* the engine's bar last seen; the sixteenth the tempo's ease began */
    uint32_t act;                                /* the last touch when it began (another ends it) */
    uint8_t stay, piece, pb;                     /* the stay (JR_MIN's); the piece it is on; the phrase's bar last
                                                  * seen (the set list: ui.jr_out) */
    uint32_t since;                              /* the stay's start: the piece's arrival, or the last touch */
} jr;
static void perf_mutes(void)                     /* to the engine: the mutes, and with a solo, all but it */
{
    en_mute(ui.mutes | (ui.solo ? ALL_MUTE & ~ui.solo : 0u) | (jr.mask & ~JR_THIN));
}
static int perf_sounds(int i)                    /* layer i (0..4) heard: not muted, not soloed out */
{
    if (ui.solo && !(ui.solo & LAYER_MUTE[i]))
        return 0;
    return (ui.mutes & LAYER_MUTE[i]) != LAYER_MUTE[i];
}
static void set_view(int v);
static void lock_toggle(void)                    /* SEL held: Lock, on or off: the phrases keep their kick, groove and plan,
                                                  * Evolve's own moves rest (not saved; off at boot) */
{
    ui.lock = (uint8_t)!ui.lock;
    en_lock(ui.lock);
    say("LOCK", ui.lock ? "ON" : "OFF");
    card_show("LOCK", ui.lock ? "the sequences kept" : "the sequences free", K_ACC, 0);
}
static void lead_forget(void)                    /* (PERFORM's SAVE, the link's LK_FORGET) the Lead forgets its ideas and its theme */
{
    en_lead_forget();
    say("LEAD", "FORGOTTEN");
    card_show("LEAD FORGOTTEN", "new ideas", K_BASS, 0);
}
static void link_perf(int i, int down)           /* (the link's LK_PERF, 1.2's fifteen) */
{
    if (i < 0 || i >= LPERF_N)
        return;
    if (i >= 10) {                               /* a solo: on or off, a press each */
        uint32_t m = LAYER_MUTE[i - 10];
        if (!down)
            return;
        ui.solo ^= m;
        perf_mutes();
        if (ui.solo & m)
            say("SOLO", LPERF_NAME[i]);
        else if (ui.solo)                        /* (one let go, others still soloed) */
            say(LPERF_NAME[i], "SOLO OFF");
        else
            say("SOLO", "OFF");
        return;
    }
    if (i < 5) {                                 /* the chord, pings, bass, kick, hats: a mute (the levels kept) */
        if (!down)
            return;
        if ((ui.mutes & LAYER_MUTE[i]) == LAYER_MUTE[i])   /* (Sequence 2: both its bits out, back) */
            ui.mutes &= ~LAYER_MUTE[i];
        else
            ui.mutes |= LAYER_MUTE[i];
        perf_mutes();
        say(LPERF_NAME[i], (ui.mutes & LAYER_MUTE[i]) == LAYER_MUTE[i] ? "OFF" : "ON");
        return;
    }
    if (down)
        ui.moves |= 1u << (i - 5);
    else
        ui.moves &= ~(1u << (i - 5));
    fx_send();
    if (down)
        say(LPERF_NAME[i], 0);
}
static void perf_key(uint32_t key, int down)     /* PERFORM: a key, its effect while held */
{
    if (key >= PERF_N || PKEY[key].d == PK_SOON)
        return;
    if (down)
        ui.pheld |= 1u << key;
    else
        ui.pheld &= ~(1u << key);
    fx_send();
    if (down)
        say(PKEY[key].name, 0);
}
static void set_view(int v);
static void perf_set(int on)                     /* on: the mixer on the knobs; off: back to the page */
{
    ui.perf = (uint8_t)on;
    if (on) {
        if (ui.view != V_MIX && ui.view != V_PERF)
            ui.perf_from = ui.view;
        set_view(V_PERF);
    } else {
        ui.moves = 0;                            /* every key and latch let go (and the link's moves) */
        ui.pheld = ui.platch = ui.pcc = 0;
        fx_send();
        if (ui.view == V_MIX || ui.view == V_PERF)
            set_view(ui.perf_from);
    }
    say("PERFORM", on ? "ON" : "OFF");
}

/* ------------------------------------------------------- the effects grid --- */
/* REC held: the white keys from F3 up are the sixteen effects (four groups of four: the echo, the filter,
 * the space, rhythm and noise), each as long as its key is held, even once REC is let go. A tap on REC alone
 * is still dub hold (REC's release does nothing once a key played) */
static const uint8_t FX_KEY[EN_NFX] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
#define GRID_HOLD 300u                   /* ms of REC held before the grid shows */
static int grid_up(void) { return ui.fx || ((ui.btn >> B_REC & 1u) && plat_ms() - ui.down_t[B_REC] >= GRID_HOLD); }
static int fx_key(uint32_t key, int down)        /* 1: the key was an effect's */
{
    int e;
    for (e = 0; e < EN_NFX && FX_KEY[e] != key; e++)
        ;
    if (e >= EN_NFX)
        return 0;
    if (down) {
        ui.fx |= 1u << e;
        ui.btn_used |= 1u << B_REC;              /* (REC's release: no dub hold now) */
        say(EN_FX_NAME[e], 0);
    } else {
        if (!(ui.fx >> e & 1u))                  /* (1.3) not one held on the grid: the key is someone else's */
            return 0;
        ui.fx &= ~(1u << e);
    }
    fx_send();
    return 1;
}

/* ----------------------------------------------------------- the chords --- */
/* EDIT tapped: the Chords page, the eight coming: the walk's (teal: degrees, they follow the key), yours (white)
 * and gaps (the chord before held). KNOB 1 the slot, the keys its root (a walk's chord becomes yours, its kind and
 * type kept; a gap becomes a minor chord), KNOB 2 its kind (Empty: a gap), KNOB 3 its type, KNOB 4 Play:
 * Endless (slot 1 playing; on, all move up and the walk writes slot 8) or Loop (the slots in turn, to the last
 * that isn't a gap). The engine holds them (it writes the walk's): prog_take mirrors them into the project.
 * EDIT again, or any page's button: back. EDIT held: the next chord */
#define NEXT_HOLD 500u
static int prog_count(void)                      /* how far the slots run (Loop): to the last that isn't a gap */
{
    int i, n = 0;
    for (i = 0; i < EN_NPROG; i++)
        if (!slot_is_gap(i))
            n = i + 1;
    return n;
}
static const char *slot_label(int i, char *nm)   /* written: its name; the walk's: the chord the scale gives it */
{
    if (slot_is_walk(i)) {
        int pcs[EN_NPAD + 1], iv[4], t[4], d = (proj.par[P_CR0 + i] - 1) % scale_steps(), k;
        en_chord_tones(proj.pool, proj.par[P_ROOT], d, t);
        en_voicing(proj.pool, d, proj.par[P_CX0 + i] & 1, iv);
        pcs[0] = t[0];
        for (k = 0; k < EN_NPAD; k++)
            pcs[k + 1] = (t[0] + iv[k]) % 12;
        return en_chord_name(pcs, EN_NPAD + 1, nm);
    }
    return en_chord_label(proj.par[P_CR0 + i], proj.par[P_CQ0 + i], proj.par[P_CX0 + i], nm);
}
static void prog_take(void)                      /* the engine's slots (the walk writes them, Endless moves them) */
{
    int i;
    if (en_prog_gen == ui.prog_gen)
        return;
    ui.prog_gen = en_prog_gen;
    for (i = 0; i < EN_NPROG; i++) {
        proj.par[P_CR0 + i] = en_prog_slot[i][0];
        proj.par[P_CQ0 + i] = en_prog_slot[i][1];
        proj.par[P_CX0 + i] = en_prog_slot[i][2];
    }
}
static void set_view(int v);
static void slot_key(uint32_t key)               /* the Chords page: a key, the slot's root */
{
    char nm[16];
    slot_write(ui.slot);                         /* (the walk's: its kind and type kept, the root yours) */
    knob_set(P_CR0 + ui.slot, (int)((5u + key) % 12u));
    if (!proj.par[P_CQ0 + ui.slot])
        knob_set(K_CQ, EN_CQ_MINOR);
    say(slot_label(ui.slot, nm), 0);
}
static uint8_t edit_new;                         /* EDIT held on: the new progression made this hold */
static void edit_released(uint32_t held)
{
    if (edit_new) {                              /* (held on: done already) */
        edit_new = 0;
    } else if (held >= NEXT_HOLD) {              /* held: the next chord */
        en_next();
        say("NEXT CHORD", en_playing ? "ON THE BAR" : 0);
        card_show("NEXT CHORD", en_playing ? "on the bar" : "", K_PULSE, 0);
    } else if (ui.view == V_CHORDS) {            /* tapped: the Chords page (one page: again stays) */
        ;
    } else {
        if (ui.perf) {                           /* (a page's button leaves PERFORM: the keys the scale again) */
            perf_set(0);
            set_view(V_DUB);
        }
        ui.chords_from = (uint8_t)ui.view;
        set_view(V_CHORDS);
    }
}

/* ---------------------------------------------------------- the pattern --- */
/* the Drums button a third time: the Pattern page. KNOB 1 the lane (kick, shaker, open hat, rim), the white keys
 * its sixteen steps (a key, a step: on or off), a black key held with a white one: that step accented; KNOB 2
 * the accents' strength, KNOB 3 the lane's chance, KNOB 4 Play: Auto (generated, as ever) or Pattern. The first
 * edit takes the pattern over from what Auto plays. The arrangement still takes lanes out (a Break, a fill) */
static const uint8_t STEP_KEY[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};   /* the white keys */
#ifdef AISLING_FX
static void ped_key(int p, uint32_t others)      /* a pedal's white key: that pedal alone; one of a chain's, shown;
                                                  * with another's held, in or out */
{
    int q;
    for (q = 1; q < EN_NPED; q++)
        if (q != p && (others >> STEP_KEY[q - 1] & 1u)) {
            ped_add(p);
            return;
        }
    if (en_chain >> p & 1u)
        ped_show(p);
    else
        ped_pick(p);
}
#endif
/* (BERLIN, spec 13) the black keys in normal playing: an effect each while held, eight of the grid's and three moves
 * (EN_MV_*, coded 100 + the move) */
#define NBLACK 11
static const uint8_t BLACK_KEY[NBLACK] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
static const uint8_t BLACK_DO[NBLACK] = {EN_FX_TAKEOFF, EN_FX_SUPERNOVA, EN_FX_TWITTER, EN_FX_REPEAT, EN_FX_SHIMMER,
                                         EN_FX_FREEZE, EN_FX_OCTAVE, EN_FX_RETURN, 100 + EN_MV_RISE, 100 + EN_MV_CLOSE,
                                         100 + EN_MV_TRANSPOSE};
/* (AISLING) the first three black keys (the user's OP1, OP2, OP3) named as the user asked: Ceo, Macalla, Fras */
static const char *const BLACK_NAME[NBLACK] = {"Ceo", "Macalla", "Fras", "Repeat", "Shimmer", "Freeze",
                                               "Octave", "Return", "Rise", "Close", "Transpose"};
static int black_of(uint32_t key)                /* the black key's index (0..10), or -1 */
{
    int b;
    for (b = 0; b < NBLACK && BLACK_KEY[b] != key; b++)
        ;
    return b < NBLACK ? b : -1;
}
static void black_set(int b, int on)             /* a black key's effect on or off, to the engine */
{
    const int d = BLACK_DO[b];
    if (d >= 100)
        ui.mv = (uint8_t)(on ? ui.mv | (d - 100) : ui.mv & ~(d - 100));
    else
        ui.bfx = on ? ui.bfx | 1u << d : ui.bfx & ~(1u << d);
    fx_send();
}
static uint32_t lane_steps(int d) { return proj.par[P_SMODE] ? (uint32_t)(uint16_t)proj.par[P_SGATE0 + d] : en_seq_lane[d]; }
static void pattern_key(uint32_t key, uint32_t keys)
{
    int st, d = ui.lane, acc;
    uint32_t m, black = 0;
    char t[24];
    for (st = 0; st < 16 && STEP_KEY[st] != key; st++)
        ;
    if (st >= 16)
        return;                                  /* (a black key: an accent's, with a white one) */
    for (m = 0; m < 16; m++)
        keys &= ~(1u << STEP_KEY[m]);
    black = keys;
    if (!proj.par[P_SMODE]) {                    /* the first edit: Auto's pattern, taken over */
        int k;
        for (k = 0; k < EN_NDRUM; k++)
            knob_set(P_SGATE0 + k, (int)(int16_t)(uint16_t)en_seq_lane[k]);
        knob_set(P_SACC0, (int)(int16_t)en_seq_acc[0]);
        knob_set(P_SACC1, (int)(int16_t)en_seq_acc[1]);
        knob_set(P_SMODE, 1);
    }
    m = (uint32_t)(uint16_t)proj.par[P_SGATE0 + d];
    acc = (int)((uint32_t)(uint16_t)proj.par[P_SACC0 + lane_seq(d)] >> st & 1u);
    if (black) {                                 /* accent it (on, too), or not: the lane's sequence's accents */
        knob_set(P_SACC0 + lane_seq(d), (int)(int16_t)(uint16_t)((uint32_t)(uint16_t)proj.par[P_SACC0 + lane_seq(d)] ^ (1u << st)));
        knob_set(P_SGATE0 + d, (int)(int16_t)(uint16_t)(m | 1u << st));
        acc = !acc;
    } else {
        knob_set(P_SGATE0 + d, (int)(int16_t)(uint16_t)(m ^ 1u << st));
    }
    t[0] = 0;
    itoa_u((uint32_t)st + 1u, t);
    say_as(LANE_NAME[d], 0, 0);
    if (ann_on()) {
        sp_n = 0;
        sp_buf[0] = 0;
        sp_cat("Step ");
        sp_cat(t);
        sp_cat(black ? (acc ? " accented" : " not accented") : (proj.par[P_SGATE0 + d] >> st & 1 ? " on" : " off"));
        ann_say(sp_buf, 0, ANN_NOW);
        sp_said = 1;
    }
}

/* ------------------------------------------------------------ buttons --- */
static void set_view(int v)
{
    ui.view = (uint8_t)v;
    ui.touched = -1;
}

#ifdef AISLING_FX
#define FX_BTNS (1u << B_HOME | 1u << B_GLO)
#endif
static void button(int b)
{
    int v;
#ifdef AISLING_FX
    if (!(FX_BTNS >> b & 1u))
        return;                                  /* (SAVE tapped: nothing) */
#endif
    if (ui.perf && b == B_SAVE) {                /* (1.3) SAVE tapped in PERFORM: the Lead's FORGET, PERFORM kept
                                                  * (held, it still saves; the Noise page: from any other page) */
        lead_forget();
        return;
    }
    if (ui.perf && (b == B_HOME || b == B_ENV || b == B_ARP || b == B_LFO || b == B_SEQ || b == B_FX || b == B_GLO ||
                    b == B_SAVE || b == B_EDIT)) {   /* (1.3.0) a page's button leaves PERFORM: the keys the scale
                                                      * again, the page its first (SEL brings PERFORM back) */
        perf_set(0);
        set_view(V_DUB);
        if (b == B_HOME)
            return;
    }
    if (sound_of(ui.view) >= 0 && b == VIEW_BTN[ui.view]) {   /* the layer's button again: its sound page */
        set_view(sound_of(ui.view));
        return;
    }
    if (parent_of(ui.view) >= 0 && b == VIEW_BTN[parent_of(ui.view)]) {   /* again: the layer's next page; the last,
                                                                           * back to its first */
        set_view(next_page(ui.view));
        return;
    }
    if (b == B_FX && (ui.view == V_SPACE || ui.view == V_ESND)) {   /* FX again: the Echo page; again: back */
        set_view(ui.view == V_SPACE ? V_ESND : V_SPACE);
        return;
    }
    if (b == B_GLO && (ui.view == V_SETUP || ui.view == V_ARC || ui.view == V_SET)) {   /* GLO again: the Arc (how
                                                  * the piece builds); again: (1.4) the journey's Set list; again: back */
#ifdef AISLING_FX
        set_view(ui.view == V_SETUP ? V_SET : V_SETUP);   /* (FX-1: the pedals' list; again: back) */
#else
        if (ui.view == V_ARC)
            ui.jr_cur = (uint8_t)proj.piece;     /* (it opens on the piece playing) */
        set_view(ui.view == V_SETUP ? V_ARC : ui.view == V_ARC ? V_SET : V_SETUP);
#endif
        return;
    }
#ifdef AISLING_FX
    if (b == B_HOME && ui.view == V_DUB) {       /* (FX-1: HOME is the pedal, and only that) */
        return;
    }
#else
    if (b == B_HOME && (ui.view == V_DUB || ui.view == V_KEY)) {   /* HOME again: the Key page (the key and the
                                                  * tempo); again: (1.11) the Bar and Just; again: back */
        set_view(ui.view == V_DUB ? V_KEY : V_TUNE);
        return;
    }
#endif
    for (v = 0; v < NPAGES; v++)                 /* a page's button: its page */
        if (VIEW_BTN[v] == b) {
            set_view(v);
            return;
        }
    switch (b) {
    case B_SEL:                                  /* PERFORM; again: back to the page it came from (0.5; a page's
                                                  * button leaves it too, for that page). Off the Mix page (D4
                                                  * held), back to PERFORM's */
        if (!ui.perf)
            perf_set(1);
        else if (ui.view == V_MIX)
            set_view(V_PERF);
        else
            perf_set(0);
        break;
    case B_EDIT:                                 /* (its release: edit_released, in input) */
        break;
    case B_PLAY:
        sp_tp.playing = !en_playing;
        sp_tp.play_t = plat_ms();
        if (en_playing) {
            en_play(0);
            say("RESTING", 0);
        } else {
            en_seed(plat_ms());
            en_play(1);
            say("PLAYING", 0);
        }
        break;
    case B_REC:
        if (plat_ms() - ui.down_t[B_REC] >= GRID_HOLD)
            break;                               /* held long enough for the grid: only a tap is dub hold */
        say("HOLD", en_frozen ? "OFF" : "ON");
        en_freeze(!en_frozen);                   /* the engine takes it at its next block */
        break;
    case B_SAVE:                                 /* the Noise page (saving: held, as GLO; or Setup's KNOB 4) */
        if (atm_view(ui.view)) {                 /* (SAVE again steps through: its sound, its Move page, back) */
            set_view(ui.view == V_NSND ? V_NSND2 : ui.view == V_NSND2 ? V_AMOVE : V_NSND);
        } else {
            ui.noise_from = (uint8_t)ui.view;
            set_view(V_NSND);
        }
        break;
    default: break;
    }
}

/* ---------------------------------------------------------- OCT- / OCT+ --- */
/* (the user, 2026-10-28) on the Sequence's, the Lead's and Sequence 2's pages (oct_layer): its octave, a step a tap
 * (on its release; none held on, none when both are down: so the update mode, both held 5 s, main_fm1.c, moves
 * nothing), said; lit while that octave is above (OCT+) or below (OCT-) its home, where the piece was loaded (oct_home).
 * The Drone's and the Atmosphere's pages, and pages of no layer: nothing. (The levels are SELECT's now, with the ring;
 * the mutes PERFORM's) */
#define OCT_SHOW 1200u                           /* the ring up after the last turn, then OCT_FADE fading */
#define OCT_FADE 250u
#define NO_OCT 0xFFu
static const uint8_t LAYER_LEVEL[NLAYER] = {P_CHORD, P_SEQ, P_LEAD, P_SEQ2, P_CRACKLE};
static const uint8_t LAYER_OCT[NLAYER] = {NO_OCT, P_SEQOCT, P_LOCT, P_SEQ2OCT, NO_OCT};
static const char *const LAYER_NAME[NLAYER] = {"DRONE", "SEQ", "LEAD", "SEQ 2", "ATMOS"};
static const char *const OCT_NAME[NLAYER] = {"", "SEQ OCTAVE", "LEAD OCTAVE", "SEQ 2 OCTAVE", ""};
static void oct_home_take(void)                  /* a piece loaded (or reset): its octaves, the lights' home */
{
    int l;
    for (l = 0; l < NLAYER; l++)
        if (LAYER_OCT[l] != NO_OCT)
            ui.oct_home[l] = (int8_t)proj.par[LAYER_OCT[l]];
}
static void oct_show(int l)                      /* the ring up (from where it was, if it was: it glides) */
{
    uint32_t now = plat_ms();
    if (ui.oct_ring != l + 1 || now >= ui.oct_until + OCT_FADE)
        ui.oct_v = (float)proj.par[LAYER_LEVEL[l]] * 0.01f;
    ui.oct_ring = (uint8_t)(l + 1);
    ui.oct_until = now + OCT_SHOW;
    ui.oct_pulse = now;
}
static int oct_ring_on(uint32_t now)             /* the ring's layer + 1, while it shows on this page (else 0) */
{
    if (!ui.oct_ring || now >= ui.oct_until + OCT_FADE || oct_layer(ui.view) != ui.oct_ring - 1)
        return 0;
    return ui.oct_ring;
}
static void level_turn(int l, int32_t e)         /* SELECT on a layer's page: its level, 1 a detent */
{
    char t[8];
    knob_set(LAYER_LEVEL[l], proj.par[LAYER_LEVEL[l]] + (int)e);
    itoa_u((uint32_t)proj.par[LAYER_LEVEL[l]], t);
    say(LAYER_NAME[l], t);
    oct_show(l);
}
static void energy_turn(int32_t e)               /* (the user, 2026-10-28) SELECT on HOME: Energy, PERFORM's, 1 a
                                                  * detent (the keys still the Lead's); held as a turn of its knob */
{
    char t[8];
    knob_set(K_ENERGY, knob_get(K_ENERGY) + (int)e);
    knob_text(K_ENERGY, t);
    say("ENERGY", t);
    ui.sel_until = plat_ms() + 1200u;
}
static void oct_step(int b)
{
    int l = oct_layer(ui.view), k;
    char t[12];
    if (l < 0 || LAYER_OCT[l] == NO_OCT)
        return;
    k = LAYER_OCT[l];
    knob_set(k, knob_get(k) + (b == B_OCTUP ? 1 : -1));
    en_param_text(k, knob_get(k), t);
    say(OCT_NAME[l], t + (t[0] == '+'));         /* (as the knob shows it: "1", not "+1") */
    if (view_knob(ui.view, 1) == k) {            /* (the page's Octave knob, lit a moment) */
        ui.touched = 1;
        ui.touch_until = plat_ms() + 1200u;
    }
}
static int undo_restore(const undo_t *s, char *what, int cap)   /* only what differs: the rest doesn't hear it */
{
    const int endless = !(proj.par[P_PMODE] & EN_PLOOP);
    int p, n = 0, last = 0, i, k = 0;
    char v[12];
    for (p = 0; p < P_NPARAMS; p++)
        if (!undo_skip(p, endless) && proj.par[p] != s->par[p]) {
            proj.par[p] = s->par[p];
            en_set(p, proj.par[p]);
            last = p;
            n++;
        }
    if (proj.pool != s->pool) {
        proj.pool = s->pool;
        en_pool(proj.pool);
        last = P_MODE;
        n += n ? 0 : 1;                          /* (a mode: its pool and its number, one change) */
    }
    if (n == 1) {                                /* the one setting, and where it is now */
        const char *nm = en_param_info(last)->name;
        while (*nm && k < 14 && k < cap - 1)
            what[k++] = *nm++;
        en_param_text(last, proj.par[last], v);
        if (k < cap - 1)
            what[k++] = ' ';
        for (i = 0; v[i] && k < cap - 1; i++)
            what[k++] = v[i];
        what[k] = 0;
    } else {
        static const char SET[] = " settings";
        itoa_u((uint32_t)n, what);
        while (what[k])
            k++;
        for (i = 0; SET[i] && k < cap - 1; i++)
            what[k++] = SET[i];
        what[k] = 0;
    }
    return n;
}
static void undo_step(int redo)                  /* HOME held, OCT- or OCT+ */
{
    const char *head = redo ? "REDO" : "UNDO";
    char t[24];
    undo_close();
    if (!(redo ? ud.rn : ud.un)) {
        say(head, "NOTHING");
        card_show(redo ? "NOTHING TO REDO" : "NOTHING TO UNDO", 0, K_DIM, 0);
        return;
    }
    undo_capture(&ud.shadow);                    /* (as it is now: the other way back. Restored first, because
                                                  * with the array full the two share a place) */
    if (redo) {
        undo_restore(&ud.hist[UNDO_N - ud.rn], t, (int)sizeof t);
        ud.hist[ud.un] = ud.shadow;
        ud.rn--, ud.un++;
    } else {
        undo_restore(&ud.hist[ud.un - 1], t, (int)sizeof t);
        ud.hist[UNDO_N - 1 - ud.rn] = ud.shadow;
        ud.un--, ud.rn++;
    }
    undo_capture(&ud.shadow);
    ui.dirty = 1;                                /* (saved at rest, as any edit: the stack itself never is) */
    say(head, t);
    card_show(head, t, K_ACC, 0);
}
static void oct_press(int b)
{
    const int other = b == B_OCTUP ? B_OCTDN : B_OCTUP;
    if (ui.btn >> B_HOME & 1u) {                 /* (0.5) HOME held: OCT- undoes, OCT+ redoes. HOME's tap and shake
                                                  * and this button's step are off */
        ui.btn_used |= 1u << B_HOME | 1u << b;
        undo_step(b == B_OCTUP);
        return;
    }
    if (ui.btn >> other & 1u)                    /* both down: neither steps */
        ui.btn_used |= 1u << B_OCTDN | 1u << B_OCTUP;
}
static void oct_release(int b)
{
    if (!(ui.btn_used >> b & 1u))
        oct_step(b);                             /* a tap */
}

/* (1.1) SLEEP, Setup's ALGORITHM (ZEN-1's and Penumbra's idea): off, or 15 or 30 minutes, 1, 2, 4 or 8 hours from the
 * last touch (a button, a key, a knob, a note from outside). The sound fades out over the last SLEEP_FADE (a touch
 * then: it comes back up, and the time starts again); then the music stops and the screen and the lights go dark. A
 * new press, key or turn wakes it (MIDI does not: a sequencer left running would): the screen back, the music again if
 * it was playing, faded in; that touch only wakes (sleep_input). Not saved: off at every start. The fade is a gain after MASTER (ui_gain_q12: main_fm1.c), so the USB audio input,
 * taken before MASTER, is not faded; it stops with the music */
#define NSLEEP 7
static const uint16_t SLEEP_MIN[NSLEEP] = {0, 15, 30, 60, 120, 240, 480};
static const char *const SLEEP_NAME[NSLEEP] = {"OFF", "15 MIN", "30 MIN", "1 HOUR", "2 HOURS", "4 HOURS", "8 HOURS"};
static const char *const SLEEP_SAID[NSLEEP] = {"sleep off", "sleep in 15 minutes", "sleep in 30 minutes",
                                               "sleep in 1 hour", "sleep in 2 hours", "sleep in 4 hours",
                                               "sleep in 8 hours"};
#define SLEEP_FADE 30000u                        /* the fade out, ms: by the gain's square, so it sounds even */
#define WAKE_FADE 1000u                          /* back up: the whole way in this at most */
#define WAKE_QUIET 300u                          /* woken: touches still only wake till none for this long */
volatile uint32_t ui_vol_q12 = 4096u;            /* (SESH) the volume a CC 7 set, Q12: after MASTER too */
volatile uint32_t ui_gain_q12 = 4096u;           /* the gain after MASTER, Q12 (the audio's: main_fm1.c, amb_host.c) */
static struct {
    uint8_t set;                                 /* SLEEP_MIN's index */
    uint8_t asleep, was_playing;
    uint8_t waking;                              /* woken: the touch that woke it not let through yet */
    uint32_t gain_t, quiet_t;                    /* the gain's last step; woken, the last touch */
} sl;
static void sleep_turn(int e)                    /* (a step a detent; off at the left, 8 hours at the right) */
{
    int v = (int)sl.set + e;
    sl.set = (uint8_t)(v < 0 ? 0 : v >= NSLEEP ? NSLEEP - 1 : v);
    say_as("SLEEP", SLEEP_NAME[sl.set], 0);
    if (ann_on()) {                              /* (in words: "sleep in 30 minutes") */
        ann_say(SLEEP_SAID[sl.set], 0, ANN_NOW);
        sp_said = 1;
    }
}

/* (1.2; the idea is Unholy Union's, Bunker's and Tessera's, the code ours) Evolve's timing, HOME's ALGORITHM: its
 * nudges now and then on a phrase's start, as before, or on every 4th, 8th, 16th or 32nd bar line from the top, every
 * time (Evolve above 40, as ever; at 40 and under, none). Saved, for every piece (proj.evbars); the patterns' own small
 * changes (seq_vary) keep their times */
#define NEVB 5
static const uint8_t EVB_BARS[NEVB] = {0, 4, 8, 16, 32};
static const char *const EVB_NAME[NEVB] = {"NOW AND THEN", "EVERY 4 BARS", "EVERY 8 BARS", "EVERY 16 BARS",
                                           "EVERY 32 BARS"};
static const char *const EVB_SAID[NEVB] = {"evolve now and then", "evolve every 4 bars", "evolve every 8 bars",
                                           "evolve every 16 bars", "evolve every 32 bars"};
static int evb(void) { return proj.evbars < NEVB ? proj.evbars : 0; }
static void evolve_turn(int e)                   /* (a step a detent; now and then at the left, 32 bars at the right) */
{
    int v = evb() + e;
    v = v < 0 ? 0 : v >= NEVB ? NEVB - 1 : v;
    if (v != evb()) {
        proj.evbars = (uint8_t)v;
        mark_dirty();
    }
    say_as("EVOLVE", EVB_NAME[v], 0);
    if (ann_on()) {
        ann_say(EVB_SAID[v], 0, ANN_NOW);
        sp_said = 1;
    }
}

/* (1.2; the idea is Penumbra's, the code ours) MIDI CCs, any channel, USB and the TRS jack: 16-19 (General Purpose 1-4)
 * the four knobs of the page on screen, as KNOB 1-4; 74-79 HOME's four and PERFORM's two, whatever the page: Filter,
 * Evolve, Motion, Drift, Wet, Energy. A CC sets the value outright, 0..127 across the knob's range (the centred ones:
 * 64 is 0), and is a touch, as a note. (1.3) 20-31 and 102-116: PERFORM's 27 effects, a CC a key (pkey_cc). Never SAVE (a DAW's stream would wear the flash); Setup's Lights, Tune and MIDI
 * out are left alone too */
#define CC_PAGE 16
#define CC_VOLUME 7
#define CC_LAYERS 86
#define CC_HANDS 87
#define CC_LVOICE 88                             /* (SESH) 88 the Lead's voice, 89 the Sequence's, 90 Sequence 2's, 92 the
                                                  * Drone's: the voice parameter's value (as ALGORITHM counts them), 127
                                                  * the piece's own again; 91 the layer the keys play (0 the Lead, 1 the
                                                  * Sequence, 2 Sequence 2). None is saved */
#define CC_KEYS 91
#define CC_CVOICE 92
#define CC_GROOVE 93                             /* (SESH) the drum's groove on Sequence 2: 0-31 off, 32-63 a jig's, 64-79
                                                  * Duyek's, 80-95 Sofyan's, (1.11) 96-111 the Dhol's chaal, 112 up a
                                                  * reel's (an older AISLING: 64 or 96 up a reel's, so the new ones fall
                                                  * back to it) */
#define CC_SESSION 83                            /* (1.11, SESH) a session is on: the page says so every bar to each FM-1 at
                                                  * the table, the lead's too, and a leader's chord says it to a follower.
                                                  * The quilt stays away until SESSION_HOLD has gone by without (the user:
                                                  * the quilt is very annoying in a session, 20 Dec 2026) */
#define SESSION_HOLD 120000u
static uint32_t ui_sesh_t;                       /* (when a session last said so; 0: never) */
static int in_session(uint32_t now) { return en_ext || (ui_sesh_t && now - ui_sesh_t < SESSION_HOLD); }
#define CC_FIXED 74
static const uint16_t CC_FIXED_K[7] = {K_FILTER, P_EVOLVE, P_MOTION, P_DRIFT, K_DUB, K_ENERGY, K_CHORUS};
static void cc_in(int n, int v)
{
    int k = K_NONE, j = -1, lo, hi;
    if (n == EN_CC_CHORD || n == CC_SESSION)     /* (a session on: no quilt) */
        ui_sesh_t = plat_ms() | 1u;
    if (n == CC_SESSION)
        return;
    if (n == EN_CC_CHORD) {                      /* (SESH) a leader's chord: kind * 12 + root */
        en_follow(v % 12, v / 12);
        return;
    }
    if (n == CC_VOLUME) {                        /* (SESH) the volume, after MASTER: 127 whole, a square's curve */
        ui_vol_q12 = (uint32_t)(v * v) * 4096u / (127u * 127u);
        return;
    }
    if (n == CC_HANDS) {                         /* (SESH) the Lead for the keys alone, from 64 up: its own line rests */
        en_hands(v >= 64);
        return;
    }
    if (n >= CC_LVOICE && n <= CC_CVOICE && n != CC_KEYS) {   /* (SESH) a layer's voice, from outside */
        static const uint8_t L[5] = {2, 1, 3, 0, 0};             /* (88 the Lead, 89 the Sequence, 90 Sequence 2, 92 the
                                                                  * Drone: en_voice's layers) */
        static const uint8_t VP[4] = {P_CVOICE, P_SVOICE, P_LVOICE, P_S2VOICE};
        const int l = L[n - CC_LVOICE];
        if (v == 127)
            en_voice(l, -1);
        else {
            knob_range(VP[l], &lo, &hi);
            if (v >= lo && v <= hi)              /* (out of range: ignored) */
                en_voice(l, v);
        }
        return;
    }
    if (n == CC_GROOVE) {
        en_groove(v >= 112 ? 1 : v >= 108 ? 6 : v >= 96 ? 5 : v >= 80 ? 4 : v >= 64 ? 3 : v >= 32 ? 2 : 0);
        return;
    }
    if (n == CC_KEYS) {                          /* (SESH) the layer the keys and MIDI notes play */
        if (v <= 2)
            en_keys(v);
        return;
    }
    if (n == CC_LAYERS) {                        /* (SESH) the layers out, a bit each in their order (Drone 1, Sequence 2,
                                                  * Lead 4, Sequence 2 8, Atmosphere 16) */
        int i;
        ui.mutes = 0;
        for (i = 0; i < NLAYER; i++)
            if (v >> i & 1)
                ui.mutes |= LAYER_MUTE[i];
        perf_mutes();
        return;
    }
    if ((k = cc_pkey(n)) >= 0) {                 /* (1.3) an effect, held while its CC is 64 or over: on any page */
        const uint32_t b = 1u << k;
        if (v >= 64) {                           /* (1.4) 64..127 its amount too: 127 full, as 1.3 */
            const int was = ui.pamt[k];
            ui.pamt[k] = (uint8_t)(v > 127 ? 127 : v);
            if (!(ui.pcc & b)) {
                ui.pcc |= b;
                fx_send();
                say(PKEY[k].name, 0);
            } else if (was != ui.pamt[k])
                fx_send();
        } else if (v < 64 && (ui.pcc & b)) {
            ui.pcc &= ~b;
            fx_send();
        }
        ui.act_t = plat_ms();
        return;
    }
    k = K_NONE;
    if (n >= CC_PAGE && n < CC_PAGE + 4) {
        if (grid_up())
            return;                              /* (the grid on the screen: the knobs rest, as by hand) */
        j = n - CC_PAGE;
        k = view_knob(ui.view, j);
    } else if (n >= CC_FIXED && n < CC_FIXED + 7) {
        k = CC_FIXED_K[n - CC_FIXED];
    }
    if (k == K_NONE || k == K_CPU || k == K_SAVE || k == K_LEDS || k == K_SCR || k == P_TUNE || k == P_MIDI)
        return;
#ifdef AISLING_FX
    if (k == K_FXIN)                             /* (a controller never takes the port away from the computer) */
        return;
#endif
    knob_range(k, &lo, &hi);
    knob_set(k, lo + (v * (hi - lo) + 63) / 127);
    if (j >= 0) {                                /* (the page's knob: lit, its help, as a turn by hand) */
        ui.touched = (int8_t)j;
        ui.touch_until = plat_ms() + 1200u;
    }
    ui.act_t = plat_ms();                        /* (a touch, as a note: the sleep timer waits) */
}

/* MIDI in (USB and the TRS jack): notes on any channel play the Lead (they added or removed their note from the scale up
 * to 0.3: the scale is the Key page's now); clock and start / stop drive the grid */
static void midi_in(void)
{
    uint32_t pkt;
    while (plat_midi_in(&pkt)) {
        uint32_t st = (pkt >> 8) & 0xFFu, n = (pkt >> 16) & 0x7Fu, v = pkt >> 24;
        if (st == 0xF8u || st == 0xFAu || st == 0xFBu || st == 0xFCu)
            en_clock(st == 0xF8u ? EN_CLK_TICK : st == 0xFAu ? EN_CLK_START : st == 0xFBu ? EN_CLK_CONTINUE : EN_CLK_STOP);
        else if ((st & 0xF0u) == 0x90u || (st & 0xF0u) == 0x80u) {
            en_lead_midi((int)n, (st & 0xF0u) == 0x90u ? (int)v : 0);   /* (on: its velocity, for a Sequence's (SESH)) */
            if ((st & 0xF0u) == 0x90u && v)      /* (1.1) a note played from outside is a touch: the sleep timer waits
                                                  * (asleep, MIDI never reaches here: sleep_input) */
                ui.act_t = plat_ms();
        }
        else if ((st & 0xF0u) == 0xB0u && (n == 120u || n == 123u)) {
            en_lead_midi(-1, 0);                 /* (all sound off, all notes off: a DAW's stop, say) */
            if (ui.pcc) {                        /* (1.3: and the effects a CC held) */
                ui.pcc = 0;
                fx_send();
            }
        }
        else if ((st & 0xF0u) == 0xB0u)
            cc_in((int)n, (int)v);               /* (1.2) */
#ifdef AISLING_FX
        else if ((st & 0xF0u) == 0xC0u) {        /* (FX-1: program change 0, 1 ..: a pedal) */
            if (n < NPED - 1u && (int)n + 1 != en_pedal)
                ped_pick((int)n + 1);
            ui.act_t = plat_ms();
        }
#else
        else if ((st & 0xF0u) == 0xC0u && n < NPIECES * (pack_have() ? 2u : 1u)) {   /* (packs: 8-15 the pack's) */   /* (1.1, Penumbra's idea) program change 0-7, any
                                                  * channel: that piece, as PRESET turned to it. The one playing:
                                                  * nothing (a DAW sends it at every clip's start; not grown again) */
            if ((int)n != proj.piece + NPIECES * bank)
                set_piece_bank((int)n / NPIECES, (int)n % NPIECES);
            ui.act_t = plat_ms();                /* (a touch, as a note: the sleep timer waits) */
        }
#endif
    }
}


#define RESET_HOLD 1500u                 /* GLO held on: the piece back to its recipe */

/* NUDGE: a layer's button held (ENV the Drone, ARP the Sequence, LFO the Lead, SEQ Sequence 2): its sound a small step
 * further, a few of its values each a few units, a walk pulled back to the piece's recipe (the further a value has
 * gone, the likelier it steps back), so nudges explore round the piece's sound and never wander off. The biggest
 * change said, and the layer's sound page shown, that knob lit. Evolve nudges by itself: now and then on a phrase's
 * first bar, one layer, a smaller step (nudge_tick) */
#define NUDGE_HOLD 500u
#define SHAKE_HOLD 1500u                  /* held on: a shake (a new voice, every value a big step) */
#define NNUDGE 6
#define NHAND 5                                  /* (0.5) those a held button nudges: SAVE held saves now, so the Atmosphere
                                                  * moves by Evolve and HOME's shake only */
static const uint8_t NUDGE_BTN[NNUDGE] = {B_ENV, B_ARP, B_LFO, B_SEQ, B_FX, B_SAVE};
static const char *const NUDGE_NAME[NNUDGE] = {"DRONE", "SEQ", "LEAD", "SEQ 2", "SPACE", "ATMOS"};
static const uint8_t NUDGE_PAR[NNUDGE][6] = {   /* (BERLIN) each layer its own sound, never its sends, octave or the
                                                  * piece's frame (the Lead's reverb and echo stay where set: the user) */
    {P_CATT, P_CCOL, P_CRES, P_DREL, P_PHASER, P_PEDAL},   /* the Drone */
    {P_CUTOFF, P_DECAY, P_SACCENT, P_CUTOFF, P_DECAY, P_SACCENT},   /* the Sequence */
    {P_LTONE, P_LATT, P_VIB, P_GLIDE, P_LTONE, P_VIB},   /* the Lead */
    {P_S2CUT, P_S2DEC, P_S2CUT, P_S2DEC, P_S2CUT, P_S2DEC},   /* Sequence 2 */
    {P_ECHO, P_FEEDBACK, P_REVERB, P_SIZE, P_CLOUD, P_ECHO},   /* (the space: FX; its shake, a new echo time) */
    {P_NCOL, P_NGRAIN, P_NTUNE, P_NROOM, P_NCOL, P_NGRAIN},   /* (the noise: SAVE; its shake, a new character) */
};
static uint32_t nudge_seed = 0x9E3779B9u;
static int nrand(int n)
{
    nudge_seed = nudge_seed * 1664525u + 1013904223u;
    return n > 0 ? (int)((nudge_seed >> 8) % (uint32_t)n) : 0;
}
enum { NUDGE_EVOLVE, NUDGE_HAND, NUDGE_SHAKE };
/* how a nudge goes: EVOLVE (Evolve's, 1-2 values, half steps, nothing said), HAND (the button held: 3-4 values, steps
 * up to an eighth of the range), SHAKE (held on: a new voice or kit, and every value a big step). Each value walks
 * from where it is, pulled back to the recipe: back as likely as it is far from it, always back from a quarter of
 * the range away */
static uint8_t nudge_quiet;                      /* (HOME held on: the shakes all at once, said once, the page kept) */
static void nudge(int layer, int how)
{
    static const uint8_t SND[NNUDGE] = {V_CSND, V_PSND, V_BSND, V_DSND, V_SPACE, V_NSND};
    static const uint8_t VOICE[NNUDGE] = {P_CVOICE, P_SVOICE, P_LVOICE, P_S2VOICE, P_ETIME, P_NCHAR};
    int16_t rec[P_NPARAMS];
    uint16_t pool;
    int j, best = -1, bd = 0, n, np = 0;
    uint8_t pick[8];
    char vn[24] = "";
    if (how != NUDGE_EVOLVE && !nudge_quiet)     /* (a nudge is its own step back, however soon after an edit) */
        undo_close();
    if (how == NUDGE_SHAKE && layer == 4) {      /* the space's: another echo time */
        int nt = en_param_info(P_ETIME)->hi + 1, cur = proj.par[P_ETIME], v = (cur + 1 + nrand(nt - 1)) % nt;
        knob_set(P_ETIME, v);
        en_param_text(P_ETIME, v, vn);
    } else if (how == NUDGE_SHAKE) {             /* a new voice (another than this), first: the values then fit it */
        const en_param_t *pi = en_param_info(VOICE[layer]);
        int nv = pi->hi - pi->lo + 1 - (layer == 0), cur = proj.par[VOICE[layer]], v;
        v = (cur + 1 + nrand(nv > 1 ? nv - 1 : 1)) % nv;   /* (the chord's: not Noise, the last, an effect more
                                                             * than a colour; ALGORITHM still has it) */
        if (v == cur)
            v = (v + 1) % nv;
        set_voice(VOICE[layer], v);
        en_param_text(VOICE[layer], proj.par[VOICE[layer]], vn);
    }
    piece_recipe(proj.piece, rec, &pool);
    for (j = 0; j < 6; j++) {                    /* (the values to choose from, each once) */
        int q, dup = 0;
        for (q = 0; q < np; q++)
            dup |= pick[q] == NUDGE_PAR[layer][j];
        if (!dup)
            pick[np++] = NUDGE_PAR[layer][j];
    }
    n = how == NUDGE_SHAKE ? np : how == NUDGE_HAND ? 3 + nrand(2) : 1 + nrand(2);
    for (j = 0; j < n && np; j++) {
        int w = nrand(np), p = pick[w], lo = en_param_info(p)->lo, hi = en_param_info(p)->hi;
        int st = (hi - lo) / (p == P_DECAY || p == P_CUTOFF || p == P_FEEDBACK ? 16 : 8), v = proj.par[p], d;
        pick[w] = pick[--np];                    /* (not twice in one nudge) */
        if (how == NUDGE_EVOLVE)
            st = (st + 1) / 2;
        else if (how == NUDGE_SHAKE)
            st = st * 3 / 2;
        if (st < 1)
            st = 1;
        d = 1 + nrand(st);                       /* a step of 1..st; back towards the recipe as likely as it is far
                                                  * from it (a quarter of the range away: always back), else either way */
        if (v != rec[p] && nrand(hi - lo) < 4 * (v > rec[p] ? v - rec[p] : rec[p] - v))
            d = v > rec[p] ? -d : d;
        else if (nrand(2))
            d = -d;
        v += d;
        v = v < lo ? lo : v > hi ? hi : v;
        d = v - proj.par[p];
        if (!d)
            continue;
        knob_set(p, v);
        if (d * d > bd * bd)
            best = p, bd = d;
    }
    if (how == NUDGE_EVOLVE)
        return;
    {   /* said: "CHORD NUDGE  Colour +9", "CHORD SHAKE  Keys" */
        char t[24], head[16], v[8];
        const char *nm = how == NUDGE_SHAKE ? vn : best >= 0 ? en_param_info(best)->name : "";
        int k = 0, i;
        while (*nm && k < (how == NUDGE_SHAKE ? 23 : 14))
            t[k++] = *nm++;
        if (how == NUDGE_HAND && best >= 0) {
            t[k++] = ' ';
            t[k++] = bd > 0 ? '+' : '-';
            itoa_u((uint32_t)(bd > 0 ? bd : -bd), v);
            for (i = 0; v[i] && k < 23; i++)
                t[k++] = v[i];
        }
        t[k] = 0;
        for (i = 0; NUDGE_NAME[layer][i]; i++)
            head[i] = NUDGE_NAME[layer][i];
        for (k = 0; (how == NUDGE_SHAKE ? " SHAKE" : " NUDGE")[k] && i < 15; k++)
            head[i++] = (how == NUDGE_SHAKE ? " SHAKE" : " NUDGE")[k];
        head[i] = 0;
        if (!nudge_quiet)
            say(head, t);
        if (how != NUDGE_EVOLVE && !nudge_quiet) /* (yours, not Evolve's: a card in the middle too) */
            card_show(head, t, how == NUDGE_SHAKE ? K_FROST : K_PULSE, how == NUDGE_SHAKE);
    }
    if (!ui.perf && !nudge_quiet) {
        if (SND[layer] == V_NSND && ui.view != V_NSND) {
            ui.noise_from = (uint8_t)ui.view;   /* (SAVE again goes back there) */
        }
        set_view(SND[layer]);
        for (j = 0; j < 4; j++)
            if (view_knob(ui.view, j) == best && how == NUDGE_HAND) {
                ui.touched = (int8_t)j;
                ui.touch_until = plat_ms() + 1500u;
            }
    }
}
#ifdef EN_HOST
static uint32_t ui_evolve_n, ui_evolve_bar;      /* Evolve's nudges so far, and the bar of the last */
#endif
/* (1.4) the journey: a stay on each piece (Setup's SELECT: off, 5, 10, 20 or 40 minutes), then the glide to the next
 * of the set list, on a phrase's start. A touch, or a piece picked, and the stay starts again. Not saved: off at
 * every start, as Sleep; nor is anything it does (the pieces are left as they were saved) */
#define NJR 5
static const uint8_t JR_MIN[NJR] = {0, 5, 10, 20, 40};
static const char *const JR_NAME[NJR] = {"OFF", "5 MIN", "10 MIN", "20 MIN", "40 MIN"};
static const char *const JR_SAID[NJR] = {"journey off", "journey, 5 minutes a piece", "journey, 10 minutes a piece",
                                         "journey, 20 minutes a piece", "journey, 40 minutes a piece"};
static uint32_t jr_touch(void) { return (int32_t)(ui.act_t - ui.turn_t) > 0 ? ui.act_t : ui.turn_t; }
static int jr_next(void)                         /* the set list's next piece after this one: -1, there's no other */
{
    int i;
    for (i = 1; i < NPIECES; i++)
        if (!(ui.jr_out >> (proj.piece + i) % NPIECES & 1u) && !piece_empty(bank, (proj.piece + i) % NPIECES))
            return (proj.piece + i) % NPIECES;
    return -1;
}
/* (1.4) the day and the weather: a slow round laid over whatever plays. The light: the plucks' filter, the pings'
 * tone and the plate's size, open by day, darker and closer at night; the pace: Density a few points; the weather:
 * the Atmosphere's level, three fronts a day, and at the heaviest a shower (Fras, lightly, 40 s at most). All as
 * offsets in the engine (en_day), so the piece's own values never move and nothing is marked to save. The time
 * runs while it plays; it begins at dawn. Off: every offset 0, and the sound as it was to the bit */
#define DAY_NP 5
static const uint8_t DAY_MIN[NDAY] = {0, 20, 60, 180};
static const struct { uint8_t p; int8_t day, night; } DAY_P[DAY_NP - 1] = {
    {P_CUTOFF, 8, -12}, {P_SWEEP, 6, -10}, {P_SIZE, 8, -10}, {P_DENSITY, 4, -6}};
static struct {
    uint32_t t, span, last, calc, sh_t;          /* ms into the day; a day; the tick before; the last sum; the shower's start */
    int8_t sent[DAY_NP];
    uint8_t wet;
} dy;
static float dy_frac(float x) { return x - (float)(int32_t)x; }
static float dy_ph(void) { return dy.span ? (float)dy.t / (float)dy.span : 0.0f; }   /* 0 dawn, .25 noon, .5 dusk */
static float dy_light(float ph) { return fm_sinf(FM_TWO_PI * dy_frac(ph)); }   /* -1 midnight .. 1 noon */
static float dy_weather(float ph)                /* 0 fair .. 1 the worst of it */
{
    const float f = fm_sinf(FM_TWO_PI * dy_frac(3.0f * ph + 0.15f));
    return f <= 0.0f ? 0.0f : f * (0.55f + 0.45f * fm_sinf(FM_TWO_PI * dy_frac(ph + 0.45f)));
}
static void dy_send(float l, float w, int on)
{
    int i;
    for (i = 0; i < DAY_NP; i++) {
        const float v = !on ? 0.0f : i == DAY_NP - 1 ? -6.0f + 26.0f * w
                      : l > 0.0f ? l * (float)DAY_P[i].day : -l * (float)DAY_P[i].night;
        const int o = (int)(v + (v < 0.0f ? -0.5f : 0.5f));
        if (o != dy.sent[i])
            dy.sent[i] = (int8_t)o, en_day(i == DAY_NP - 1 ? P_CRACKLE : DAY_P[i].p, o);
    }
}
static void fx_send(void);
static void cv_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c);
static void dy_set(int v)
{
    v = v < 0 ? 0 : v >= NDAY ? NDAY - 1 : v;
    if (v == ui.day)
        return;
    if (!ui.day)
        dy.t = 0;                                /* (from off: dawn) */
    else if (v)
        dy.t = (uint32_t)((float)dy.t * (float)DAY_MIN[v] / (float)DAY_MIN[ui.day]);   /* (the same hour) */
    ui.day = (uint8_t)v;
    dy.span = DAY_MIN[v] * 60000u;
    dy.last = plat_ms(), dy.calc = 0;
    if (!v) {
        dy_send(0.0f, 0.0f, 0);
        dy.wet = 0;
        if (ui.shower)
            ui.shower = 0, fx_send();
    }
}
static void dy_tick(void)
{
    const uint32_t now = plat_ms(), dt = now - dy.last;
    float ph, w;
    int wet, sh;
    dy.last = now;
    if (!ui.day)
        return;
    if (en_playing && (dy.t += dt) >= dy.span)
        dy.t -= dy.span;
    if (dy.calc && now - dy.calc < 250u)
        return;
    dy.calc = now | 1u;
    ph = dy_ph(), w = dy_weather(ph);
    dy_send(dy_light(ph), w, 1);
    wet = en_playing && w > 0.8f;
    if (wet && !dy.wet)
        dy.sh_t = now;
    dy.wet = (uint8_t)wet;
    sh = wet && now - dy.sh_t < 40000u;
    if (sh != ui.shower)
        ui.shower = (uint8_t)sh, fx_send();
}
/* the sun by day, the moon by night, on its arc at the top of the main page */
static void draw_sun(void)
{
    const float ph = dy_ph(), f = ph < 0.5f ? 2.0f * ph : 2.0f * ph - 1.0f;
    const int32_t x = 98 + (int32_t)(44.0f * f + 0.5f), y = 14 - (int32_t)(9.0f * fm_sinf(3.14159265f * f) + 0.5f);
    if (ph < 0.5f)
        cv_disc(x, y, 4, K_CLAP);
    else {
        cv_disc(x, y, 4, K_TEXT);
        cv_disc(x + 3, y - 1, 4, K_BG);
    }
}
static void jr_send(void)
{
    perf_mutes();
    en_thin(jr.mask & JR_THIN);
}
static void jr_end(void)
{
    if (!jr.changed)                             /* (it stays: its own tempo back) */
        en_set(P_TEMPO, proj.par[P_TEMPO]);
    jr.on = 0;
    jr.mask = 0;
    jr.since = plat_ms();                        /* (the stay, from here) */
    jr.piece = (uint8_t)proj.piece;
    jr_send();
}
static int jr_go(int to)                         /* the glide to piece `to` begun: 0 if it can't be */
{
    to = (to % NPIECES + NPIECES) % NPIECES;
    if (jr.on || !en_playing || en_frozen || to == proj.piece)
        return 0;
    jr.on = 1, jr.to = (uint8_t)to, jr.changed = 0, jr.n = 0;
    jr.piece = (uint8_t)proj.piece;
    jr.bar = en_bar_no;
    jr.act = jr_touch();
    jr.tempo = proj.par[P_TEMPO];
    jr.mask = EN_M_BASS;                         /* the Lead first */
    jr_send();
    return 1;
}
static void jr_turn(int e)                       /* (a step a detent; off at the left) */
{
    int v = (int)jr.stay + e;
    jr.stay = (uint8_t)(v < 0 ? 0 : v >= NJR ? NJR - 1 : v);
    jr.since = plat_ms();
    jr.piece = (uint8_t)proj.piece;
    say_as("JOURNEY", JR_NAME[jr.stay], 0);
    if (ann_on()) {
        ann_say(JR_SAID[jr.stay], 0, ANN_NOW);
        sp_said = 1;
    }
}
static void jr_tick(void)
{
    const uint32_t b = en_bar_no;
    if (!jr.on) {
        const uint32_t now = plat_ms(), t = jr_touch();
        const uint8_t pb = en_phrase_bar;
        const int top = pb == 0 && jr.pb != 0;   /* a phrase's first bar, just begun */
        int to;
        jr.pb = pb;
        if (!jr.stay)
            return;
        if (!en_playing || proj.piece != jr.piece)   /* (stopped: the time waits; a piece picked: from now) */
            jr.since = now, jr.piece = (uint8_t)proj.piece;
        if ((int32_t)(t - jr.since) > 0)         /* a touch: the whole stay again */
            jr.since = t;
        if (top && now - jr.since >= JR_MIN[jr.stay] * 60000u && (to = jr_next()) >= 0)
            jr_go(to);
        return;
    }
    if (!en_playing || jr_touch() != jr.act || proj.piece != (jr.changed ? jr.to : jr.piece)) {
        /* stopped, a touch, or a piece picked (a program change) */
        jr_end();
        return;
    }
    if (!jr.changed && jr.n >= 4) {              /* the tempo across, bars 4 to 8: only the Drone and the tail sound */
        const int t0 = proj.par[P_TEMPO], t1 = proj.slot[jr.to].par[P_TEMPO];
        uint32_t d = en_bars - jr.six;
        int v;
        d = d > 64u ? 64u : d;
        v = t0 + (t1 - t0) * (int)d / 64;
        if (v != jr.tempo)
            en_set(P_TEMPO, jr.tempo = (int16_t)v);
    }
    if (b == jr.bar)
        return;
    jr.bar = b;
    switch (++jr.n) {
    case 2: jr.mask |= EN_M_KICK | EN_M_HATS; break;
    case 4: jr.mask |= EN_M_PINGS, jr.six = en_bars; break;
    case 6: jr.mask |= JR_THIN; break;
    case 8:                                      /* the piece: set_piece's change, never its save */
        mac_home();
        project_piece(jr.to);
        project_apply();
        oct_home_take();
        en_seed(plat_ms());
        en_regrow();
        say_as("PIECE", piece_name(proj.piece), 0);
        sp_piece();
        undo_clear();
        jr.changed = 1;
        jr.act = jr_touch();
        jr.bar = en_bar_no;
        jr.mask &= ~(uint32_t)JR_THIN;
        break;
    case 10: jr.mask &= ~(uint32_t)EN_M_PINGS; break;
    case 12: jr.mask &= ~(uint32_t)(EN_M_KICK | EN_M_HATS); break;
    case 14: jr.mask &= ~(uint32_t)EN_M_BASS; break;
    case 16: jr_end(); return;
    default: return;
    }
    jr_send();
}

static void nudge_tick(void)                     /* Evolve's nudges: on a phrase's first bar, now and then, one layer;
                                                  * (1.2) or every N bars, every time (evolve_turn) */
{
    static uint8_t last_pb = 0xFF;
    static uint32_t last_bar = 0xFFFFFFFFu;
    const uint8_t pb = en_phrase_bar;
    const uint32_t b = en_bar_no, nb = EVB_BARS[evb()];
    const int ev = proj.par[P_EVOLVE], new_pb = pb != last_pb, new_bar = b != last_bar;
    last_pb = pb;
    last_bar = b;
    if (!(nb ? new_bar : new_pb))
        return;
    if (nb ? b == 0 || b % nb : pb != 0)         /* (every N bars: from bar N on, not the top) */
        return;
    if (!en_playing || en_frozen || ev <= 40 || ui.lock)   /* (Lock: they rest) */
        return;
    ud.evolve = 1;
    if (nb || nrand(100) < (ev - 40) * 2 / 3) {  /* (Evolve 100: 40% of the phrases; 70: 20%; 40 and under: none) */
        nudge(nrand(NNUDGE), NUDGE_EVOLVE);
#ifdef EN_HOST
        ui_evolve_n++, ui_evolve_bar = b;        /* (for the tests: `expect evolves`, `expect evolvebar`) */
#endif
    }
    ud.evolve = 0;
}
static void input(void)
{
    uint32_t btn = plat_buttons() | link_v_btn, keys = plat_keys() | link_v_keys, ch, i;
    int32_t e;
    const int view_was = ui.view;
#ifdef AISLING_FX                                /* (FX-1: a box of pedals: HOME, GLO, SAVE held, and the white keys; the
                                                  * rest, AISLING's, do nothing) */
    btn &= FX_BTNS | 1u << B_SAVE;
    {
        uint32_t w = 0;
        for (i = 0; i < 16; i++)
            w |= 1u << STEP_KEY[i];
        keys &= w;
    }
#endif
    ch = btn ^ ui.btn;
    ui.btn = btn;
    for (i = 0; i < NB; i++) {
        uint32_t m = 1u << i;
        if (!(ch & m))
            continue;
        if (btn & m) {
            ui.btn_used &= ~m;
            ui.down_t[i] = plat_ms();
            if (i == B_GLO)
                ui.reset_done = 0;
            if (i == B_PLAY)                   /* transport on the press */
                button((int)i);
            if (i == B_OCTDN || i == B_OCTUP)
                oct_press((int)i);
        } else if (i == B_OCTDN || i == B_OCTUP) {
            oct_release((int)i);
        } else if (i == B_EDIT) {               /* EDIT: the Chords page (a tap), the next chord (held) */
            edit_released(plat_ms() - ui.down_t[B_EDIT]);
        } else if ((i == B_GLO || i == B_SAVE) && !(ui.btn_used & m) && plat_ms() - ui.down_t[i] >= NUDGE_HOLD) {
            do_save();                           /* SAVE or GLO held and let go: saved (GLO held on: the reset, below,
                                                  * unsaved) */
            if (!ui.dirty)
#ifdef AISLING_FX
                card_show("SAVED", "every pedal, and the settings", K_ACC, 0);
#else
                card_show("SAVED", "all eight pieces", K_ACC, 0);
#endif
        } else if (i == B_SEL && !(ui.btn_used & m) && plat_ms() - ui.down_t[B_SEL] >= NUDGE_HOLD) {
            lock_toggle();                       /* (SEL held: Lock; a tap, PERFORM) */
        } else if (!(ui.btn_used & m) && i != B_PLAY) {
            button((int)i);
        }
    }
    if (ui.view != view_was && (ui.view == V_PAT || ui.view == V_CHORDS || ui.view == V_KEY || ui.view == V_SET ||
                                ui.view == V_PERF))
        ui.flash_until = plat_ms() + FLASH_SHOW; /* (0.5) a button brought a new page: its name, large, for a moment (1.8:
                                                  * only where the page doesn't say it already, top right; the user:
                                                  * "the same word twice") */
    for (i = 0; i < NHAND; i++) {                /* a layer's button held: a nudge; held on: a shake (its release
                                                  * then does nothing) */
        static uint8_t shaken;
        uint32_t m = 1u << NUDGE_BTN[i], held = plat_ms() - ui.down_t[NUDGE_BTN[i]];
        if (!(btn & m)) {
            shaken &= (uint8_t)~(1u << i);
        } else if (!(ui.btn_used & m) && held >= NUDGE_HOLD) {
            ui.btn_used |= m;
            nudge((int)i, NUDGE_HAND);
        } else if ((ui.btn_used & m) && held >= SHAKE_HOLD && !(shaken >> i & 1u) &&
                   (int32_t)(ui.turn_t - ui.down_t[NUDGE_BTN[i]]) <= 0) {
            shaken |= (uint8_t)(1u << i);
            nudge((int)i, NUDGE_SHAKE);
        }
    }
#ifndef AISLING_FX
    {   /* (1.3.0) HOME held on (1.5 s, nothing turned meanwhile): a shake of everything that shakes,
         * the chord, the pings, the bass, the drums and the noise, at once; again and again, till something sounds */
        static uint8_t home_shaken;
        const uint32_t m = 1u << B_HOME;
        if (!(btn & m)) {
            home_shaken = 0;
        } else if (!home_shaken && !(ui.btn_used & m) && plat_ms() - ui.down_t[B_HOME] >= SHAKE_HOLD &&
                   (int32_t)(ui.turn_t - ui.down_t[B_HOME]) <= 0) {
            static const uint8_t ALL[5] = {0, 1, 2, 3, 5};
            int j;
            home_shaken = 1;
            ui.btn_used |= m;
            undo_close();                        /* (all of them one step back) */
            nudge_quiet = 1;
            for (j = 0; j < 5; j++)
                nudge(ALL[j], NUDGE_SHAKE);
            nudge_quiet = 0;
            say("SHAKE", "EVERYTHING");
            card_show("SHAKE ALL", "every layer, and the space", K_FROST, 1);
        }
    }
#endif
    if ((btn >> B_EDIT & 1u) && !edit_new && plat_ms() - ui.down_t[B_EDIT] >= SHAKE_HOLD &&
        (int32_t)(ui.turn_t - ui.down_t[B_EDIT]) <= 0) {   /* EDIT held on: a new progression, the walk's chords
                                                  * all walked again (yours, the gaps and the one playing kept) */
        edit_new = 1;
        undo_close();
        undo_push();                             /* (the walk writes them, not an edit's knob: undo has them too) */
        en_prog_rewalk();
        say("NEW CHORDS", EN_WALK_NAME[(proj.par[P_PMODE] & 3) % EN_NWALK]);
        card_show("NEW CHORDS", EN_WALK_NAME[(proj.par[P_PMODE] & 3) % EN_NWALK], K_FROST, 1);
    }
    ch = keys ^ ui.keys;
    ui.keys = keys;
    for (i = 0; i < NKEYS; i++)
        if (ch >> i & 1u) {
            int down = (int)(keys >> i & 1u);
            if (!down && black_of(i) >= 0)       /* (BERLIN) a black key let go: its effect ends, whatever took it */
                black_set(black_of(i), 0);
            if (!down) {                         /* (BERLIN) a white key let go: the Lead let go of it first, whatever
                                                  * takes the key now (REC, an effect, PERFORM, a page); the engine
                                                  * ignores a release that isn't its key */
                int st;
                for (st = 0; st < 16 && STEP_KEY[st] != i; st++)
                    ;
                if (st < 16)
                    en_lead_key(st, 0);
            }
            if (((btn >> B_REC & 1u) && down) || (!down && ui.fx))
                if (fx_key(i, down))
                    continue;                    /* REC held: the effects (and their keys let go) */
            if (btn >> B_REC & 1u)
                continue;                        /* (REC held: the other keys do nothing) */
            if (ui.view == V_PAT && !ui.perf) {  /* the Pattern page: the white keys, the lane's steps */
                if (down)
                    pattern_key(i, keys);
                continue;
            }
            if (ui.view == V_CHORDS && !ui.perf) {   /* the Chords page: the keys, the slot's root */
                if (down)
                    slot_key(i);
                continue;
            }
            if (ui.perf)
                perf_key(i, (int)(keys >> i & 1u));
            else {                               /* (BERLIN) the white keys: the Lead, in the scale; the black: nothing */
                int st;
                for (st = 0; st < 16 && STEP_KEY[st] != i; st++)
                    ;
#ifdef AISLING_FX                                /* (FX-1: a white key a pedal; the top two, Snail's: let go, catch) */
                if (st < 16 && down) {
                    if (st < NPED - 1)
                        ped_key(st + 1, keys & ~(1u << i));
                    else if ((en_chain >> 2 & 1u) && st >= 14) {
                        en_ped_key = st == 15 ? 1 : 2;
                        say(st == 15 ? "CAUGHT" : "LET GO", 0);
                    }
                }
#else
                if (st < 16 && down)
                    en_lead_key(st, 1);          /* (its release sent above) */
#endif
                if (st >= 16 && down && black_of(i) >= 0) {   /* the black keys: their effects (spec 13) */
                    black_set(black_of(i), 1);
                    say(BLACK_NAME[black_of(i)], 0);
                }
            }
        }
    if (btn || keys || ch)
        ui.act_t = plat_ms();
    midi_in();
    if ((e = plat_enc(EN_SELECT)) != 0) {        /* (the user, 2026-10-28) a layer's pages: its level; HOME: Energy;
                                                  * elsewhere nothing (no pages, no tempo: one knob, one job) */
#ifdef AISLING_FX
        if (ui.view == V_SET)                    /* (FX-1: the list: the pedal) */
            ped_turn(e);
#else
        if (oct_layer(ui.view) >= 0)
            level_turn(oct_layer(ui.view), e);
        else if (ui.view == V_DUB)               /* (HOME: Energy, the user's: to play the keys and push it at once) */
            energy_turn(e);
        else if (ui.view == V_SETUP || ui.view == V_SET)   /* (1.4) Setup and the Set list: the journey's stay */
            jr_turn((int)e);
#endif
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {         /* a layer's page: its voice; the Chords page: the walk */
        int vp = view_voice(ui.view);
        if (atm_view(ui.view)) {   /* the Noise pages: its character */
            int c = ((proj.par[P_NCHAR] + (int)(e % EN_NNCHAR)) % EN_NNCHAR + EN_NNCHAR) % EN_NNCHAR;
            knob_set(P_NCHAR, c);
            say("NOISE", EN_NCHAR_NAME[c]);
        } else if (ui.view == V_CHORDS) {        /* the walk's character: its chords walked again, at once */
            int w = (((proj.par[P_PMODE] & 3) + (int)(e % EN_NWALK)) % EN_NWALK + EN_NWALK) % EN_NWALK;
            knob_set(P_PMODE, (proj.par[P_PMODE] & EN_PLOOP) | w);
            en_prog_rewalk();
            {   /* the character, and what it does */
                static const char *const WHAT[EN_NWALK] = {"Home: stays near home", "Wander: roams wider",
                                                         "Free: goes anywhere"};
                say("WALK", WHAT[w]);
            }
        } else if (ui.view == V_SETUP) {         /* (1.1) Setup: the sleep timer */
            sleep_turn((int)e);
#ifndef AISLING_FX
        } else if (ui.view == V_DUB) {           /* (1.2) HOME: Evolve's timing */
            evolve_turn((int)e);
#endif
        } else if (vp >= 0) {
            set_voice(vp, proj.par[vp] + (int)e);   /* (every detent: a quick turn comes as several at once) */
        }                                        /* (elsewhere: nothing; the scope and the spectrum are gone) */
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
#ifdef AISLING_FX                                /* (FX-1: the pedals, round and round) */
        ped_turn(e);
#else
        set_piece_ring((int)e);
#endif
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_GLO & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_GLO] > RESET_HOLD) {
        ui.reset_done = 1;                     /* held on: the piece back to its recipe (not saved) */
        ui.btn_used |= 1u << B_GLO;
#ifdef AISLING_FX
        if (en_pedal) {                        /* (a pedal: its four knobs as it came; the piece under it stays) */
            for (i = 0; i < 4; i++)
                en_ped[i] = EN_PED_DEF[en_pedal][i];
            project_pedal();
            ui.dirty = 1;
            say("RESET", PED_NAME[en_pedal]);
            card_show("RESET", PED_NAME[en_pedal], K_FROST, 1);
        } else {
#endif
        undo_close();                          /* (and undo brings its settings back) */
        project_piece_reset();
        link_gen++;
        project_apply();
        oct_home_take();
        mac_home();
        en_regrow();
        say("RESET", piece_name(proj.piece));
        card_show("RESET", piece_name(proj.piece), K_FROST, 1);
        mark_dirty();
#ifdef AISLING_FX
        }
#endif
    }
    for (i = 0; i < 4; i++)
        if ((e = plat_enc(EN_K1 + (int)i)) != 0) {
            if (grid_up())
                continue;                        /* (the grid on the screen: the knobs rest) */
            turn(EN_K1 + (int)i, view_knob(ui.view, i), e);
            ui.touched = (int8_t)i;
            ui.touch_until = plat_ms() + 1500u;   /* (1.8: the dial's time, too) */
            ui.act_t = ui.turn_t = plat_ms();
        }
}

/* ------------------------------------------------------------- screen --- */
/* three bands: the header (28 px), the main screen (144), the knobs (68) */
#define HDR_H 28
#define MAIN_Y 28
#define MAIN_H 144
#define KNB_Y 172
#define KNB_H 68

static uint32_t hash(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

/* a rectangle with rounded corners (radius r, up to 6) */
static void cv_round(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
{
    static const uint8_t IN[7][6] = {{0}, {1}, {1, 0}, {2, 1, 0}, {2, 1, 0, 0}, {3, 2, 1, 0, 0}, {4, 2, 1, 1, 0, 0}};
    int32_t j;
    if (r > 6)
        r = 6;
    if (r > h / 2)
        r = h / 2;
    cv_rect(x, y + r, w, h - 2 * r, c);
    for (j = 0; j < r; j++) {
        int32_t d = IN[r][j];
        cv_rect(x + d, y + j, w - 2 * d, 1, c);
        cv_rect(x + d, y + h - 1 - j, w - 2 * d, 1, c);
    }
}

/* a filled circle of radius r (0..6) centred on (cx, cy): HW[r][d] is the half width d rows from the middle */
static void cv_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    static const uint8_t HW[7][7] = {{0}, {1, 0}, {2, 1, 0}, {3, 2, 2, 0}, {4, 4, 3, 2, 0}, {5, 5, 4, 4, 3, 0},
                                     {6, 6, 5, 5, 4, 3, 0}};
    int32_t j;
    if (r <= 0) {
        cv_rect(cx, cy, 1, 1, c);
        return;
    }
    if (r > 6)
        r = 6;
    for (j = -r + 1; j < r; j++) {
        int32_t w = HW[r][j < 0 ? -j : j];
        cv_rect(cx - w, cy + j, 2 * w + 1, 1, c);
    }
}

static void text_c(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(cx - text_w(f, s) / 2, y, f, s, c);
}

/* anti-aliased drawing (X0X's): a pixel blended over the canvas, a disc, and a knob's ring */
static void px_blend(int32_t x, int32_t y, uint16_t c, uint32_t a)
{
    uint16_t *q;
    uint32_t bg;
    y += cv_oy;
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1 || !a)
        return;
    q = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    if (a >= 16u) {
        *q = swap16(c);
        return;
    }
    bg = swap16(*q);
    *q = swap16((uint32_t)(((((c >> 11) * a + (bg >> 11) * (16u - a)) >> 4) << 11) |
                           (((((c >> 5) & 63u) * a + ((bg >> 5) & 63u) * (16u - a)) >> 4) << 5) |
                           (((c & 31u) * a + (bg & 31u) * (16u - a)) >> 4)));
}

static void disc(float cx, float cy, float r, uint16_t c)
{
    int32_t x0 = (int32_t)fm_floorf(cx - r - 1.0f), x1 = (int32_t)(cx + r + 1.0f);
    int32_t y0 = (int32_t)fm_floorf(cy - r - 1.0f), y1 = (int32_t)(cy + r + 1.0f), x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, d = fm_sqrtf(dx * dx + dy * dy);
            px_blend(x, y, c, (uint32_t)(fm_clampf(r - d + 0.5f, 0.0f, 1.0f) * 16.0f + 0.5f));
        }
}

/* (AISLING) the triskele, Newgrange's triple spiral: three spirals, their centres R from (cx, cy), each winding `turns`
 * from its centre out to (cx, cy), where the three meet; a line th wide, each arm drawn to the fraction g (0..1) of
 * its length from its own centre (the launch screen grows it) */
static void triskele_at(float cx, float cy, float R, float turns, float th, float g, float rot, uint16_t c)
{
    const float T = turns * FM_TWO_PI, end = T * fm_clampf(g, 0.0f, 1.0f);
    int k;
    for (k = 0; k < 3; k++) {
        const float phi = FM_TWO_PI * ((float)k / 3.0f - 0.25f) + rot, sx = cx + R * fm_cosf(phi), sy = cy + R * fm_sinf(phi);
        float t;
        for (t = 0.0f; t <= end; t += 0.6f / fm_maxf(R * t / T, 0.6f)) {   /* (a step of ~0.6 px along the arm) */
            const float r = R * t / T, a = phi + FM_PI - (T - t);
            disc(sx + r * fm_cosf(a), sy + r * fm_sinf(a), th * 0.5f, c);
        }
    }
}
static void triskele(float cx, float cy, float R, float turns, float th, float g, uint16_t c)
{
    triskele_at(cx, cy, R, turns, th, g, 0.0f, c);
}

/* (1.3, the user: "more Celtic") a rule as a plait: two strands crossing every PLAIT_P/2 pixels, each passing over
 * the other in turn (the one under broken either side of the crossing), from x0 to x1 about the row y. Under 2
 * crossings' room, a plain line, as before */
#define PLAIT_P 12
static void plait(int32_t x0, int32_t x1, int32_t y, uint16_t c)
{
    int32_t i, n = (x1 - x0) * 2;
    if (x1 - x0 < PLAIT_P) {
        if (x1 > x0)
            cv_rect(x0, y, x1 - x0, 1, c);
        return;
    }
    x1 = x0 + (x1 - x0) / (PLAIT_P / 2) * (PLAIT_P / 2);   /* (it ends on a crossing, the strands together) */
    n = (x1 - x0) * 2;
    for (i = 0; i <= n; i++) {
        const float x = (float)x0 + (float)i * 0.5f, ph = (float)i * (0.5f * FM_TWO_PI / (float)PLAIT_P),
                    d = 2.0f * fm_sinf(ph);
        const int32_t q = i % PLAIT_P, cross = (i + PLAIT_P / 2) / PLAIT_P;   /* (q: half pixels past a crossing, 0..11) */
        const int near = (q <= 2 || q >= PLAIT_P - 2) && i > 2 && i < n - 2;
        if (!(near && (cross & 1)))
            disc(x, (float)y + 0.5f + d, 0.62f, c);
        if (!(near && !(cross & 1)))
            disc(x, (float)y + 0.5f - d, 0.62f, c);
    }
}

/* atan2 in turns, 0..1 from +x going clockwise on screen (y down) */
static float turns(float y, float x)
{
    float ax = fm_fabsf(x), ay = fm_fabsf(y), a = ax < ay ? ax / (ay + 1e-9f) : ay / (ax + 1e-9f), s = a * a, r;
    r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;   /* atan on [0, 1] */
    if (ay > ax)
        r = 1.57079637f - r;
    if (x < 0.0f)
        r = FM_PI - r;
    if (y < 0.0f)
        r = FM_TWO_PI - r;
    return r * (1.0f / FM_TWO_PI);
}

/* a knob: a 270-degree track from 7:30 to 4:30, anti-aliased, round ends; the value filled from
 * the start (or from the top, for a centred value) and a round handle */
static void arc_th(int32_t cx, int32_t cy, int32_t r, float th, float v, uint16_t track, uint16_t fill, uint16_t bg,
                   int bipolar)
{
    const float a0 = 0.375f, sweep = 0.75f;
    float ro = (float)r, ri = ro - th, rm = ro - th * 0.5f, fx = (float)cx + 0.5f, fy = (float)cy + 0.5f, lo, hi;
    int32_t x, y;
    v = fm_clampf(v, 0.0f, 1.0f);
    lo = bipolar ? (v < 0.5f ? v : 0.5f) : 0.0f;
    hi = bipolar ? (v < 0.5f ? 0.5f : v) : v;
    for (y = -r - 1; y <= r + 1; y++)
        for (x = -r - 1; x <= r + 1; x++) {
            float dx = (float)x, dy = (float)y, d = fm_sqrtf(dx * dx + dy * dy), t, a;
            a = fm_clampf(ro + 0.5f - d, 0.0f, 1.0f) * fm_clampf(d - ri + 0.5f, 0.0f, 1.0f);
            if (a <= 0.0f)
                continue;
            t = turns(dy, dx) - a0;
            if (t < 0.0f)
                t += 1.0f;
            t /= sweep;
            if (t > 1.0f)
                continue;
            px_blend(cx + x, cy + y, (t >= lo && t <= hi) ? fill : track, (uint32_t)(a * 16.0f + 0.5f));
        }
    {
        float e0 = a0 * FM_TWO_PI, e1 = (a0 + sweep) * FM_TWO_PI, ev = (a0 + sweep * v) * FM_TWO_PI;
        float el = (a0 + sweep * lo) * FM_TWO_PI;
        disc(fx + fm_cosf(e0) * rm - 0.5f, fy + fm_sinf(e0) * rm - 0.5f, th * 0.5f, lo <= 0.0f && hi > 0.0f ? fill : track);
        disc(fx + fm_cosf(e1) * rm - 0.5f, fy + fm_sinf(e1) * rm - 0.5f, th * 0.5f, hi >= 1.0f ? fill : track);
        if (hi > lo)
            disc(fx + fm_cosf(el) * rm - 0.5f, fy + fm_sinf(el) * rm - 0.5f, th * 0.5f, fill);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, th * 0.5f + 1.3f, bg);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, th * 0.5f + 0.6f, fill);
    }
}

static uint16_t mix(uint16_t a, uint16_t b, int t);
/* (1.8.2) a knob as a torc: arc_th's ring, twisted like a rope (a stripe every few degrees), a ball at each end */
static void arc_torc(int32_t cx, int32_t cy, int32_t r, float th, float v, uint16_t track, uint16_t fill, uint16_t bg,
                     int bipolar)
{
    const float a0 = 0.375f, sweep = 0.75f, nst = (float)r * 1.2f;
    const uint16_t track2 = mix(track, K_TEXT, 4), fill2 = mix(fill, bg, 8), ball = mix(track, K_TEXT, 7);
    float ro = (float)r, ri = ro - th, rm = ro - th * 0.5f, fx = (float)cx + 0.5f, fy = (float)cy + 0.5f, lo, hi;
    int32_t x, y;
    v = fm_clampf(v, 0.0f, 1.0f);
    lo = bipolar ? (v < 0.5f ? v : 0.5f) : 0.0f;
    hi = bipolar ? (v < 0.5f ? 0.5f : v) : v;
    for (y = -r - 1; y <= r + 1; y++)
        for (x = -r - 1; x <= r + 1; x++) {
            float dx = (float)x, dy = (float)y, d = fm_sqrtf(dx * dx + dy * dy), t, a;
            int in, tw;
            a = fm_clampf(ro + 0.5f - d, 0.0f, 1.0f) * fm_clampf(d - ri + 0.5f, 0.0f, 1.0f);
            if (a <= 0.0f)
                continue;
            t = turns(dy, dx) - a0;
            if (t < 0.0f)
                t += 1.0f;
            t /= sweep;
            if (t > 1.0f)
                continue;
            in = t >= lo && t <= hi;
            tw = (int)(t * nst + (d - rm) * 0.5f) & 1;   /* (the twist: the stripes lean across the band) */
            px_blend(cx + x, cy + y, in ? (tw ? fill2 : fill) : (tw ? track2 : track), (uint32_t)(a * 16.0f + 0.5f));
        }
    {
        float e0 = a0 * FM_TWO_PI, e1 = (a0 + sweep) * FM_TWO_PI, ev = (a0 + sweep * v) * FM_TWO_PI;
        disc(fx + fm_cosf(e0) * rm - 0.5f, fy + fm_sinf(e0) * rm - 0.5f, th * 0.5f + 1.4f, lo <= 0.0f && hi > 0.0f ? fill : ball);
        disc(fx + fm_cosf(e1) * rm - 0.5f, fy + fm_sinf(e1) * rm - 0.5f, th * 0.5f + 1.4f, hi >= 1.0f ? fill : ball);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, th * 0.5f + 1.3f, bg);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, th * 0.5f + 0.6f, fill);
    }
}

static void arc(int32_t cx, int32_t cy, int32_t r, float v, uint16_t track, uint16_t fill, uint16_t bg, int bipolar)
{
    arc_torc(cx, cy, r, 4.4f, v, track, fill, bg, bipolar);   /* (1.8.2: the four knobs, torcs) */
}
/* a mark across a knob's ring at v (0..1 of its sweep), a little past both its edges: where a knob's behaviour changes
 * (Motion's regions, 40 and 70) */
static void arc_mark(int32_t cx, int32_t cy, int32_t r, float v, uint16_t col)
{
    const float a = (0.375f + 0.75f * v) * FM_TWO_PI, c = fm_cosf(a), sn = fm_sinf(a);
    float d;
    for (d = (float)r - 5.2f; d <= (float)r + 1.6f; d += 0.4f)
        px_blend(cx + (int32_t)(c * d + 0.5f), cy + (int32_t)(sn * d + 0.5f), col, 16u);
}

static void caps(char *d, const char *s, int n)  /* s in capitals, at most n - 1 characters */
{
    int i;
    for (i = 0; i < n - 1 && s[i]; i++)
        d[i] = (char)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32
                      : s[i] == '\xe7' || s[i] == '\xf6' || s[i] == '\xfc' || s[i] == '\xfe' ? s[i] - 32   /* ç ö ü ş: Ç Ö Ü Ş */
                      : s[i] == '\xf0' ? '\xd0' : s[i] == '\xfd' ? 'I' : s[i]);                     /* ğ: Ğ; ı: I */
    d[i] = 0;
}

static uint16_t mix(uint16_t a, uint16_t b, int t)   /* t 0..16: a -> b */
{
    int r, g, bl;
    if (t <= 0)
        return a;
    if (t >= 16)
        return b;
    r = ((a >> 11) * (16 - t) + (b >> 11) * t) / 16;
    g = (((a >> 5) & 63) * (16 - t) + ((b >> 5) & 63) * t) / 16;
    bl = ((a & 31) * (16 - t) + (b & 31) * t) / 16;
    return (uint16_t)(r << 11 | g << 5 | bl);
}
static int q16(float x) { return x <= 0.0f ? 0 : x >= 1.0f ? 16 : (int)(x * 16.0f + 0.5f); }

static void tag(int32_t *x, const char *s, uint16_t bg, uint16_t fg)
{
    int32_t w = text_w(&FONT_XS, s) + 10;
    cv_round(*x, 6, w, 16, 6, bg);
    cv_text(*x + 5, 7, &FONT_XS, s, fg);
    *x += w + 4;
}

/* the battery (dxsloop's thresholds on the divider's raw reading): three bars, 591 up, 561, 531; on USB
 * (powering and charging it: there is no charger line) the bars fill one, two, three in turn */
static int batt_bars(void)
{
    int32_t b = plat_battery();
    return b >= 591 ? 3 : b >= 561 ? 2 : b >= 531 ? 1 : 0;
}
static int batt_pct(void)                        /* a rough charge, 521 .. 601 */
{
    int32_t p = (plat_battery() - 521) * 100 / 80;
    return p < 0 ? 0 : p > 100 ? 100 : (int)p;
}
static void draw_battery(int32_t bx)
{
    int lvl = plat_usb_power() ? 1 + (int)((plat_ms() / 600u) % 3u) : batt_bars(), k;
    uint16_t c = !plat_usb_power() && lvl <= 1 ? K_FROST : K_DIM, o = !plat_usb_power() && !lvl ? K_FROST : K_DIM;
    cv_rect(bx, 9, 15, 1, o);                    /* (empty: the outline red) */
    cv_rect(bx, 17, 15, 1, o);
    cv_rect(bx, 9, 1, 9, o);
    cv_rect(bx + 14, 9, 1, 9, o);
    cv_rect(bx + 15, 11, 2, 5, o);
    for (k = 0; k < lvl; k++)
        cv_rect(bx + 2 + k * 4, 11, 3, 5, c);
}

/* the header: the piece in a tag, its root and mode; on the right, the tempo with a slow beat light
 * (a play triangle while resting) and a dot while there is something unsaved. Messages take its place
 * for a moment. */
#ifdef AISLING_FX
static int ped_bigband(int b);
#endif
static void draw_header(void)
{
    char t[24];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.piece | (uint32_t)proj.par[P_ROOT] << 8 | (uint32_t)proj.pool << 12),
                           en_playing | ui.dirty << 4 | (uint32_t)msg << 5 | (uint32_t)en_ext << 6 | (uint32_t)proj.par[P_MODE] << 8),
                      (uint32_t)proj.par[P_TEMPO] | (uint32_t)(ui.view == V_SETUP ? batt_pct() : 0) << 22 | (uint32_t)batt_bars() << 29 | (uint32_t)plat_usb_power() << 31 |
                      (plat_usb_power() ? (plat_ms() / 600u) % 3u << 7 : 0u) | (ui.view == V_SETUP ? plat_cpu_pct() << 8 | plat_cpu_peak() << 15 |
                                                                           (plat_xruns() & 0x1FFu) << 22 : 0u));
#ifdef AISLING_FX
    h = hash(h, (uint32_t)en_pedal | (uint32_t)en_chain << 8);
#endif
#ifdef AISLING_FX
    if (ped_bigband(0))
        return;
#endif
    if (msg)
        h = hash(hash(h, (uint32_t)ui.msg[0][0] << 8 | ui.msg[0][1]), ui.msg_until);
    if (en_playing)
        h = hash(h, (en_bars / 4u) & 1u);
    if (h == ui.sig[0])
        return;
    ui.sig[0] = h;
    cv_begin(240, HDR_H, K_BG);
    if (msg) {
        /* (1.3) in the flash's uncial hand, in capitals, where it has the letters and the room; else as before */
        char u[2][24];
        int i, j, ok = 1;
        for (i = 0; i < 2; i++) {
            caps(u[i], ui.msg[i], sizeof u[i]);
            for (j = 0; u[i][j]; j++)
                ok &= u[i][j] >= 32 && u[i][j] <= 95;
        }
        if (ok && text_w(&FONT_US, u[0]) + 8 + text_w(&FONT_US, u[1]) <= 222) {
            int32_t x = cv_text(10, 4, &FONT_US, u[0], K_TEXT);
            cv_text(x + 8, 4, &FONT_US, u[1], K_ACC);
        } else {
            int32_t x = cv_text(10, 6, &FONT_B, ui.msg[0], K_TEXT);
            cv_text(x + 8, 6, &FONT_B, ui.msg[1], K_ACC);
        }
    } else {
        int32_t x = 232, w;
        if (plat_battery() >= 0 || plat_usb_power()) {   /* the battery, at the right edge */
            draw_battery(219);
            x = 213;
        }
        if (ui.view == V_SETUP && (plat_battery() >= 0 || plat_usb_power())) {   /* Setup: the charge, by the icon */
            char c[8];
            if (plat_usb_power()) {
                c[0] = 'U', c[1] = 'S', c[2] = 'B', c[3] = 0;
            } else {
                uint32_t k;
                itoa_u((uint32_t)batt_pct(), c);
                for (k = 0; c[k]; k++)
                    ;
                c[k++] = '%', c[k] = 0;
            }
            x -= text_w(&FONT_XS, c);
            cv_text(x, 8, &FONT_XS, c, K_TEXT);
            x -= 8;
        }
        if (ui.dirty) {                            /* unsaved */
            cv_round(x - 5, 12, 5, 5, 2, K_DIM);
            x -= 11;
        }
        if (en_ext) {
            t[0] = 'E';
            t[1] = 'X';
            t[2] = 'T';
            t[3] = 0;
        } else {
            itoa_u((uint32_t)proj.par[P_TEMPO], t);
        }
        if (ui.view == V_SETUP) {                 /* Setup: the audio load (now/peak), and any dropouts ("!n") */
            char c[24] = "CPU ";
            uint32_t k;
            itoa_u(plat_cpu_pct(), c + 4);
            for (k = 0; c[k]; k++)
                ;
            c[k++] = '/';
            itoa_u(plat_cpu_peak(), c + k);
            if (plat_xruns()) {
                for (; c[k]; k++)
                    ;
                c[k++] = ' ', c[k++] = '!';
                itoa_u(plat_xruns() > 999u ? 999u : plat_xruns(), c + k);
            }
            x -= text_w(&FONT_XS, c);
            cv_text(x, 8, &FONT_XS, c, K_DIM);   /* (the leftmost on the right: its changing width moves nothing) */
        } else {                                 /* elsewhere: the tempo and the beat light */
#ifdef AISLING_FX                                /* (FX-1: no piece plays, so no tempo and no beat: the stream's rate) */
        if (ped_order(1)) {                      /* (a chain: its pedals in the order they play, each its colour and its
                                                  * key's number, the one shown ringed) */
            int k = 3;
            for (; k >= 0; k--) {
                const int p = ped_order(k);
                const char d[2] = {(char)('0' + p), 0};
                if (!p)
                    continue;
                x -= 15;
                if (p == en_pedal)
                    cv_round(x - 1, 5, 15, 18, 5, K_TEXT);
                if (p != en_pedal && (p == EN_MOTH || p == EN_LION))   /* (the dark ones: an edge) */
                    cv_round(x, 6, 13, 16, 4, K_DIM);
                cv_round(x + 1, 7, 11, 14, 3, ped_rgb(PED_SKIN[p].bot));
                cv_text(x + 7 - text_w(&FONT_XS, d) / 2, 9, &FONT_XS, d, PED_SKIN[p].ink);
                x -= 1;
            }
        }
#else
        x -= text_w(&FONT_S, t);
        cv_text(x, 6, &FONT_S, t, en_playing ? K_TEXT : K_DIM);
        x -= 16;
        if (en_playing) {                         /* a slow beat light */
            int on = ((en_bars / 4u) & 1u) == 0u;
            cv_round(x, 9, 10, 10, 5, on ? K_PAD : K_PAD_T);
        } else {
            int32_t j;                            /* resting: a play triangle */
            for (j = 0; j < 5; j++)
                cv_rect(x + 2 + j, 9 + j, 1, 11 - 2 * j, K_DIM);
        }
#endif
        }
#ifdef AISLING_FX                                /* (FX-1: its own name in the tag; no piece, no key) */
        {
            const char *nm = en_pedal ? PED_NAME[en_pedal] : "AISLING FX-1";
            w = text_w(&FONT_B, nm) + 12;
            cv_round(4, 4, w, 20, 6, en_pedal ? ped_rgb(PED_S.bot) : K_TEXT);   /* (a pedal: its panel's colours) */
            cv_text(10, 6, &FONT_B, nm, en_pedal ? PED_S.ink : K_BG);
        }
#else
        w = text_w(&FONT_B, piece_name(proj.piece)) + 12;   /* the piece, in a coral tag */
        cv_round(4, 4, w, 20, 6, K_TEXT);
        cv_text(10, 6, &FONT_B, piece_name(proj.piece), K_BG);
        if (ui.view != V_SETUP) {                /* (Setup: the room is the CPU's; the root is its first knob) */
            w = cv_text(w + 10, 8, &FONT_XS, EN_NOTE_NAME[proj.par[P_ROOT]], K_TEXT);
            cv_text(w + 3, 8, &FONT_XS, mode_name(), K_DIM);
        }
#endif
    }
    cv_blit(0, 0);
}

/* (BERLIN) the main screen, Cosmic: a slow starfield; the chord a glowing body in the middle; each sequence note a
 * particle orbiting it (the Sequence inner and pink, Sequence 2 outer and cyan), a repeat a smaller one, each with a
 * fading trail. Around it: the section and its bars (top left), the page (top right), and (1.8.2) left of it a harp:
 * the five layers' meters its strings, the two sequences its neck's beads and its pillar's studs, each with its own
 * step; the echo's level under the chord */
#define CX 120
#define CY 57                                    /* (the user, 2026-10-28: down from 48, the chord, its orbits and
                                                  * its ring clear of the top bar, the page's name and the user's name, the
                                                  * meters, ECHO and the lanes: the layout scenario checks it) */
#define SCX 180                                   /* (1.8.2) the chord, its orbits and ring: right of the harp */
#define SCY 68
#define ORB_RX0 28.0f                            /* the orbits: the Sequence's across, Sequence 2's (31, 44 before the
                                                  * ring); their height */
#define ORB_RX1 40.0f
#define ORB_RY 0.58f
#define RING_RX 46.0f                            /* the chord's ring (its progress), outside them */
#define RING_RY 26.0f
/* the echo's output, as measured: its peak each frame, the last few frames (a repeat's level is the peak around
 * when it's due) */
#define EPK_N 16
static struct {
    uint32_t t;
    float pk;
} epk[EPK_N];
static uint8_t epk_w;
static int scr_layer(int v)                      /* a layer's own page (and the Noise page): the screen that layer's */
{
    return v == V_CHORD || v == V_TEXTURE || v == V_BASS || v == V_DRUMS || atm_view(v) || (v >= V_CSND && v <= V_DSND) || v == V_CFM || v == V_BFM || v == V_LSTYLE || v == V_SMOVE || v == V_S2MOVE
         ? oct_layer(v) : -1;                    /* (1.3.0: the sound pages too, live, not the envelope) */
}

static const char *chord_now(char *nm)          /* the chord's name, as the screen shows it ("Em7") */
{
    int pcs[EN_NPAD + 1], k;
    if (en_chord_slot >= 0 && proj.par[P_CQ0 + en_chord_slot])   /* a slot's: its own name */
        return slot_label(en_chord_slot, nm);
    pcs[0] = en_chord_root;
    for (k = 0; k < EN_NPAD; k++)
        pcs[k + 1] = en_chord[k] % 12;
    return en_chord_name(pcs, EN_NPAD + 1, nm);
}

/* the echo's level this frame (its peak since the last): the ECHO meter */
static void echo_take(uint32_t now)
{
    epk[epk_w].t = now;
    epk[epk_w].pk = en_echo_pk;
    en_echo_pk = 0.0f;
    epk_w = (uint8_t)((epk_w + 1u) % EPK_N);
}

static void line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c);

/* (BERLIN) the stars: a sparse field, dim, drifting left a pixel every few frames while it plays */
#define STAR_N 36
static uint8_t star_x[STAR_N], star_y[STAR_N], star_b[STAR_N];
static uint8_t star_init, star_t;
static void draw_stars(void)
{
    int i;
    if (!star_init) {                            /* (the same sky every start) */
        uint32_t r = 0x2545F491u;
        for (i = 0; i < STAR_N; i++) {
            r = r * 1664525u + 1013904223u, star_x[i] = (uint8_t)(r >> 24);
            r = r * 1664525u + 1013904223u, star_y[i] = (uint8_t)((r >> 24) % 92u);
            r = r * 1664525u + 1013904223u, star_b[i] = (uint8_t)(2u + (r >> 24) % 5u);
        }
        star_init = 1;
    }
    if (en_playing && ++star_t >= 4u) {
        star_t = 0;
        for (i = 0; i < STAR_N; i++)
            star_x[i]--;                         /* (past the left edge: back in at the right, 16 px later) */
    }
    for (i = 0; i < STAR_N; i++)
        if (star_x[i] < 240)
            cv_rect(star_x[i], star_y[i], 1, 1, mix(K_BG, K_DIM, star_b[i]));
}

/* (BERLIN) the orbits: each note a particle round the chord, fading; its trail the last few places it was */
#define ORB_N 24
static struct {
    float a, life;
    uint8_t on, layer, rep;
} orb[ORB_N];
static uint32_t orb_hits[2], orb_reps[2];
static void orb_add(int layer, int rep)
{
    int i, k = 0;
    for (i = 0; i < ORB_N; i++) {
        if (!orb[i].on) {
            k = i;
            break;
        }
        if (orb[i].life < orb[k].life)
            k = i;
    }
    orb[k].on = 1;
    orb[k].layer = (uint8_t)layer;
    orb[k].rep = (uint8_t)rep;
    orb[k].life = rep ? 0.55f : 1.0f;
    orb[k].a = 0.39f * (float)(orb_hits[layer] + orb_reps[layer]) + (layer ? 3.0f : 0.0f);
}
static void orbits_take(void)                    /* the sequences' new notes and repeats, a particle each (3 at most) */
{
    int l, k;
    for (l = 0; l < 2; l++) {
        const uint32_t h = en_seq_hits[l], r = en_seq_reps[l];
        const int muted = (ui.mutes & LAYER_MUTE[l ? 3 : 1]) == LAYER_MUTE[l ? 3 : 1];
        for (k = 0; orb_hits[l] != h; k++)
            if (orb_hits[l]++, k < 3 && !muted)
                orb_add(l, 0);
        for (k = 0; orb_reps[l] != r; k++)
            if (orb_reps[l]++, k < 2 && !muted)
                orb_add(l, 1);
    }
}
static int draw_orbits(void)                     /* 1: one still moves */
{
    int i, k, any = 0;
    for (i = 0; i < ORB_N; i++) {
        const float rx = orb[i].layer ? ORB_RX1 : ORB_RX0, ry = rx * ORB_RY;
        const uint16_t c = en_frozen ? K_FROST : orb[i].layer ? K_PULSE : K_BELL;
        if (!orb[i].on)
            continue;
        for (k = 3; k >= 0; k--) {               /* the trail first, the particle on top */
            const float a = orb[i].a - 0.09f * (float)k, f = orb[i].life * (1.0f - 0.22f * (float)k);
            const int32_t x = SCX + (int32_t)(rx * fm_cosf(a)), y = SCY + (int32_t)(ry * fm_sinf(a)),
                          d = orb[i].rep || k ? 2 : 3;
            if (f > 0.03f)
                cv_round(x - d / 2, y - d / 2, d, d, 1, mix(K_BG, c, (int)(f * 16.0f)));
        }
        orb[i].a += orb[i].layer ? 0.045f : 0.06f;
        orb[i].life -= 0.016f;
        if (orb[i].life <= 0.0f)
            orb[i].on = 0;
        any = 1;
    }
    return any;
}

/* (the user, 2026-10-28) the chord's progress: a ring of dots round it, in the orbits' style (their size, a glow on its
 * head), growing clockwise from 12 o'clock as the chord goes on (Drift's bars and the bar's sixteenths), full as it
 * changes, then from 12 again; it doesn't spin. Brighter in the chord's last bar (to play into the change); as it was
 * while held (REC: in the hold's red); none at Drift Hold */
#define RING_N 32
static int ring_dots(int *last)                  /* the dots lit, 0..RING_N (-1: no ring); *last: the chord's last bar */
{
    static int keep = -1, keep_last;
    const int db = en_drift_bars(proj.par[P_DRIFT]);
    int k;
    float p;
    *last = 0;
    if (!db)
        return -1;
    if (en_frozen && keep >= 0) {                /* (held: the engine counts on, the ring stays) */
        *last = keep_last;
        return keep;
    }
    k = (int)(en_drift * (float)db + 0.5f);      /* (the bars of this chord gone, the one playing not) */
    p = ((float)k + (float)(en_drum_pos[0] + 1u) * (1.0f / 16.0f)) / (float)db;
    keep = (int)(fm_clampf(p, 0.0f, 1.0f) * (float)RING_N);
    keep_last = *last = k >= db - 1;
    return keep;
}
static void draw_ring(void)
{
    static int8_t rx[RING_N], ry[RING_N];
    static uint8_t init;
    const uint16_t c = en_frozen ? K_FROST : K_PAD;
    int last, n = ring_dots(&last), k;
    if (!init) {                                 /* (the places once: from 12 o'clock, clockwise) */
        for (k = 0; k < RING_N; k++) {
            const float a = (float)k * (FM_TWO_PI / (float)RING_N) - 0.25f * FM_TWO_PI,
                        x = RING_RX * fm_cosf(a), y = RING_RY * fm_sinf(a);
            rx[k] = (int8_t)(int)(x + (x < 0.0f ? -0.5f : 0.5f));
            ry[k] = (int8_t)(int)(y + (y < 0.0f ? -0.5f : 0.5f));
        }
        init = 1;
    }
    for (k = 0; k < n; k++) {                    /* (each an orbit's particle, 3 px; the head brightest, the three
                                                  * before it a glow) */
        const int back = n - 1 - k, f = back > 3 ? (last ? 12 : 7) : 16 - 2 * back;
        cv_round(SCX + rx[k] - 1, SCY + ry[k] - 1, 3, 3, 1, last && !back ? mix(c, K_TEXT, 8) : mix(K_BG, c, f));
    }
}

static void line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)   /* Bresenham */
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sx = x0 < x1 ? 1 : -1,
            sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
        int32_t e2 = 2 * e;                      /* (taken before either step: else a short slope can overshoot) */
        cv_pset(x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        if (e2 >= dy) {
            e += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            e += dx;
            y0 += sy;
        }
    }
}

/* (1.8.2, the user 2026-12-06) the five layers as a harp on its side, under the chord (1.8 and before: five columns on
 * the left): its soundbox upright on the left, its pillar along the bottom, its neck the curve between them; each
 * layer a string from the soundbox to the neck (the Drone's the shortest, the Atmosphere's the longest), its name
 * before it, lit as far as its activity at its level; on it a tick, its filter (from its middle, right: brighter).
 * A string just sounded trembles. The two sequences are on the harp too (the lanes that were under the chord): the
 * Sequence the sixteen beads along the neck's back, Sequence 2 the sixteen studs in the pillar, each with its own step */
#define HARP_X 6                                 /* the harp: its corner in the main canvas, its size */
#define HARP_Y 32
#define HARP_W 86
#define HARP_H 110
#define STR_X0 22                                /* its strings, from the harp's corner: the longest (the Atmosphere's)
                                                  * here, one every 10.5 right of it, shorter */
#define BEAD_N 16
/* (worked out once: no sines a frame) the neck's top at each x, the pillar's left at each y, the beads, the studs */
static uint8_t hp_ok, neck_y[HARP_W], pil_x[HARP_H], bead_x[BEAD_N], bead_y[BEAD_N], stud_x[BEAD_N], stud_y[BEAD_N], str_b[5];
static int32_t sb_x(int32_t y) { return 72 - (y - 22) * 23 / 40; }   /* the soundboard (the box's face), at this height */
static int32_t sb_w(int32_t y) { return 10 + (y - 22) * 6 / 80; }    /* the box's width there */
static const uint8_t STR_SLOT[5] = {3, 1, 4, 2, 0};   /* (the user's order, from the pillar: Atmosphere, Sequence, Sequence 2,
                                                      * Drone, Lead) layer i's place */
static int32_t str_x(int i) { return hp_ok == 4 ? 15 + STR_SLOT[i] * 14 : STR_X0 + STR_SLOT[i] * 21 / 2; }    /* string i (0 the Drone's .. 4 the Atmosphere's) */
static int32_t str_y1(int i) { return str_b[i]; }                   /* where it meets the soundboard (or, the longest, the foot) */
static void harp_init(void)
{
    int i;
    hp_ok = 1;                                   /* (first: str_x reads it) */
    for (i = 0; i < HARP_W; i++) {               /* the neck: down from the pillar's head, up again to the shoulder */
        const float v = fm_clampf(((float)i - 8.0f) / 66.0f, 0.0f, 1.0f);
        neck_y[i] = (uint8_t)(8.0f + 5.0f * fm_sinf(4.712389f * v) + 3.0f * v + 0.5f);
    }
    for (i = 0; i < HARP_H; i++) {               /* the pillar: bowed out, in to the box's foot */
        const float u = fm_clampf(((float)i - 8.0f) / 94.0f, 0.0f, 1.0f);
        pil_x[i] = (uint8_t)(6.0f + 12.0f * u * u - 4.0f * fm_sinf(3.1415927f * u) + 0.5f);
    }
    for (i = 0; i < BEAD_N; i++) {
        bead_x[i] = (uint8_t)(21 + i * 52 / 15);                   /* (clear of the pillar's head, to the shoulder) */
        bead_y[i] = (uint8_t)(neck_y[bead_x[i]] - 4);
        stud_y[i] = (uint8_t)(20 + i * 5);
        stud_x[i] = (uint8_t)(pil_x[stud_y[i]] + 4);
    }
    for (i = 0; i < 5; i++) {
        const int y = 22 + (72 - str_x(i)) * 40 / 23;
        str_b[i] = (uint8_t)(y < 101 ? y : 101);   /* (the longest: to the foot, across the pillar's turn) */
    }
}
/* the harp's wood, dx across and dy down the canvas from the main screen's place (the launch screen draws it too), lit
 * a of 16: a pillar (left), the neck over the strings, the soundbox leaning back (right), on a foot */
static void harp_wood(int32_t dx, int32_t dy, int a)
{
    const uint16_t w0 = mix(K_BG, K_ACC, 10), wood = mix(K_BG, w0, a), hi = mix(K_BG, mix(w0, K_TEXT, 5), a),
                   edge = mix(K_BG, mix(K_BG, K_ACC, 5), a), gilt = mix(K_BG, mix(w0, K_TEXT, 10), a);
    const int32_t ox = HARP_X + dx, oy = HARP_Y + dy;
    int32_t x, y;
    if (hp_ok != 1)
        harp_init();
    cv_round(ox + 4, oy + 104, 68, 6, 2, wood);                      /* the foot, its step */
    cv_rect(ox + 6, oy + 104, 64, 1, hi);
    cv_rect(ox + 10, oy + 101, 56, 3, wood);
    cv_rect(ox + 6, oy + 109, 64, 1, edge);
    for (y = 22; y < 102; y++) {                                     /* the soundbox: its face lit, its back in shade */
        const int32_t bx = sb_x(y), bw = sb_w(y);
        cv_rect(ox + bx, oy + y, bw, 1, wood);
        cv_rect(ox + bx, oy + y, 2, 1, hi);
        cv_rect(ox + bx + bw - 2, oy + y, 2, 1, edge);
    }
    for (y = 8; y < 102; y++) {                                      /* the pillar */
        cv_rect(ox + pil_x[y], oy + y, 8, 1, wood);
        cv_rect(ox + pil_x[y], oy + y, 1, 1, hi);
        cv_rect(ox + pil_x[y] + 6, oy + y, 2, 1, edge);
    }
    for (x = 8; x < 78; x++) {                                       /* the neck */
        cv_rect(ox + x, oy + neck_y[x], 1, 6, wood);
        cv_rect(ox + x, oy + neck_y[x], 1, 1, hi);
        cv_rect(ox + x, oy + neck_y[x] + 5, 1, 1, edge);
    }
    cv_round(ox + 71, oy + 4, 13, 22, 5, wood);                      /* the shoulder, where the neck turns down */
    cv_rect(ox + 74, oy + 4, 7, 1, hi);
    cv_round(ox + 81, oy + 9, 3, 14, 1, edge);
    cv_round(ox + 3, oy + 1, 16, 16, 3, wood);                       /* the pillar's head: a block, a knot cut in it */
    cv_rect(ox + 5, oy + 1, 12, 1, hi);
    cv_round(ox + 6, oy + 4, 10, 10, 2, edge);
    cv_rect(ox + 10, oy + 6, 2, 6, gilt), cv_rect(ox + 8, oy + 8, 6, 2, gilt);
    cv_rect(ox + 8, oy + 6, 1, 1, gilt), cv_rect(ox + 13, oy + 6, 1, 1, gilt);
    cv_rect(ox + 8, oy + 11, 1, 1, gilt), cv_rect(ox + 13, oy + 11, 1, 1, gilt);
    for (y = 30; y < 98; y += 7) {                                   /* inlay down the box: a diamond, a dot */
        const int32_t cx = ox + sb_x(y) + sb_w(y) / 2;
        if ((y - 30) % 14 == 0)
            cv_rect(cx, oy + y - 1, 2, 4, gilt), cv_rect(cx - 1, oy + y, 4, 2, gilt);
        else
            cv_rect(cx, oy + y, 2, 2, edge);
    }
    for (y = 0; y < 3; y++)                                          /* (and three across the foot) */
        cv_rect(ox + 23 + y * 14, oy + 106, 2, 2, gilt);
}
/* (1.11) a piece whose drum is the Darbuka: the five layers on a kanun stood on end in the harp's place, its slanted
 * peg board at the top (the Sequence's sixteen beads along it), the strings down to the bridge on its skin, Sequence 2's
 * sixteen studs along its foot. The harp's tables, filled for it (hp_ok 3) */
static int32_t kn_top(int32_t x) { return 6 + ((x < 10 ? 10 : x > 78 ? 78 : x) - 10) * 30 / 68; }   /* the box's top edge at x */
static void kanun_init(void)
{
    int i;
    for (i = 0; i < HARP_W; i++)
        neck_y[i] = (uint8_t)kn_top(i);          /* (the strings from under the peg board) */
    for (i = 0; i < BEAD_N; i++) {
        bead_x[i] = stud_x[i] = (uint8_t)(14 + i * 4);
        bead_y[i] = (uint8_t)(kn_top(bead_x[i]) - 3);
        stud_y[i] = 101;
    }
    for (i = 0; i < 5; i++)
        str_b[i] = 86;                           /* (to the bridge) */
    hp_ok = 3;
}
static void kanun_wood(int32_t dx, int32_t dy, int a)
{
    const uint16_t w0 = mix(K_BG, K_ACC, 10), wood = mix(K_BG, w0, a), hi = mix(K_BG, mix(w0, K_TEXT, 5), a),
                   edge = mix(K_BG, mix(K_BG, K_ACC, 5), a), gilt = mix(K_BG, mix(w0, K_TEXT, 10), a),
                   face = mix(K_BG, mix(K_BG, K_ACC, 2), a), skin = mix(K_BG, mix(K_BG, K_TEXT, 3), a);
    const int32_t ox = HARP_X + dx, oy = HARP_Y + dy;
    int32_t x, k;
    if (hp_ok != 3)
        kanun_init();
    for (x = 10; x < 78; x++) {                                      /* the box: its face, under a peg board along the top */
        const int32_t t = kn_top(x);
        cv_rect(ox + x, oy + t + 6, 1, 78 - t - 6, face);
        cv_rect(ox + x, oy + t, 1, 6, wood);
        cv_rect(ox + x, oy + t, 1, 1, hi);
        cv_rect(ox + x, oy + t + 5, 1, 1, edge);
        if (!(x & 3) && x > 11 && x < 77)                            /* the mandals, little levers under it */
            cv_rect(ox + x, oy + t + 7, 1, 2, gilt);
    }
    cv_rect(ox + 10, oy + 6, 3, 92, wood), cv_rect(ox + 10, oy + 6, 1, 92, hi);      /* its two sides */
    cv_rect(ox + 75, oy + 36, 3, 62, wood), cv_rect(ox + 77, oy + 36, 1, 62, edge);
    cv_rect(ox + 13, oy + 78, 62, 20, skin);                         /* the skin, the bridge standing on it */
    cv_rect(ox + 13, oy + 78, 62, 1, edge);
    cv_rect(ox + 16, oy + 86, 56, 2, wood), cv_rect(ox + 16, oy + 86, 56, 1, hi);
    for (k = 0; k < 5; k++)
        cv_rect(ox + 19 + k * 12, oy + 88, 2, 3, wood);
    for (k = 0; k < 2; k++) {                                        /* two rosettes, clear of the strings */
        const int32_t cx = ox + (k ? 70 : 17), cy = oy + (k ? 56 : 34);
        cv_round(cx - 3, cy - 3, 7, 7, 3, gilt);
        cv_round(cx - 1, cy - 1, 3, 3, 1, face);
    }
    cv_round(ox + 8, oy + 98, 72, 7, 2, wood);                       /* the foot */
    cv_rect(ox + 10, oy + 98, 68, 1, hi);
    cv_rect(ox + 10, oy + 104, 68, 1, edge);
}
/* (1.11) a piece whose drum is the Dhol: the five layers on a dhol as a player carries it, on its side, its strap over
 * it and its two sticks under it (the bent one for the bass skin, the cane for the treble). The five ropes laced from
 * one skin to the other are the strings, across the barrel, lit from the bass skin (left) along as far as the layer's
 * activity. The Sequence's sixteen beads along the strap, Sequence 2's studs along the barrel's foot. The harp's tables,
 * filled for it (hp_ok 2) */
#define DH_X0 17                                 /* the ropes: from the bass skin's hoop to the treble's */
#define DH_X1 69
static int32_t dh_rope_y(int i) { return 34 + (4 - STR_SLOT[i]) * 10; }   /* (top to bottom as the names are) */
static int32_t dh_strap_y(int32_t x) { return 23 - (int32_t)(17.0f * fm_sinf(3.1415927f * (float)(x - 10) / 66.0f) + 0.5f); }
static int32_t dh_bulge(int32_t x) { return (int32_t)(5.0f * fm_sinf(3.1415927f * (float)(x - 12) / 62.0f) + 0.5f); }
static void dhol_init(void)
{
    int i;
    for (i = 0; i < HARP_W; i++)
        neck_y[i] = 2;                           /* (a note rising from a rope: gone above the strap) */
    for (i = 0; i < BEAD_N; i++) {
        bead_x[i] = (uint8_t)(15 + i * 56 / 15);
        bead_y[i] = (uint8_t)(dh_strap_y(bead_x[i]) + 1);
        stud_x[i] = bead_x[i];
        stud_y[i] = (uint8_t)(80 + dh_bulge(stud_x[i]));
    }
    hp_ok = 2;
}
static void dhol_wood(int32_t dx, int32_t dy, int a)
{
    const uint16_t w0 = mix(K_BG, K_ACC, 10), wood = mix(K_BG, w0, a), hi = mix(K_BG, mix(w0, K_TEXT, 5), a),
                   edge = mix(K_BG, mix(K_BG, K_ACC, 5), a), gilt = mix(K_BG, mix(w0, K_TEXT, 10), a),
                   stave = mix(K_BG, mix(K_BG, K_ACC, 3), a);
    const int32_t ox = HARP_X + dx, oy = HARP_Y + dy;
    int32_t x, t;
    if (hp_ok != 2)
        dhol_init();
    for (x = 10; x < 77; x++) {                                      /* the strap, over the shoulder */
        const int32_t y = dh_strap_y(x);
        cv_rect(ox + x, oy + y, 1, 3, wood);
        cv_rect(ox + x, oy + y + 2, 1, 1, edge);
    }
    for (x = 12; x < 74; x++) {                                      /* the barrel, bellied, its staves in shade */
        const int32_t b = dh_bulge(x), top = 29 - b, bot = 83 + b;
        cv_rect(ox + x, oy + top, 1, bot - top, stave);
        cv_rect(ox + x, oy + top, 1, 2, wood);
        cv_rect(ox + x, oy + top, 1, 1, hi);
        cv_rect(ox + x, oy + bot - 4, 1, 4, wood);
        cv_rect(ox + x, oy + bot - 1, 1, 1, edge);
    }
    for (t = 0; t < 2; t++) {                                        /* the two skins' hoops, a skin's lip past each */
        const int32_t hx = ox + (t ? 70 : 7);
        cv_round(hx, oy + 25, 9, 60, 3, wood);
        cv_rect(hx + 1, oy + 28, 1, 54, hi);
        cv_rect(hx + 7, oy + 28, 1, 54, edge);
        cv_rect(t ? hx + 9 : hx - 2, oy + 29, 2, 52, gilt);
    }
    cv_rect(ox + 76, oy + 86, 1, 6, gilt);                           /* a tassel from the treble hoop */
    cv_round(ox + 74, oy + 92, 5, 6, 2, wood);
    for (t = 0; t < 32; t++) {                                       /* the bass stick (dagga): bent, thick */
        const int32_t sx = 10 + t, sy = 106 - t / 3 - (t > 25 ? (t - 25) * 2 : 0);
        cv_rect(ox + sx, oy + sy, 1, 3, wood);
        cv_rect(ox + sx, oy + sy, 1, 1, hi);
    }
    for (t = 0; t < 36; t++)                                         /* the treble stick (tilli): a thin cane */
        cv_rect(ox + 46 + t, oy + 107 - t / 3, 1, 2, gilt);
}
/* (1.13) a piece whose drum is the congas' tumbao: the five layers on a xylophone seen from above, the harp's order: five
 * wooden bars, the longest left, across two cords in a frame that narrows to the right, its two mallets under it. A
 * layer's bar is lit from its foot as far as its activity; struck, it jumps. The Sequence's sixteen beads along the
 * frame's top, Sequence 2's studs along its foot. The harp's tables, filled for it (hp_ok 4) */
#define XY_BW 11                                 /* a bar's width */
static int32_t xy_top(int32_t x) { return 5 + (x - 4) * 20 / 78; }   /* the frame's top edge at x; its foot's */
static int32_t xy_foot(int32_t x) { return 94 - (x - 4) * 20 / 78; }
static void xylo_init(void)
{
    int i;
    hp_ok = 4;
    for (i = 0; i < HARP_W; i++)
        neck_y[i] = (uint8_t)xy_top(i < 4 ? 4 : i);
    for (i = 0; i < BEAD_N; i++) {
        bead_x[i] = stud_x[i] = (uint8_t)(9 + i * 68 / 15);
        bead_y[i] = (uint8_t)(xy_top(bead_x[i]) + 2);
        stud_y[i] = (uint8_t)(xy_foot(stud_x[i]) + 2);
    }
    for (i = 0; i < 5; i++)
        str_b[i] = (uint8_t)(xy_foot(str_x(i)) - 4);
}
static void xylo_wood(int32_t dx, int32_t dy, int a)
{
    const uint16_t w0 = mix(K_BG, K_ACC, 10), wood = mix(K_BG, w0, a), hi = mix(K_BG, mix(w0, K_TEXT, 5), a),
                   edge = mix(K_BG, mix(K_BG, K_ACC, 5), a), gilt = mix(K_BG, mix(w0, K_TEXT, 10), a);
    const int32_t ox = HARP_X + dx, oy = HARP_Y + dy;
    int32_t x, t;
    if (hp_ok != 4)
        xylo_init();
    for (x = 4; x < 83; x++) {                                       /* the frame's two long sides, a cord inside each */
        const int32_t p = xy_top(x), q = xy_foot(x), n = (q - p) / 4;
        cv_rect(ox + x, oy + p, 1, 5, wood), cv_rect(ox + x, oy + p, 1, 1, hi);
        cv_rect(ox + x, oy + q, 1, 5, wood), cv_rect(ox + x, oy + q + 4, 1, 1, edge);
        cv_rect(ox + x, oy + p + n, 1, 2, edge), cv_rect(ox + x, oy + q - n + 3, 1, 2, edge);
    }
    cv_rect(ox + 4, oy + 5, 4, 94, wood), cv_rect(ox + 4, oy + 5, 1, 94, hi);        /* its two ends */
    cv_rect(ox + 79, oy + 25, 4, 54, wood), cv_rect(ox + 82, oy + 25, 1, 54, edge);
    for (t = 0; t < 40; t++) {                                       /* the mallets: a cane each, a round head */
        cv_rect(ox + 28 + t, oy + 110 - t * 2 / 5, 1, 2, gilt);
        if (t < 34)
            cv_rect(ox + 44 + t, oy + 111 - t / 5, 1, 2, gilt);
    }
    cv_round(ox + 66, oy + 89, 8, 8, 4, wood), cv_rect(ox + 68, oy + 90, 3, 1, hi);
    cv_round(ox + 76, oy + 100, 8, 8, 4, wood), cv_rect(ox + 78, oy + 101, 3, 1, hi);
}
/* a layer's bar: dark its length, lit from its foot h long, moved by j (struck); its two ends and the cord's two holes */
static void xylo_bar(int i, int32_t h, int32_t j, uint16_t dark, uint16_t lit, uint16_t pin)
{
    const int32_t x = HARP_X + str_x(i) - XY_BW / 2, y0 = HARP_Y + neck_y[str_x(i)] + 8 + j, len = str_b[i] - neck_y[str_x(i)] - 8,
                  n = (xy_foot(str_x(i)) - xy_top(str_x(i))) / 4 - 7;
    cv_round(x, y0, XY_BW, len, 2, dark);
    if (h > 2)
        cv_round(x, y0 + len - h, XY_BW, h, 2, lit);
    cv_rect(x + 2, y0, XY_BW - 4, 1, pin);
    cv_rect(x + XY_BW / 2 - 1, y0 + n, 2, 2, K_BG), cv_rect(x + XY_BW / 2 - 1, y0 + len - n - 2, 2, 2, K_BG);
}
/* a string of it, still: dark its length, lit from the soundboard up as far as f (0..1), a pin at each end */
static void harp_string(int32_t dx, int32_t dy, int i, float f, uint16_t dark, uint16_t lit, uint16_t pin)
{
    const int32_t x = HARP_X + dx + str_x(i), y0 = HARP_Y + dy + neck_y[str_x(i)] + 6, y1 = HARP_Y + dy + str_y1(i),
                  h = (int32_t)(f * (float)(y1 - y0) + 0.5f);
    cv_rect(x - 1, y0, 3, y1 - y0, dark);
    if (h > 0)
        cv_rect(x - 1, y1 - h, 3, h, lit);
    cv_rect(x - 1, y0 - 2, 3, 2, pin);
    cv_rect(x - 1, y1, 3, 2, pin);
}

static int draw_meters(void)                     /* 1: a string trembles (draw again) */
{
    const uint16_t C[5] = {K_PAD, K_BELL, K_BASS, K_PULSE, K_NOISE},
                          T[5] = {K_PAD_T, K_BELL_T, K_BASS_T, K_PULSE_T, K_PANEL};
    static const char *const NAME[5] = {"DRONE", "SEQ", "LEAD", "SEQ 2", "ATMOS"};
    static float prev[5], amp[5];
    static struct { float x, y; uint8_t life, lay; } nt[6];   /* (1.8.2) the notes a plucked string lets go */
    static uint32_t nseed = 2463534242u;
    static uint8_t ph, nw;
    const uint16_t pin = mix(mix(K_BG, K_ACC, 10), K_TEXT, 10);
    const int lay = oct_layer(ui.view);
    int i, l, shaking = 0;
    if (en_voice_piece(3) >= EN_S2_DHOL && en_voice_piece(3) < EN_S2_TAIKO)           /* (1.11) the Dhol's pieces: a dhol, its ropes the strings (the piece's
                                                  * own drum: at SESH a seat's sounds don't change the picture) */
        dhol_wood(0, 0, 16);
    else if (en_voice_piece(3) >= EN_S2_DARB && en_voice_piece(3) < EN_S2_DHOL)      /* (1.11) the Darbuka's pieces: a kanun, its strings the harp's */
        kanun_wood(0, 0, 16);
    else if (en_voice_piece(3) == EN_S2_TUMB)    /* (1.13) the tumbao's: a xylophone, its bars the strings */
        xylo_wood(0, 0, 16);
    else
        harp_wood(0, 0, 16);
    ph++;
    for (i = 0; hp_ok == 2 && i < 5; i++) {      /* (1.11) the dhol's ropes, across */
        const int32_t y = HARP_Y + dh_rope_y(i), x0 = HARP_X + DH_X0, len = DH_X1 - DH_X0;
        const float act = fm_clampf(en_layer_act[i], 0.0f, 1.0f);
        const int32_t w = (int32_t)(act * (float)len + 0.5f);
        if (amp[i] < 0.5f && (act - prev[i] > 0.05f || (i == 1 && en_loop_glow[0] > 0.7f) || (i == 3 && en_loop_glow[1] > 0.7f)))
        {
            amp[i] = 1.0f;
            nseed = nseed * 1664525u + 1013904223u;
            nt[nw].x = (float)(x0 + len / 3 + (int)(nseed >> 24) % 9), nt[nw].y = (float)(y - 9);
            nt[nw].life = 18, nt[nw].lay = (uint8_t)i;
            nw = (uint8_t)((nw + 1u) % 6u);
        }
        prev[i] = act;
        cv_text(HARP_X + 88, HARP_Y + 20 + (4 - STR_SLOT[i]) * 16, &FONT_XS, NAME[i], mix(K_BG, C[i], 11));
        if (amp[i] > 0.0f) {                     /* trembling: a bow up, then down, dying away */
            int32_t x;
            for (x = 0; x < len; x += 4) {
                const float u = ((float)x + 2.0f) / (float)len, sw = amp[i] * 4.0f * u * (1.0f - u) * ((ph & 1u) ? 1.0f : -1.0f);
                const int32_t n = len - x < 4 ? len - x : 4;
                cv_rect(x0 + x, y - 1 + (int32_t)(sw + (sw < 0.0f ? -0.5f : 0.5f)), n, 3, x < w ? C[i] : mix(T[i], C[i], 4));
            }
            amp[i] = amp[i] * 0.8f < 0.2f ? 0.0f : amp[i] * 0.8f;
            shaking = 1;
        } else {
            cv_rect(x0, y - 1, len, 3, mix(T[i], C[i], 4));
            if (w > 0)
                cv_rect(x0, y - 1, w, 3, C[i]);
        }
        cv_rect(x0 - 2, y - 1, 2, 3, pin), cv_rect(x0 + len, y - 1, 2, 3, pin);
        {                                        /* its filter: a tick across it, right of its middle the brighter */
            const int32_t o = (int32_t)(fm_clampf(en_fo[i], -4.5f, 4.5f) * (float)len / 10.0f);
            cv_rect(x0 + len / 2 + o, y - 3, 1, 7, K_TEXT);
        }
    }
    for (i = 0; hp_ok != 2 && i < 5; i++) {
        const int32_t x = HARP_X + str_x(i), y0 = HARP_Y + neck_y[str_x(i)] + 6, y1 = HARP_Y + str_y1(i), len = y1 - y0;
        const float act = fm_clampf(en_layer_act[i], 0.0f, 1.0f);
        const int32_t h = (int32_t)(act * (float)len + 0.5f);
        if (amp[i] < 0.5f && (act - prev[i] > 0.05f || (i == 1 && en_loop_glow[0] > 0.7f) || (i == 3 && en_loop_glow[1] > 0.7f)))
        {
            amp[i] = 1.0f;                       /* (it just sounded: plucked; not again till that has half died) */
            nseed = nseed * 1664525u + 1013904223u;   /* a note of its colour, beside it, rising */
            nt[nw].x = (float)(x - 8 + (int)(nseed >> 24) % 3), nt[nw].y = (float)(y0 + len * 2 / 3 - 4 + (int)(nseed >> 16 & 7u));
            nt[nw].life = 18, nt[nw].lay = (uint8_t)i;
            nw = (uint8_t)((nw + 1u) % 6u);
        }
        prev[i] = act;
        cv_text(hp_ok != 1 ? HARP_X + 88 : HARP_X + sb_x(32 + (4 - STR_SLOT[i]) * 16) + sb_w(32 + (4 - STR_SLOT[i]) * 16) + 11, HARP_Y + 20 + (4 - STR_SLOT[i]) * 16, &FONT_XS, NAME[i], mix(K_BG, C[i], 11));   /* (its name: down the box's back, a step each) */
        if (hp_ok == 4) {                        /* (1.13) a bar: struck, it jumps, a little less each time */
            const int32_t xl = str_b[i] - neck_y[str_x(i)] - 8;
            xylo_bar(i, (int32_t)(act * (float)xl + 0.5f), amp[i] > 0.0f ? ((ph & 1u) ? -1 : 1) * (amp[i] > 0.6f ? 2 : 1) : 0,
                     mix(T[i], C[i], 4), amp[i] > 0.6f ? mix(C[i], K_TEXT, 5) : C[i], pin);
        } else
            harp_string(0, 0, i, amp[i] > 0.0f ? 0.0f : act, amp[i] > 0.0f ? K_BG : mix(T[i], C[i], 4), C[i], pin);
        if (amp[i] > 0.0f) {                     /* trembling: a bow one way, then the other, dying away */
            int32_t y;
            for (y = 0; hp_ok != 4 && y < len; y += 4) {       /* (in fours: a quarter of the drawing) */
                const float u = ((float)y + 2.0f) / (float)len, sw = amp[i] * 6.8f * u * (1.0f - u) * ((ph & 1u) ? 1.0f : -1.0f);
                const int32_t n = len - y < 4 ? len - y : 4, xx = x - 1 + (int32_t)(sw + (sw < 0.0f ? -0.5f : 0.5f));
                cv_rect(xx, y0 + y, 3, n, len - y - n < h ? C[i] : mix(T[i], C[i], 4));
            }
            amp[i] = amp[i] * 0.8f < 0.2f ? 0.0f : amp[i] * 0.8f;
            shaking = 1;
        }
        {                                        /* its filter: a tick across it, up from its middle the brighter */
            const int32_t o = (int32_t)(fm_clampf(en_fo[i], -4.5f, 4.5f) * (float)len / 10.0f);
            cv_rect(x - 3 - (hp_ok == 4), y0 + len / 2 - o, hp_ok == 4 ? 9 : 7, 1, K_TEXT);
        }
    }
    for (i = 0; i < 6; i++)                      /* the notes: up, swaying, fading (a quaver: head, stem, flag) */
        if (nt[i].life) {
            const uint16_t c = mix(K_BG, C[nt[i].lay], nt[i].life > 8 ? 16 : nt[i].life * 2);
            const int32_t x = (int32_t)(nt[i].x + ((nt[i].life >> 2 & 1u) ? 0.5f : -0.5f)), y = (int32_t)nt[i].y;
            cv_round(x, y + 5, 4, 3, 1, c);
            cv_rect(x + 3, y, 1, 6, c);
            cv_rect(x + 4, y + 1, 2, 1, c), cv_rect(x + 5, y + 2, 1, 2, c);
            nt[i].y -= 1.6f;
            nt[i].life--;
            if (nt[i].y < (float)(HARP_Y + neck_y[(int)nt[i].x - HARP_X] + 7))   /* (under the neck: gone) */
                nt[i].life = 0;
            shaking = 1;
        }
    for (l = 0; l < 2; l++) {                    /* the sequences: the neck's beads, the pillar's studs */
        const uint32_t p = lane_steps(l);
        const int len = proj.par[l ? P_SEQ2LEN : P_SEQLEN], pos = en_loop_pos[l], lit = lay < 0 || lay == (l ? 3 : 1);
        for (i = 0; i < BEAD_N; i++) {
            const int32_t x = HARP_X + (l ? stud_x[i] : bead_x[i]), y = HARP_Y + (l ? stud_y[i] : bead_y[i]);
            const int now = en_playing && i == pos && i < len, on = i < len && (p >> i & 1u);
            if (now)
                cv_round(x - 2, y - 2, 5, 5, l ? 0 : 2, lit ? K_TEXT : K_DIM);
            else if (on)
                cv_rect(x - 1, y - 1, l ? 3 : 2, 3, lit ? C[l ? 3 : 1] : T[l ? 3 : 1]);
            else if (!l)
                cv_rect(x, y, 1, 1, i < len ? mix(K_BG, K_TEXT, lit ? 9 : 5) : K_LINE);
            else if (i < len)
                cv_rect(x, y, 1, 1, K_BG);
        }
    }
    return shaking;
}

static void draw_duck(void)                      /* right, under the chord's ring: the echo's level, a bar from the left
                                                  * (eased: up at once, down over ~half a second) */
{
    static float lv;
    const float pk = epk[(epk_w + EPK_N - 1u) % EPK_N].pk;
    int32_t w;
    lv = fm_maxf(fm_clampf(pk * 3.0f, 0.0f, 1.0f), lv * 0.93f);
    w = (int32_t)(lv * 44.0f + 0.5f);
    cv_text(150, 124, &FONT_XS, "ECHO", K_DIM);
    cv_round(184, 129, 48, 5, 2, K_PULSE_T);
    if (w > 0)
        cv_round(184, 129, w + 4, 5, 2, K_PULSE);
}

/* (BERLIN) below: the two sequences, a lane each, as long as it is, each with its own step (white): the steps that
 * play in its colour, the rests a dot; on a layer's page the other lane greyed */
static void draw_lanes(void)
{
    const uint16_t C[2] = {K_BELL, K_PULSE}, T[2] = {K_BELL_T, K_PULSE_T};
    const int lay = oct_layer(ui.view);
    int l, i;
    for (l = 0; l < 2; l++) {
        const uint32_t p = lane_steps(l);
        const int len = proj.par[l ? P_SEQ2LEN : P_SEQLEN], pos = en_loop_pos[l],
                  lit = lay < 0 || lay == (l ? 3 : 1);
        const int32_t y = 108 + l * 16;
        text_c(14, y - 8, &FONT_XS, l ? "2" : "1", lit ? mix(K_BG, C[l], 11) : T[l]);   /* (1.4.1) which sequence */
        for (i = 0; i < len && i < 16; i++) {
            const int32_t x = 32 + i * 12;
            if (en_playing && i == pos)
                cv_round(x - 3, y - 3, 7, 7, 3, lit ? K_TEXT : K_DIM);
            else if (p >> i & 1u)
                cv_round(x - 2, y - 2, 5, 5, 2, lit ? C[l] : T[l]);
            else
                cv_rect(x, y, 1, 1, lit ? K_LINE : K_PANEL);
        }
    }
}

#define AISLING_BY "CU_STE"                      /* (the user's name, as signed (2026-10-30): on the main screen and the launch screen) */
/* (1.8) a Sequence page: its sixteen steps as bars, as tall as their notes (the lowest short, the highest tall), the
 * steps past its Length dim, a rest a stub; the step playing full and underlined; under them the octave lane (a step
 * that jumps an octave, lit); under that the note just played. l: 0 the Sequence, 1 Sequence 2. rp: the Repeats page
 * (the Sequence's third): the same bars, and where each step's repeats land, outlined, as tall as their level (A green,
 * B blue, B only into a rest, as the engine plays them); no octave lane */
static const char *const TAP_TIME[6] = {"1/8", "1/8.", "1/4", "1/4.", "1/2", "1 BAR"};
static const uint8_t TAP_DT[6] = {2, 3, 4, 6, 8, 16};   /* (the engine's DT: sixteenths) */
static void draw_steps(int l, int rp)
{
    const uint16_t C = l ? K_PULSE : K_BELL;
    const uint32_t gate = lane_steps(l), oct = lane_steps(2 + l), skip = l ? 0u : lane_steps(4);
    const int len = proj.par[l ? P_SEQ2LEN : P_SEQLEN], pos = en_loop_pos[l], now = en_seq_now[l];
    int i, lo = 127, hi = 0;
    char t[24], pn[16];
    for (i = 0; i < len && i < 16; i++)
        if ((gate >> i & 1u) && !(skip >> i & 1u)) {
            lo = en_seq_pitch[l][i] < lo ? en_seq_pitch[l][i] : lo;
            hi = en_seq_pitch[l][i] > hi ? en_seq_pitch[l][i] : hi;
        }
    caps(pn, VIEW_NAME[ui.view], sizeof pn);
    cv_text(232 - text_w(&FONT_US, pn), 10, &FONT_US, pn, K_ACC);
    triskele((float)(232 - text_w(&FONT_US, pn)) - 11.0f, 20.0f, 4.0f, 1.5f, 1.6f, 1.0f, K_EIRE);   /* (1.8.2: as every page) */
    cv_text(232 - text_w(&FONT_XS, AISLING_BY), -2, &FONT_XS, AISLING_BY, K_DIM);
    t[0] = 0;
    {
        const char *w = "LENGTH ";
        int n = 0;
        while (*w)
            t[n++] = *w++;
        if (len >= 10)
            t[n++] = (char)('0' + len / 10);
        t[n++] = (char)('0' + len % 10);
        t[n] = 0;
    }
    if (rp) {                                    /* the repeats, by colour: "A 1/8.  100" */
        int r;
        for (r = 0; r < 2; r++) {
            const int amt = proj.par[r ? P_TAPB : P_TAPA];
            const char *w = TAP_TIME[proj.par[r ? P_TAPBT : P_TAPAT] % 6];
            int n = 0;
            t[n++] = (char)('A' + r), t[n++] = ' ';
            while (*w)
                t[n++] = *w++;
            t[n++] = ' ', t[n++] = ' ';
            if (amt >= 100)
                t[n++] = '1';
            if (amt >= 10)
                t[n++] = (char)('0' + amt / 10 % 10);
            t[n++] = (char)('0' + amt % 10);
            t[n] = 0;
            cv_text(8, 2 + r * 14, &FONT_XS, t, amt ? kpal[r ? KC_HEATHER : KC_SEA] : K_DIM);
        }
    } else {
        cv_text(8, 2, &FONT_XS, t, K_DIM);
        cv_text(8, 16, &FONT_XS, proj.par[P_SEQGRID] ? "SIXTEENTHS" : "EIGHTHS", K_DIM);
    }
    for (i = 0; i < 16; i++) {
        const int32_t x = 8 + i * 14, base = 96;
        const int in = i < len, on = in && (gate >> i & 1u) && !(skip >> i & 1u),
                  here = en_playing && in && i == pos;
        int32_t h = 3;
        uint16_t c = in ? K_LINE : mix(K_BG, K_LINE, 6);
        if (on) {
            h = hi > lo ? 8 + (en_seq_pitch[l][i] - lo) * 50 / (hi - lo) : 30;
            c = here ? C : mix(K_BG, C, 9);
        } else if (here) {
            c = K_DIM;
        }
        cv_rect(x, base - h, 11, h, c);
        if (here)
            cv_rect(x, base + 3, 11, 2, K_TEXT);
        if (in && !rp)
            cv_rect(x, 104, 11, 3, oct >> i & 1u ? (on ? C : mix(K_BG, C, 9)) : K_PANEL);
    }
    if (rp && len > 0) {                         /* each step's repeats: where they land, as loud as they are */
        int r;
        for (r = 1; r >= 0; r--) {
            const int amt = proj.par[r ? P_TAPB : P_TAPA];
            const int32_t span = (int32_t)len * 14,
                          dx = (int32_t)TAP_DT[proj.par[r ? P_TAPBT : P_TAPAT] % 6] * 14 / (proj.par[P_SEQGRID] ? 1 : 2);
            const uint16_t rc = kpal[r ? KC_HEATHER : KC_SEA];
            if (!amt)
                continue;
            for (i = 0; i < len && i < 16; i++) {
                int32_t x, h, j;
                if (!(gate >> i & 1u) || (skip >> i & 1u))
                    continue;
                x = (i * 14 + dx) % span;
                j = (x + 7) / 14 % len;
                if (r && (gate >> j & 1u) && !(skip >> j & 1u) && !(x % 14))
                    continue;                    /* (B: only into a rest) */
                h = hi > lo ? 8 + (en_seq_pitch[l][i] - lo) * 50 / (hi - lo) : 30;
                h = h * amt / 100;
                if (h < 4)
                    h = 4;
                x += 8;
                cv_rect(x, 96 - h, 11, 1, rc);   /* (an outline: the bar under it still shows) */
                cv_rect(x, 96 - h, 1, h, rc);
                cv_rect(x + 10, 96 - h, 1, h, rc);
            }
        }
        cv_text(8, 112, &FONT_XS, "REPEATS", K_DIM);
    } else {
        cv_text(8, 112, &FONT_XS, "OCTAVES", K_DIM);
    }
    if (!en_playing) {
        t[0] = 0;
    } else if (now >= 0) {
        const char *nn = EN_NOTE_NAME[now % 12];
        int n = 0;
        while (*nn)
            t[n++] = *nn++;
        t[n++] = (char)('0' + (now / 12 - 1) % 10);
        t[n] = 0;
    } else {
        const char *w = "REST";
        int n = 0;
        while (*w)
            t[n++] = *w++;
        t[n] = 0;
    }
    if (t[0])
        cv_text(232 - text_w(&FONT_B, t), 110, &FONT_B, t, now >= 0 ? C : K_DIM);
}

/* the grid's cells, in its order (the host's gridfit checks each fits its 55 px) */
static const char *const GRID_CELL[EN_NFX] = {"Repeat", "Time", "Stop", "Shimmer", "Low", "High", "Sweep", "Phaser",
                                              "Reverb", "Ceo", "Freeze", "Wash", "Octave", "Return", "Fras",
                                              "Macalla"};
/* (the user, 2026-11-10: "more Irish") the flag's orange, the sea, heather, gorse, shamrock; shaded towards bainin */
#define K_SEA kpal[KC_SEA]
#define K_HEATHER kpal[KC_HEATHER]
#define K_GORSE kpal[KC_GORSE]
#define K_BAININ kpal[KC_BAININ]
/* (1.3.1; the user, 2026-11-11: "more of how it is shown now") the grid in PERFORM's look: its name in the uncial hand,
 * a colour a group (Echo the sea and Space heather, as PERFORM's; Filter gorse, Moves the flag's orange), a shade a
 * cell, a plaited rule after each group's name; a held cell its colour full, the lettering black, as the flash */
static void grid_band(int32_t oy)                 /* the whole screen, in two bands of 240 x 120 */
{
    static const char *const GROUP[4] = {"ECHO", "FILTER", "SPACE", "MOVES"};   /* (BERLIN's) */
    const uint16_t GCOL[4] = {K_SEA, K_HEATHER, K_GORSE, K_BAININ};   /* (1.8) green, blue, orange, white */
    int r, c;
    cv_begin(240, 120, K_BG);
    text_c(120, 0 - oy, &FONT_US, "EFFECTS", K_ACC);
    if (ui.fx) {                                 /* (1.8) what's held, by name ("REPEAT + LOW") */
        char t[96], u[12];
        int e, n = 0, m = 0;
        t[0] = 0;
        for (e = 0; e < EN_NFX; e++)
            if (ui.fx >> e & 1u) {
                const char *w = n++ ? " + " : "";
                caps(u, GRID_CELL[e], sizeof u);
                while (*w && m < 80)
                    t[m++] = *w++;
                for (w = u; *w && m < 92; w++)
                    t[m++] = *w;
                t[m] = 0;
            }
        if (text_w(&FONT_XS, t) > 228) {
            const char *w = " HELD";
            m = 0;
            if (n >= 10)
                t[m++] = (char)('0' + n / 10);
            t[m++] = (char)('0' + n % 10);
            while (*w)
                t[m++] = *w++;
            t[m] = 0;
        }
        text_c(120, 22 - oy, &FONT_XS, t, K_TEXT);
    } else {
        text_c(120, 22 - oy, &FONT_XS, "HOLD A WHITE KEY    TAP REC: HOLD", K_DIM);
    }
    for (r = 0; r < 4; r++) {
        int32_t yr = 38 + r * 50;
        int32_t gx = cv_text(6, yr - oy, &FONT_XS, GROUP[r], mix(K_BG, GCOL[r], 11));
        plait(gx + 6, 234, yr + 5 - oy, mix(K_BG, GCOL[r], 6));
        for (c = 0; c < 4; c++) {
            int e = r * 4 + c, on = (int)(ui.fx >> e & 1u);
            int32_t x = 4 + c * 59, y = yr + 13 - oy;
            const uint16_t col = mix(GCOL[r], K_BAININ, c * 3);
            char t[12];
            cv_round(x, y, 55, 33, 5, on ? col : mix(K_BG, col, 5));
            if (c == 0 && !on)                   /* (the first of a group: its key is lit) */
                cv_rect(x + 4, y + 29, 47, 2, col);
            caps(t, GRID_CELL[e], sizeof t);
            text_c(x + 28, y + 8, &FONT_S, t, on ? K_BG : col);
        }
    }
    cv_blit(0, (uint32_t)oy);
}

static void draw_grid(void)                      /* REC held: the effects, the whole screen */
{
    uint32_t h = hash(0x47524944u, ui.fx);
    if (h == ui.sig[1] && ui.sig[0] == 0x47524944u)
        return;
    ui.sig[0] = ui.sig[2] = 0x47524944u;         /* (the header and the knobs drawn again after) */
    ui.sig[1] = h;
    grid_band(0);
    grid_band(120);
}

/* (1.3) PERFORM at rest: its keys' effects in the main area, as the grid shows its own. Four rows of white keys from
 * F3 up, a group a row, then the eleven black keys; a colour a group; an effect not built yet dim */
static uint16_t pkey_col(int k);
/* (1.3 step 5) the map's spare cell, after the eleventh black key's: the triskele, green, turning with the music (a
 * sixteenth, a forty-eighth of a turn: once round in three bars), still at rest. Lines, no picture; on its own
 * (own = 1) only its cell is drawn and sent, and only when its angle has moved */
#define PTR_X 179
#define PTR_Y 124
#define PTR_W 57
#define PTR_H 18
static uint8_t ptr_at;
static void ptrisk(int own)
{
    const uint8_t at = (uint8_t)(en_bars % 48u);
    const int32_t ox = own ? 0 : PTR_X, oy = own ? 0 : PTR_Y;
    if (own) {
        if (at == ptr_at)
            return;
        cv_begin(PTR_W, PTR_H, K_BG);
    }
    ptr_at = at;
    plait(ox + 2, ox + 18, oy + 8, mix(K_BG, K_EIRE, 7));
    plait(ox + 40, ox + 56, oy + 8, mix(K_BG, K_EIRE, 7));
    triskele_at((float)(ox + 29), (float)(oy + 9), 4.5f, 1.5f, 1.6f, 1.0f, (float)at * (FM_TWO_PI / 48.0f), K_EIRE);
    if (own)
        cv_blit(PTR_X, MAIN_Y + PTR_Y);
}
static void draw_pmap(void)
{
    int k, w = 0, b = 0;
    if (ui.sig[1] == 0x504D4150u) {
        ptrisk(1);
        return;
    }
    ui.sig[1] = 0x504D4150u;
    cv_begin(240, MAIN_H, K_BG);
    for (k = 0; k < PERF_N; k++) {
        const int blk = PKEY[k].g == PG_BLACK, n = blk ? b++ : w++, soon = PKEY[k].d == PK_SOON;
        const int32_t x = 2 + (n & 3) * 59, y = (blk ? 84 : 0) + (n >> 2) * 20;
        const uint16_t col = pkey_col(k);
        char t[16];
        cv_round(x, y, 57, 18, 4, soon ? mix(K_BG, K_PANEL, 8) : mix(K_BG, col, 5));
        caps(t, PKEY[k].name, sizeof t);
        text_c(x + 28, y + 1, &FONT_XS, t, soon ? K_LINE : col);
    }
    ptrisk(0);
    cv_blit(0, MAIN_Y);
}

/* (1.3) PERFORM's flash: an effect held, and the header and the main area are its colour, its name large, a line
 * saying what it does; two held, two bands; more, more bands (eight at most, the rest counted). A steady colour,
 * never a strobe; the knobs stay, for the hand that turns one while a key is held. A colour a group, a shade a key;
 * the lettering black on all of them (the host's pfcontrast: 4.5:1 or better). Latched keys aren't flashed once let
 * go: their keys blink, REC is lit. */
#define PF_H (HDR_H + MAIN_H)
#define PF_MAX 8
static const uint8_t PG_COL_I[PG_N] = {KC_EIRE_O, KC_SEA, KC_HEATHER, KC_GORSE, KC_EIRE};
#define PG_COL(g) kpal[PG_COL_I[g]]
static const char *const PLINE[PERF_N] = {
    "a slice, over and over", "fog rolling into the echo", "half the speed", "a burst of rain",
    "chopped to the beat", "the Sequence's filter swept", "a beat rolled faster", "the Sequence into the echo",
    "every filter opens", "the echo rings on and builds", "every filter closes", "the tape slowing down",
    "backwards", "the Sequence an octave up", "into the plate", "falling away", "the plate climbing an octave",
    "bells in it", "the cloud holds what it has", "everything into the echo", "dust and wobble", "a jet passing",
    "a ringing pipe", "a deep phaser", "warm overdrive", "both sequences out", "fewer bits",
};
static uint16_t pkey_col(int k)
{
    int i, n = 0;
    for (i = 0; i < k; i++)
        n += PKEY[i].g == PKEY[k].g;
    return mix(PG_COL(PKEY[k].g), K_BAININ, PKEY[k].g == PG_BLACK ? n : n * 3);
}
/* (1.4.1) the held effect's band: the key's colour; on the light screen a shade deeper, so the white lettering on
 * it reads (4.5:1, the host's expect pfcontrast) */
static uint16_t pflash_col(int k) { return screen_light() ? mix(pkey_col(k), K_BAININ, 4) : pkey_col(k); }
static int pflash_up(void) { return ui.perf && (ui.pheld | ui.pcc); }
/* (1.4) a key's amount under full, in 63rds (1..63), or 0: full, or not sounding. Only a CC makes less than full */
static int pk_under(int k)
{
    const uint32_t b = 1u << k;
    const int d = PKEY[k].d;
    if (!(ui.pcc & b) || (ui.pnow & ~ui.pcc & b) || (ui.perf && (ui.pheld | ui.platch) & b))
        return 0;
    if (d >= 200 || d == EN_FX_HALF || d == EN_FX_OCTAVE || d == EN_FX_FREEZE)   /* (the switches: on is on) */
        return 0;
    return ui.pamt[k] >= 64 && ui.pamt[k] < 127 ? ui.pamt[k] - 63 : 0;
}
static void pflash_band(uint32_t m, int32_t oy, int32_t hh, int fade)
{
    int n = 0, k, j = 0, more;
    for (k = 0; k < PERF_N; k++)
        n += (int)(m >> k & 1u);
    more = n > PF_MAX ? n - (PF_MAX - 1) : 0;
    if (more)
        n = PF_MAX;
    cv_begin(240, (uint32_t)hh, K_BG);
    for (k = 0; k < PERF_N && j < n; k++) {
        int32_t y0, bh;
        uint16_t col, ink = mix(K_BG, K_PANEL, fade);
        char t[16];
        if (!(m >> k & 1u))
            continue;
        y0 = j * PF_H / n;
        bh = (j + 1) * PF_H / n - y0 - (j + 1 < n ? 2 : 0);   /* (a black rule between two) */
        if (more && j == n - 1) {                /* the last band: the rest, counted */
            cv_rect(0, y0 - oy, 240, bh, mix(K_DIM, K_BG, fade));
            t[0] = '+', t[1] = (char)('0' + more / 10), t[2] = (char)('0' + more % 10), t[3] = 0;
            text_c(120, y0 + (bh - 19) / 2 - oy, &FONT_US, more < 10 ? (t[1] = t[2], t[2] = 0, t) : t, ink);
            break;
        }
        col = mix(pflash_col(k), K_BG, fade);
        cv_rect(0, y0 - oy, 240, bh, col);
        if (pk_under(k)) {                       /* (1.4) under full: a bar up the band's left edge, as tall as its
                                                  * amount, clear of the lettering (at full there is none, and the
                                                  * flash is 1.3's) */
            const int32_t h = bh * pk_under(k) / 64 > 2 ? bh * pk_under(k) / 64 : 2;
            cv_rect(0, y0 + bh - h - oy, 6, h, ink);
        }
        caps(t, PKEY[k].name, sizeof t);
        if (n <= 2) {
            int32_t ty = y0 + (bh - 58) / 2;
            text_c(120, ty - oy, &FONT_UL, t, ink);          /* (an uncial hand for the name; the line stays plain) */
            text_c(120, ty + 42 - oy, &FONT_XS, PLINE[k], ink);
            if (ui.platch >> k & 1u)
                text_c(120, y0 + 4 - oy, &FONT_XS, "LATCHED", ink);
        } else if (n <= 4) {
            int32_t ty = y0 + (bh - 40) / 2;
            text_c(120, ty - oy, &FONT_UM, t, ink);
            text_c(120, ty + 25 - oy, &FONT_XS, PLINE[k], ink);
        } else {
            text_c(120, y0 + (bh - 19) / 2 - oy, &FONT_US, t, ink);
        }
        j++;
    }
    cv_blit(0, (uint32_t)oy);
}
static void draw_pflash(void)                    /* (each third frame, as the main area) */
{
    static uint32_t last;                        /* what was held, for the two frames it takes to go */
    static uint8_t fade;
    uint32_t m = pflash_up() ? ui.pheld | ui.pcc : 0, h;
    if (m) {
        last = m;
        fade = 0;
    } else if (!last) {
        return;
    } else if ((fade = (uint8_t)(fade + 6)) > 12) {   /* gone: the header and the main area drawn again */
        last = 0;
        ui.sig[0] = ui.sig[1] = 0;
        return;
    }
    h = hash(hash(0x50464C41u, last), ui.platch | (uint32_t)fade << 27);
    {
        int k;
        for (k = 0; k < PERF_N; k++)             /* (1.4: and each amount under full) */
            if (pk_under(k))
                h = hash(h, (uint32_t)(k << 8 | pk_under(k)));
    }
    if (h == ui.sig[1] && ui.sig[0] == 0x50464C41u)
        return;
    ui.sig[0] = 0x50464C41u;
    ui.sig[1] = h;
    pflash_band(last, 0, PF_H / 2, fade);
    pflash_band(last, PF_H / 2, PF_H - PF_H / 2, fade);
}
static int pflash_showing(void) { return ui.sig[0] == 0x50464C41u; }

/* the Pattern page: the four lanes, sixteen steps each, the lane edited lit, the accents taller, the step
 * playing a column */
static void draw_pattern(void)
{
    const uint16_t C[EN_NDRUM] = {K_PULSE, K_TEXT, K_DIM, K_RIM, K_CLAP};
    static const char *const SH[EN_NDRUM] = {"SEQ", "SEQ2", "OCT", "OCT2", "SKIP"};   /* (BERLIN's lanes, LANE_NAME) */
    int l, i, pos = en_loop_pos[0];              /* (the Sequence's step, not the bar's sixteenth) */
    text_c(120, -1, &FONT_XS, proj.par[P_SMODE] ? "PLAY: THE PATTERN" : "PLAY: AUTO (A KEY TAKES IT OVER)",
           proj.par[P_SMODE] ? K_ACC : K_DIM);
    if (en_playing)
        cv_round(37 + pos * 12, 15, 11, 86, 2, K_PANEL);   /* (five lanes, 17 px apart) */
    for (l = 0; l < EN_NDRUM; l++) {
        uint32_t p = lane_steps(l), a = proj.par[P_SMODE] ? (uint32_t)(uint16_t)proj.par[P_SACC0 + lane_seq(l)] : 0u;
        int32_t y = 17 + l * 17, sel = l == ui.lane;
        int maybe = proj.par[P_SMODE] && proj.par[P_SCH0 + lane_seq(l)] < 50;   /* (a chance under half: rings) */
        if (sel)
            cv_round(2, y - 2, 236, 17, 4, mix(K_BG, K_PANEL, 10));
        cv_text(5, y + 1, &FONT_XS, SH[l], sel ? K_TEXT : K_DIM);
        for (i = 0; i < 16; i++) {
            int32_t x = 38 + i * 12;
            if (p >> i & 1u) {
                int ac = (int)(a >> i & 1u);
                uint16_t c = en_playing && i == pos ? K_TEXT : sel ? C[l] : mix(K_BG, C[l], 9);
                int32_t yy = ac ? y : y + 3, hh = ac ? 13 : 7;
                if (maybe) {                     /* a step that only sometimes plays: a ring */
                    cv_rect(x + 1, yy, 7, 1, c), cv_rect(x + 1, yy + hh - 1, 7, 1, c);
                    cv_rect(x, yy + 1, 1, hh - 2, c), cv_rect(x + 8, yy + 1, 1, hh - 2, c);
                } else {
                    cv_round(x, yy, 9, hh, 2, c);
                }
            } else {
                cv_rect(x + 4, y + 6, 2, 2, (i & 3) ? K_LINE : K_DIM);
            }
        }
    }
    text_c(120, 104, &FONT_XS, "WHITE: STEPS   BLACK + WHITE: ACCENT", K_DIM);
}

/* the Chords page: the eight slots, the one edited outlined, the one playing lit; an empty slot inside the
 * progression shows that the chord before it goes on */
/* (1.8) a keyboard, two octaves from C3 (MIDI 48) to B4, 14 white keys of 16 px from x 8: lit (bit n - 48 of lit) in
 * a mid green, the root's notes in the Drone's green; a bar on each of marks' (the drone's notes, as it plays them) */
#define KB_LO 48
static void draw_keys(int32_t y, int32_t h, uint32_t lit, int root, uint32_t marks)
{
    static const uint8_t WH[7] = {0, 2, 4, 5, 7, 9, 11}, BL[5][2] = {{1, 0}, {3, 1}, {6, 3}, {8, 4}, {10, 5}};
    const int light = screen_light();
    const uint16_t kw = light ? RGB(255, 255, 255) : K_TEXT, kb = RGB(10, 10, 11), ink = RGB(10, 10, 11),
                   kl = mix(K_PAD_T, K_PAD, 8);   /* (a lit key: between the tint and the green, so a lit black key reads) */
    const int32_t bh = h * 58 / 100;
    int o, i;
    cv_rect(7, y - 1, 226, h + 2, light ? K_LINE : K_BG);
    for (o = 0; o < 2; o++)
        for (i = 0; i < 7; i++) {
            const int m = o * 12 + WH[i], on = lit >> m & 1u, r = on && WH[i] == root;
            const int32_t kx = 8 + (o * 7 + i) * 16;
            const uint16_t c = r ? K_PAD : on ? kl : kw;
            cv_rect(kx + 1, y, 14, h, c);
            if (marks >> m & 1u)
                cv_rect(kx + 4, y + h - 21, 8, 3, r ? K_BG : on ? K_TEXT : ink);
            if (!WH[i]) {
                char t[3];
                t[0] = 'C', t[1] = (char)('3' + o), t[2] = 0;
                text_c(kx + 8, y + h - 16, &FONT_XS, t, r ? K_BG : on ? K_TEXT : RGB(90, 106, 96));
            }
        }
    for (o = 0; o < 2; o++)
        for (i = 0; i < 5; i++) {
            const int n = BL[i][0], m = o * 12 + n, on = lit >> m & 1u, r = on && n == root;
            const int32_t kx = 8 + (o * 7 + BL[i][1] + 1) * 16 - 5;
            cv_rect(kx - 1, y, 12, bh + 1, light ? K_LINE : K_BG);   /* (a rim, so a lit key reads on a lit one) */
            cv_rect(kx, y, 10, bh, r ? K_PAD : on ? kl : kb);
            if (marks >> m & 1u)
                cv_rect(kx + 2, y + bh - 6, 6, 3, r ? K_BG : on ? K_TEXT : RGB(245, 241, 230));
        }
}
static int kb_fold(int m)                        /* a note into the keyboard's two octaves */
{
    while (m < KB_LO)
        m += 12;
    while (m >= KB_LO + 24)
        m -= 12;
    return m;
}
/* (1.8) the Key page: the key in the big face, its notes, and the scale on the keyboard, the drone's notes marked */
static void draw_key(void)
{
    const int root = proj.par[P_ROOT] % 12;
    const uint32_t pa = pool_abs();
    uint32_t lit = 0, marks = 0;
    char t[24], u[48], *q = u;
    int i, k;
    for (i = 0; i < 12; i++)
        if (pa >> i & 1u)
            lit |= 1u << i | 1u << (i + 12);
    for (i = 0; i < EN_NPAD; i++)
        if (en_chord[i])
            marks |= 1u << (kb_fold(en_chord[i]) - KB_LO);
    {
        const char *a = EN_NOTE_NAME[root], *b = mode_name();
        char *p = t;
        while (*a) *p++ = *a++;
        *p++ = ' ';
        while (*b && p < t + sizeof t - 1) *p++ = *b++;
        *p = 0;
        caps(u, t, sizeof u);
        memcpy(t, u, sizeof t);
        t[sizeof t - 1] = 0;
    }
    text_c(120, 2, text_w(&FONT_L, t) <= 228 ? &FONT_L : &FONT_C, t, K_TEXT);
    for (k = 0; k < 12; k++) {                   /* the scale's notes, from the root */
        const int pc = (root + k) % 12;
        const char *a = EN_NOTE_NAME[pc];
        if (!(pa >> pc & 1u))
            continue;
        if (q > u)
            *q++ = ' ', *q++ = ' ';
        while (*a) *q++ = *a++;
    }
    *q = 0;
    text_c(120, 36, &FONT_S, u, K_DIM);
    draw_keys(58, 58, lit, root, marks);
    cv_rect(84, 128, 10, 3, K_TEXT);
    cv_text(98, 122, &FONT_XS, "THE DRONE'S NOTES", K_DIM);
}
/* (1.8) a slot's chord as it sounds: its root (a pitch class) and four intervals above it; 0: a gap */
static int slot_iv(int i, int *r, int *iv)
{
    if (slot_is_walk(i)) {
        int t[4], d = (proj.par[P_CR0 + i] - 1) % scale_steps();
        en_chord_tones(proj.pool, proj.par[P_ROOT], d, t);
        en_voicing(proj.pool, d, proj.par[P_CX0 + i] & 1, iv);
        *r = t[0];
        return 1;
    }
    if (slot_is_gap(i))
        return 0;
    *r = proj.par[P_CR0 + i] % 12;
    en_chord_iv(proj.par[P_CQ0 + i], proj.par[P_CX0 + i], iv);
    return 1;
}
/* the Chords page: the slot's chord, big, its notes spelled out and on the keyboard; under them the eight slots, two
 * rows of four: the one playing in the Drone's green, the one the knobs are on ringed; the walk's in green letters */
static void draw_slots(void)
{
    static const char *const HEAD[4] = {"HOME: THE WALK WRITES SLOT 8", "WANDER: THE WALK WRITES SLOT 8",
                                        "FREE: THE WALK WRITES SLOT 8", "LOOP: THE SLOTS IN TURN"};
    int i, loop = (proj.par[P_PMODE] & EN_PLOOP) != 0, n = loop ? prog_count() : EN_NPROG, r, iv[4];
    char nm[16];
    text_c(120, -1, &FONT_XS, HEAD[loop ? 3 : (proj.par[P_PMODE] & 3) % EN_NWALK], K_ACC);
    if (slot_iv(ui.slot, &r, iv)) {
        uint32_t lit = 0;
        char u[40], *q = u;
        const char *t = slot_label(ui.slot, nm);
        text_c(120, 13, text_w(&FONT_L, t) <= 228 ? &FONT_L : &FONT_C, t, K_TEXT);
        for (i = 0; i < 4; i++) {
            int m = KB_LO + r + iv[i], d;
            const char *a;
            while (m >= KB_LO + 24)
                m -= 12;
            if (lit >> (m - KB_LO) & 1u)
                continue;                        /* (a note the voicing doubles, once) */
            lit |= 1u << (m - KB_LO);
            if (q > u)
                *q++ = ' ', *q++ = ' ';
            for (a = EN_NOTE_NAME[m % 12]; *a; )
                *q++ = *a++;
            d = m / 12 - 1;
            *q++ = (char)('0' + d);
        }
        *q = 0;
        text_c(120, 45, &FONT_S, u, K_DIM);
        draw_keys(64, 40, lit, r, 0);
    } else {
        text_c(120, 26, &FONT_B, "A GAP", K_DIM);
        text_c(120, 46, &FONT_XS, "THE CHORD BEFORE IT HOLDS", K_DIM);
        draw_keys(64, 40, 0, -1, 0);
    }
    for (i = 0; i < EN_NPROG; i++) {
        int32_t x = 8 + (i & 3) * 57, y = 108 + (i >> 2) * 18;
        int filled = !slot_is_gap(i), now = en_playing && i == en_prog_pos && n, sel = i == ui.slot;
        char d[2];
        if (sel)
            cv_round(x - 1, y - 1, 55, 18, 4, K_ACC);
        cv_round(x, y, 53, 16, 3, now ? K_PAD : filled ? K_PANEL : mix(K_BG, K_PANEL, 6));
        d[0] = (char)('1' + i), d[1] = 0;
        cv_text(x + 3, y, &FONT_XS, d, now ? K_BG : K_DIM);
        if (filled) {                            /* (yours in white; the walk's in the Drone's green) */
            const char *t = slot_label(i, nm);
            if (text_w(&FONT_XS, t) <= 40)
                text_c(x + 30, y, &FONT_XS, t, now ? K_BG : slot_is_walk(i) ? K_PAD : K_TEXT);
        } else if (i < n) {
            text_c(x + 30, y, &FONT_XS, "HOLDS", now ? K_BG : K_DIM);
        }
    }
}
#ifdef AISLING_FX
/* the pedals, one under another (two across past four), each in its panel's colours; the one in use lit and ringed */
static void draw_pedlist(void)
{
    const int n = NPED - 1, two = n > 4;
    int i;
    text_c(120, -1, &FONT_XS, "THE PEDALS: PRESETS, OR THE WHITE KEYS", K_DIM);
    for (i = 0; i < n; i++) {
        const int32_t w = two ? 112 : 228, x = two ? 6 + (i & 1) * 116 : 6, y = 18 + (two ? i >> 1 : i) * 31;
        const int now = i + 1 == en_pedal, lit = now || (en_chain >> (i + 1) & 1u);
        const uint16_t bg = ped_rgb(PED_SKIN[i + 1].bot), ink = PED_SKIN[i + 1].ink;
        const char d[2] = {(char)('1' + i), 0};
        const int dark = i + 1 == EN_MOTH || i + 1 == EN_LION;
        if (now)
            cv_round(x - 2, y - 2, w + 4, 31, 7, K_ACC);
        else if (lit && dark)                    /* (on, in a chain: an edge, to show on black) */
            cv_round(x - 1, y - 1, w + 2, 29, 6, K_DIM);
        cv_round(x, y, w, 27, 5, lit ? bg : K_PANEL);
        cv_text(x + 8, y + 8, &FONT_XS, d, lit ? ink : K_DIM);
        cv_text(x + 22, y + 5, two ? &FONT_S : &FONT_B, PED_NAME[i + 1], lit || dark ? ink : bg);
        if (now && !two)
            cv_text(x + w - 10 - text_w(&FONT_XS, "ON"), y + 8, &FONT_XS, "ON", ink);
    }
}
#else
/* (1.4) the Set list page: the eight pieces, two across. In: lit; out: dim, and marked OUT; the one playing in the
 * Drone's colour; the one the knobs are on ringed. The head: the stay (SELECT's, here as on Setup) */
static void draw_setlist(void)
{
    int i;
    char t[40], *q = t;
    const char *a = jr.stay ? "JOURNEY " : "JOURNEY OFF: SELECT SETS THE STAY", *b = jr.stay ? JR_NAME[jr.stay] : "",
               *c = jr.stay ? " A PIECE" : "";
    while (*a) *q++ = *a++;
    while (*b) *q++ = *b++;
    while (*c) *q++ = *c++;
    *q = 0;
    text_c(120, -1, &FONT_XS, t, jr.stay ? K_ACC : K_DIM);
    for (i = 0; i < NPIECES; i++) {
        const int32_t x = 6 + (i & 1) * 116, y = 16 + (i >> 1) * 24;
        const int out = ui.jr_out >> i & 1, now = i == proj.piece, sel = i == ui.jr_cur;
        char d[2], nm[20];
        if (sel)
            cv_round(x - 2, y - 2, 116, 25, 5, K_ACC);
        cv_round(x, y, 112, 21, 4, now ? K_PAD : out ? mix(K_BG, K_PANEL, 6) : K_PANEL);
        d[0] = (char)('1' + i), d[1] = 0;
        cv_text(x + 4, y + 5, &FONT_XS, d, now ? K_BG : K_DIM);
        caps(nm, piece_name(i), sizeof nm);
        cv_text(x + 16, y + 5, &FONT_XS, nm, now ? K_BG : out ? K_DIM : K_TEXT);
        if (out)
            cv_text(x + 108 - text_w(&FONT_XS, "OUT"), y + 5, &FONT_XS, "OUT", now ? K_BG : K_DIM);
    }
}
#endif

/* the level ring (SELECT on a layer's page): over the middle, the layer's level as a big knob in its colour, the
 * number inside, its name under; the arc glides to the level, a step a brief brightening; muted, grey; it fades out
 * OCT_SHOW after the last turn */
static void draw_oct(uint32_t now)
{
    const uint16_t C[NLAYER] = {K_PAD, K_BELL, K_BASS, K_PULSE, K_NOISE};
    const int32_t r = 30, cy = 66;
    int l = oct_ring_on(now) - 1, f;
    int32_t f2;
    uint16_t c, tr, tx;
    float v;
    char t[8];
    if (l < 0)
        return;
    v = (float)proj.par[LAYER_LEVEL[l]] * 0.01f;
    ui.oct_v += (v - ui.oct_v) * 0.55f;          /* (20 frames a second: there in ~100 ms) */
    if (fm_fabsf(v - ui.oct_v) < 0.004f)
        ui.oct_v = v;
    f = now < ui.oct_until ? 16 : 16 - (int)((now - ui.oct_until) * 16u / OCT_FADE);   /* the fade, 16 .. 0 */
    c = (ui.mutes & LAYER_MUTE[l]) == LAYER_MUTE[l] ? K_DIM : C[l];
    if (now - ui.oct_pulse < 160u)               /* a step: brighter for a moment */
        c = mix(c, K_TEXT, 7 - (int)((now - ui.oct_pulse) * 7u / 160u));
    tr = mix(K_BG, K_LINE, f);
    tx = mix(K_BG, K_TEXT, f);
    c = mix(K_BG, c, f);
    for (f2 = -(r + 6); f2 <= r + 6; f2++) {     /* (a disc behind it, the middle hidden) */
        int32_t w = (int32_t)fm_sqrtf((float)((r + 6) * (r + 6) - f2 * f2));
        cv_rect(CX - w, cy + f2, 2 * w + 1, 1, K_BG);
    }
    arc_th(CX, cy, r, 5.0f, ui.oct_v, tr, c, K_BG, 0);
    if ((ui.mutes & LAYER_MUTE[l]) == LAYER_MUTE[l]) {
        text_c(CX, cy - 6, &FONT_XS, "MUTED", tx);
    } else {
        itoa_u((uint32_t)proj.par[LAYER_LEVEL[l]], t);
        text_c(CX, cy - 11, &FONT_C, t, tx);
    }
    {
        int32_t w = text_w(&FONT_XS, LAYER_NAME[l]);
        cv_round(CX - w / 2 - 4, cy + r - 2, w + 8, 14, 4, K_BG);
        text_c(CX, cy + r - 2, &FONT_XS, LAYER_NAME[l], c);
    }
}

/* a nudge's card: a rounded panel in the middle, outlined amber (a nudge) or red (a shake), the layer and its move
 * and what changed; it fades out CARD_SHOW after */
static void draw_card(uint32_t now)
{
    const int32_t w = 196, h = 50, x = CX - w / 2, y = CY - 25;   /* (on the chord) */
    int f;
    uint16_t edge, hc, tc;
    if (!card_on(now))
        return;
    f = now < ui.card_until ? 16 : 16 - (int)((now - ui.card_until) * 16u / CARD_FADE);
    if (now - ui.card_t0 < 120u)                 /* (it comes in brighter, for a moment) */
        f = 16;
    edge = mix(K_BG, ui.card_col, f);
    hc = mix(K_BG, ui.card_col, f);
    tc = mix(K_BG, K_TEXT, f);
    cv_round(x - 2, y - 2, w + 4, h + 4, 6, edge);
    cv_round(x, y, w, h, 5, mix(K_BG, K_PANEL, f / 2));
    text_c(CX, y + 4, &FONT_B, ui.card_head, hc);
    text_c(CX, y + 28, &FONT_XS, ui.card_text, tc);
}

/* (0.5) a button's new page: its name, large, and its button's pages as dots, on the chord, for a moment (a card, which
 * says more, goes first) */
static void draw_flash(uint32_t now)
{
    const int32_t w = 212, h = 50, x = CX - w / 2, y = CY - 25;
    char t[16];
    int f, at = 0, n, j;
    uint16_t on;
    if (!flash_on(now) || card_on(now))
        return;
    f = now < ui.flash_until ? 16 : 16 - (int)((now - ui.flash_until) * 16u / FLASH_FADE);
    on = mix(K_BG, K_ACC, f);
    caps(t, VIEW_NAME[ui.view], sizeof t);
    cv_round(x, y, w, h, 5, mix(K_BG, K_PANEL, f));
    n = page_dots(ui.view, &at);
    if (text_w(&FONT_UL, t) <= w - 8)            /* (1.3: the uncial hand, as PERFORM's flash; all capitals, so it has them) */
        text_c(CX, y + (n ? -1 : 6), &FONT_UL, t, on);
    else if (text_w(&FONT_UM, t) <= w - 8)
        text_c(CX, y + (n ? 6 : 12), &FONT_UM, t, on);
    else if (text_w(&FONT_L, t) <= w - 8)
        text_c(CX, y + (n ? 0 : 8), &FONT_L, t, on);
    else
        text_c(CX, y + (n ? 6 : 13), &FONT_C, t, on);
    for (j = 0; j < n; j++)
        cv_round(CX - (n * 10 - 4) / 2 + j * 10, y + 38, 6, 6, 3, j == at ? on : mix(K_BG, K_DIM, f / 2));
}

/* (AISLING 1.8) the dial: a knob turning takes the main area until its row's help goes (ui.touch_until, 1.5 s after
 * the last turn): a big ring on the left, its needle on a dark blue hub; on the right the knob's name, its value
 * large, its range and which knob. A switch (its pips), Save and the CPU meter leave the page as it is: their row
 * says enough. Then the page comes back as it was (its hash, ui.sig[1], is the dial's meanwhile). */
static int dial_knob(void)
{
    int k, lo, hi;
    if (plat_ms() >= ui.touch_until || ui.touched < 0 || ui.touched > 3)
        return -1;
    if (ui.view == V_KEY || ui.view == V_CHORDS)   /* (their keyboards show the turn) */
        return -1;
#ifdef AISLING_FX
    if (en_pedal && ui.view == V_DUB)            /* (a pedal's own dials show it) */
        return -1;
#endif
    k = VIEW_KNOB[ui.view][ui.touched];
    if (k == K_NONE || k == K_SAVE || k == K_CPU)
        return -1;
    knob_range(k, &lo, &hi);
    return hi - lo < 10 ? -1 : k;
}

static void draw_dial(int k)
{
    const int32_t cx = 62, cy = 72, r = 54, rx = 177, rw = 106;
    int lo, hi;
    float f, a, d;
    char t[16], v[16], w[40], *q = w;
    const char *s;
    knob_range(k, &lo, &hi);
    f = fm_clampf((float)(knob_get(k) - lo) / (float)(hi - lo), 0.0f, 1.0f);
    arc_torc(cx, cy, r, 10.0f, f, K_LINE, K_ACC, K_BG, lo < 0);
    cv_disc(cx, cy, r - 17, K_PANEL);
    a = (0.375f + 0.75f * f) * FM_TWO_PI;
    for (d = 7.0f; d <= (float)(r - 24); d += 1.0f)    /* the needle, from the hub towards the value */
        disc((float)cx + 0.5f + fm_cosf(a) * d, (float)cy + 0.5f + fm_sinf(a) * d, 1.6f, K_TEXT);
    cv_disc(cx, cy, 4, K_TEXT);
    caps(t, KNOB_LABEL[ui.view][ui.touched], sizeof t);
    text_c(rx, 24, text_w(&FONT_B, t) <= rw ? &FONT_B : &FONT_XS, t, K_TEXT);
    knob_text(k, v);
    s = v + (v[0] == '+');                       /* (no plus: "1", as the row) */
    if (text_w(&FONT_L, s) <= rw)
        text_c(rx, 46, &FONT_L, s, K_ACC);
    else if (text_w(&FONT_M, s) <= rw)
        text_c(rx, 50, &FONT_M, s, K_ACC);
    else
        text_c(rx, 54, &FONT_B, s, K_ACC);
    if (k < P_NPARAMS) {                         /* its range, as the knob says its ends */
        char e[16];
        const char *m = "  TO  ";
        en_param_text(k, lo, e);
        caps(q, e, 16);
        while (*q)
            q++;
        while (*m)
            *q++ = *m++;
        en_param_text(k, hi, e);
        caps(q, e, 16);
        if (text_w(&FONT_XS, w) <= rw)
            text_c(rx, 86, &FONT_XS, w, K_DIM);
    }
    {
        char kn[8] = "KNOB 1";
        kn[5] = (char)('1' + ui.touched);
        text_c(rx, 104, &FONT_XS, kn, K_DIM);
    }
}

#define AISLING_AT "www.stephen8n.com"           /* (and the user's site, under it on the launch screen) */
#ifdef AISLING_FX
/* (AISLING FX-1) the main area: there are no voices to show, so the sound from the computer: whether it is coming, its
 * level left and right, and the stream's counts (packets in, takes that ran dry, packets lost, frames waiting), which
 * are how a stream that will not start is told from one that is not being sent */
static void draw_fx(uint32_t now)
{
    static const char *const ST[4] = {"NO COMPUTER", "NOTHING SENT YET", "OPEN, NO PACKETS", "PLAYING"};
    static const char *const HINT[4] = {"PLUG THE USB-C SOCKET INTO A COMPUTER", "PICK AISLING FX-1 AS ITS OUTPUT AND PLAY",
                                        "THE COMPUTER OPENED THE STREAM", "HOME: THE PEDAL. GLO: ALL THE PEDALS"};
    static const char *const CST[5] = {"", "NO SOUND CARD YET", "NOT A SOUND CARD", "TOO SLOW A DEVICE", "WAITING FOR SOUND"};
    static const char *const CHINT[5] = {"", "IT NEEDS POWER FROM A CHARGING SPLITTER", "NO INPUT ON IT THAT THIS CAN USE",
                                         "THIS IS NOT A SOUND CARD", "THE CARD IS FOUND, NO PACKETS YET"};
    const char *st, *hint;
    static const char *const LBL[4] = {"PACKETS ", "  GAPS ", "  LOST ", "  WAITING "};
    struct plat_fx s;
    uint32_t v[4];
    char t[64], cn[24], *q = t;
    int ch, k;
    plat_fx(&s);
    if (s.state > 3u)
        s.state = 3u;
    st = ST[s.state], hint = HINT[s.state];
    if (s.card && s.state != 3u)
        st = CST[s.card > 4u ? 4u : s.card], hint = CHINT[s.card > 4u ? 4u : s.card];
    else if (s.card && s.name[0])                /* (playing: the card, by its own name) */
        caps(cn, s.name, sizeof cn), hint = cn;
    cv_begin(240, MAIN_H, K_BG);
    cv_text(8, 2, &FONT_XS, s.card ? "CARD IN" : "USB IN", K_DIM);
    cv_text(232 - text_w(&FONT_XS, AISLING_BY), -2, &FONT_XS, AISLING_BY, K_DIM);
    cv_text(232 - text_w(&FONT_US, "FX-1"), 10, &FONT_US, "FX-1", K_ACC);
    triskele(232.0f - (float)text_w(&FONT_US, "FX-1") - 11.0f, 20.0f, 4.0f, 1.5f, 1.6f, 1.0f, K_EIRE);
    text_c(120, 36, s.state == 3u ? &FONT_C : &FONT_B, st, s.state == 3u ? K_EIRE : s.state == 2u ? K_EIRE_O : K_TEXT);
    for (ch = 0; ch < 2; ch++) {                 /* the level in, each side: a bar over 40 dB, red at full scale */
        const int32_t y = 66 + ch * 15;
        float l = en_fx_level[ch];
        int32_t w;
        l = l < 0.01f ? 0.0f : 1.0f + 0.2171f * fm_logf(l);          /* (20 log10 l / 40, + 1) */
        w = (int32_t)(l * 168.0f);
        cv_text(26, y - 3, &FONT_XS, ch ? "R" : "L", K_DIM);
        cv_round(40, y, 168, 9, 3, K_PANEL);
        if (w > 4)
            cv_round(40, y, w > 168 ? 168 : w, 9, 3, en_fx_level[ch] >= 0.99f ? K_FROST : K_EIRE);
    }
    v[0] = s.pkts, v[1] = s.dry, v[2] = s.lost, v[3] = s.fill;
    for (k = 0; k < 4; k++) {
        const char *a = LBL[k];
        while (*a)
            *q++ = *a++;
        itoa_u(v[k], q);
        while (*q)
            q++;
    }
    text_c(120, 100, &FONT_XS, t, s.dry || s.lost ? K_EIRE_O : K_DIM);
    if (s.odd) {
        char o[32] = "ODD PACKETS ";
        itoa_u(s.odd, o + 12);
        text_c(120, 114, &FONT_XS, o, K_FROST);
    } else
        text_c(120, 118, &FONT_XS, hint, K_DIM);
    draw_oct(now);
    draw_card(now);
    draw_flash(now);
    cv_blit(0, MAIN_Y);
}
#endif

#ifdef AISLING_FX
/* (AISLING FX-1) a pedal's face, in place of HOME's screen and its strip: four big dials, left to right as the four
 * knobs are, each with its marks lit up to its level; under them the level in and the wah's treadle, moving; then the
 * pedal's name and its picture */
#define PED_FACE (en_pedal && ui.view == V_DUB && !ui.perf)
#define PED_INK PED_S.ink
#define PED_HOT PED_S.hot                        /* the knob being turned */
#define PED_LIT PED_S.lit
#define PED_OFF PED_S.off
#define PED_TOP PED_S.top
#define PED_BOT PED_S.bot
#define PED_WALL 2                               /* how much of a tint its squares have, in 16 */
static uint16_t ped_col(uint32_t a, uint32_t b, int32_t k, int32_t x, int32_t y)   /* a -> b by k (0..256), at a pixel */
{
    static const uint8_t BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    const int32_t d = BAYER[(y & 3) << 2 | (x & 3)];
    int32_t re, g, bl;
    k = k < 0 ? 0 : k > 256 ? 256 : k;
    re = (int32_t)(a >> 16) * (256 - k) + (int32_t)(b >> 16) * k;           /* (8.8) */
    g = (int32_t)(a >> 8 & 255u) * (256 - k) + (int32_t)(b >> 8 & 255u) * k;
    bl = (int32_t)(a & 255u) * (256 - k) + (int32_t)(b & 255u) * k;
    re = (re * 31 / 255 + d * 16) >> 8, g = (g * 63 / 255 + d * 16) >> 8, bl = (bl * 31 / 255 + d * 16) >> 8;
    return (uint16_t)((re > 31 ? 31 : re) << 11 | (g > 63 ? 63 : g) << 5 | (bl > 31 ? 31 : bl));
}
static int32_t ped_in(int32_t s)                 /* how far in its rounded corners bring row s (0..208) */
{
    static const uint8_t IN[8] = {8, 5, 4, 3, 2, 1, 1, 0};
    const int32_t q = s < 208 - s ? s : 208 - s;
    return q < 0 ? 240 : q < 8 ? IN[q] : 0;
}
/* AISLING 1.14's wall, for a pedal: 16 x 16 squares of 15 pixels grown from its name, a tint of its own colours, faint
 * enough to read over */
static uint16_t ped_wall[16];
static void ped_wall_grow(void)
{
    static const uint8_t RULES[13] = {30, 45, 73, 86, 89, 105, 110, 124, 135, 137, 149, 150, 193};
    static int was;
    const char *s = PED_NAME[en_pedal];
    uint32_t seed = 0x811c9dc5u, x, y, lit, tries;
    if (was == en_pedal)
        return;
    was = en_pedal;
    for (; *s; s++)
        seed = (seed ^ (uint8_t)*s) * 0x01000193u;
    for (tries = 0; tries < 32u; tries++) {      /* (some seeds die out or fill up: the next that leaves a picture) */
        const uint32_t rule = RULES[(seed >> 16) % 13u];
        ped_wall[0] = (uint16_t)seed;
        for (lit = 0, y = 0; y < 16u; y++)
            for (x = 0; x < 16u; x++) {
                if (y) {
                    const uint32_t p = ped_wall[y - 1];
                    const uint32_t n = (p >> ((x + 15u) & 15u) & 1u) << 2 | (p >> x & 1u) << 1 | (p >> ((x + 1u) & 15u) & 1u);
                    if (!x)
                        ped_wall[y] = 0;
                    ped_wall[y] |= (uint16_t)((rule >> n & 1u) << x);
                }
                lit += ped_wall[y] >> x & 1u;
            }
        if (lit >= 70u && lit <= 170u)
            break;
        seed = (seed ^ seed >> 15) * 0x01000193u + 0x9E3779B9u;
    }
}
static void ped_panel(int32_t top)               /* the panel behind it all, light above, deeper below; the canvas's top on it */
{
    int32_t x, y, j;
    ped_wall_grow();
    for (y = 0; y < (int32_t)cv_h; y++) {
        const int32_t s = y + top, in = ped_in(s);
        const uint32_t row = ped_wall[(uint32_t)(s + MAIN_Y + 1) / 15u & 15u];
        uint16_t c[4], q[2][4];
        for (j = 0; j < 4; j++)
            c[j] = en_pedal != EN_SAT ? ped_col(PED_TOP, PED_BOT, s * 256 / 208, j, y)   /* (his goes by way of gold) */
                 : s < 112 ? ped_col(PED_TOP, 0xF6C13D, s * 256 / 112, j, y) : ped_col(0xF6C13D, PED_BOT, (s - 112) * 256 / 96, j, y);
        for (j = 0; j < 4; j++)                  /* (two tints, turn about) */
            q[0][j] = mix(c[j], en_pedal == EN_MOTH ? C_WHITE : PED_S.lit, PED_WALL), q[1][j] = mix(c[j], PED_S.well, PED_WALL);
        for (x = 3 + in; x < 237 - in; x++) {
            const uint32_t k = (uint32_t)x / 15u;
            cv_pset(x, y, s == 0 ? PED_S.edge : row >> k & 1u ? q[k & 1u][x & 3] : c[x & 3]);
        }
    }
}
static void ped_glow(int32_t cx, int32_t cy, float rx, float ry, uint16_t c, float a)   /* a soft patch, fading to nothing */
{
    int32_t x, y;
    for (y = -(int32_t)ry; y <= (int32_t)ry; y++)
        for (x = -(int32_t)rx; x <= (int32_t)rx && (uint32_t)(cy + y) < cv_h; x++) {
            const float dx = (float)x / rx, dy = (float)y / ry, d = 1.0f - dx * dx - dy * dy;
            if (d > 0.0f)
                px_blend(cx + x, cy + y, c, (uint32_t)(d * a * 16.0f + 0.5f));
        }
}
static void ped_ball(int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint32_t hi, uint32_t lo)   /* round, lit from the top left */
{
    const float ix = 1.0f / ((float)rx + 0.4f), iy = 1.0f / ((float)ry + 0.4f);
    int32_t x, y;
    for (y = -ry; y <= ry; y++)
        for (x = -rx; x <= rx && (uint32_t)(cy + y) < cv_h; x++) {
            const float dx = (float)x * ix, dy = (float)y * iy, d = dx * dx + dy * dy;
            const float lx = dx + 0.35f, ly = dy + 0.45f;
            if (d <= 1.0f)
                px_blend(cx + x, cy + y, ped_col(hi, lo, (int32_t)((lx * lx + ly * ly) * 118.0f), cx + x, cy + y),
                         (uint32_t)(fm_clampf((1.0f - d) * (float)ry * 0.5f + 0.25f, 0.0f, 1.0f) * 16.0f));
        }
}
static void ped_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)   /* a filled disc of any size, a root a row */
{
    int32_t y;
    for (y = -r; y <= r; y++) {
        const float w = fm_sqrtf(((float)r + 0.4f) * ((float)r + 0.4f) - (float)(y * y));
        const int32_t n = (int32_t)w;
        const uint32_t a = (uint32_t)((w - (float)n) * 16.0f);
        cv_rect(cx - n, cy + y, 2 * n + 1, 1, c);
        px_blend(cx - n - 1, cy + y, c, a);
        px_blend(cx + n + 1, cy + y, c, a);
    }
}
static void ped_ray(int32_t cx, int32_t cy, float v, float r0, float r1, float th, uint16_t c)
{                                                /* a stroke outwards at v (0..1) of a knob's sweep */
    const float a = (0.375f + 0.75f * v) * FM_TWO_PI, cs = fm_cosf(a), sn = fm_sinf(a);
    float d;
    for (d = r0; d <= r1; d += 0.8f)
        disc((float)cx + cs * d, (float)cy + sn * d, th, c);
}
static void ped_dial(int32_t cx, int32_t cy, float v, int centred, int hot, int types, int eye)
{
    const uint16_t on = hot ? PED_HOT : PED_LIT;
    int j;
    if (en_pedal == EN_LION)                     /* (his: a row of lamps for all four, as drawn) */
        types = 0;
    for (j = types ? 0 : 1; j <= types; j++) {               /* (a choice: a mark each, the chosen one lit) */
        const float m = (float)j / (float)types;
        const int lit = fm_fabsf(m - v) < 0.01f;
        ped_ray(cx, cy, m, 22.0f, 26.0f, lit ? 2.0f : 1.2f, lit ? on : PED_OFF);
    }
    for (j = types ? 11 : 0; j <= 10; j++) {     /* eleven marks: lit from the start (or the middle) to the level */
        const float m = (float)j * 0.1f;
        const int lit = centred ? (v < 0.499f ? m >= v - 0.01f && m <= 0.5f : v > 0.501f ? m <= v + 0.01f && m >= 0.5f : j == 5)
                                : v > 0.0f && m <= v + 0.01f;
        ped_ray(cx, cy, m, 22.0f, j % 5 ? 24.0f : 26.0f, lit ? 1.7f : 1.0f, lit ? on : PED_OFF);
    }
    if (eye) {                                   /* one of Man-Moth's: the moon in it is the pointer */
        const float a = (0.375f + 0.75f * v) * FM_TWO_PI;
        const int32_t gx = cx + (int32_t)(12.5f * fm_cosf(a) + 20.5f) - 20, gy = cy + (int32_t)(12.5f * fm_sinf(a) + 20.5f) - 20;
        ped_ball(cx, cy, 20, 20, 0xF4F4F8, 0x8A8A94);
        ped_ball(cx, cy, 19, 19, hot ? 0x6E6E7A : 0x3E3E48, 0x020204);
        ped_glow(gx, gy, 9.0f, 9.0f, C_WHITE, 0.5f);
        ped_ball(gx, gy, 4, 4, 0xFFFFFF, 0xF0F0F4);
        return;
    }
    if (en_pedal == EN_MOTH) {                   /* (black and white: a steel one) */
        ped_glow(cx + 1, cy + 5, 21.0f, 20.0f, C_BLACK, 0.9f);
        ped_ball(cx, cy, 18, 18, 0xB8B8C2, 0x4A4A54);
        ped_ball(cx, cy, 15, 15, 0xFFFFFF, hot ? 0xE8E8EE : 0xA2A2AE);
        ped_ray(cx, cy, v, 5.0f, 13.0f, 1.5f, C_BLACK);
        return;
    }
    if (en_pedal == EN_LION) {                   /* (black glass, its rim and its pointer lit) */
        disc((float)cx + 0.5f, (float)cy + 0.5f, 17.8f, hot ? on : RGB(127, 220, 245));
        disc((float)cx + 0.5f, (float)cy + 0.5f, 16.3f, RGB(16, 26, 56));
        ped_ray(cx, cy, v, 6.0f, 12.0f, 1.3f, hot ? on : C_WHITE);
        return;
    }
    ped_glow(cx + 1, cy + 5, 20.0f, 19.0f, PED_INK, 0.55f);                  /* (its shadow) */
    ped_ball(cx, cy, 18, 18, 0xF3EBDD, 0xC2CDBE);                            /* the skirt, then the cap */
    ped_ball(cx, cy, 15, 15, 0xFFFDF6, hot ? 0xF6C3AC : 0xE2E0CE);
    ped_ray(cx, cy, v, 5.0f, 13.0f, 1.5f, hot ? on : PED_INK);
}
static void ped_meter(int32_t x, const char *name, float v, uint16_t c)
{
    const int32_t x0 = x + 28, w = (int32_t)(fm_clampf(v, 0.0f, 1.0f) * 70.0f);
    const int32_t nw = text_w(&FONT_XS, name);
    cv_text(nw > 24 ? x + 23 - nw : x, 119, &FONT_XS, name, PED_INK);
    cv_round(x0, 123, 70, 8, 3, PED_S.well);
    cv_round(x0, 124, 70, 7, 3, PED_S.wel2);
    if (w > 4) {
        cv_round(x0, 123, w, 8, 3, c);
        if (en_pedal != EN_LION)
            cv_rect(x0 + 3, 124, w - 6, 2, mix(c, C_WHITE, 7));   /* (a shine along it) */
    }
}
static void ped_mothhead(void)                   /* Man-Moth's head, behind the two dials that are his eyes: fur, feelers, tongue */
{
    int32_t i, s;
    for (i = 0; i < 40; i++) {
        const float a = (float)i * (FM_TWO_PI / 40.0f), r = i & 1 ? 1.05f : 0.99f;
        disc(120.0f + 58.0f * r * fm_cosf(a), 47.0f + 31.0f * r * fm_sinf(a), 3.0f, RGB(30, 30, 36));
    }
    ped_ball(120, 47, 58, 31, 0xB4B4BE, 0x4C4C56);
    for (i = 0; i < 26; i++) {                   /* (tufts) */
        const float a = (float)i * 2.4f, r = 0.55f + 0.016f * (float)i, x = 120.0f + 54.0f * r * fm_cosf(a), y = 47.0f + 28.0f * r * fm_sinf(a);
        disc(x, y, 0.8f, RGB(206, 206, 214));
        disc(x + 1.0f, y + 1.6f, 0.8f, RGB(70, 70, 80));
    }
    for (s = -1; s <= 1; s += 2)
        for (i = 0; i <= 12; i++) {              /* feathered feelers, in the gap between the two names */
            const float x = 120.0f + (float)s * (1.5f + 0.028f * (float)(i * i)), y = 19.0f - 1.3f * (float)i;
            disc(x, y, 1.0f, C_WHITE);
            if (i > 3 && i & 1)
                disc(x + (float)s * 1.6f, y + 0.8f, 0.6f, RGB(200, 200, 208));
        }
    for (i = 0; i < 16; i++) {                   /* his tongue, curled */
        const float a = (float)i * 0.62f, r = 5.5f - 0.32f * (float)i;
        disc(120.0f + r * fm_cosf(a), 69.0f + r * fm_sinf(a), 0.9f, RGB(18, 18, 22));
    }
}
/* the knob being turned, the whole screen (until 1.5 s after the last turn, as AISLING's dial): the pedal's own knob,
 * large, its level or its choice in the middle of it. Drawn in the screen's three bands, each when what it shows
 * changes: band 0 the header's, 1 the main area, 2 the foot */
static int ped_big(uint32_t now)
{
    return PED_FACE && now < ui.touch_until && ui.touched >= 0 && ui.touched < 4 && !oct_ring_on(now) && !flash_on(now) && !card_on(now)
        && now >= ui.msg_until && !grid_up() && now >= ui.sel_until;
}
static void ped_bigray(int32_t cy, float v, float r0, float r1, float th, uint16_t c)
{
    const float a = (0.375f + 0.75f * v) * FM_TWO_PI, cs = fm_cosf(a), sn = fm_sinf(a);
    float d;
    for (d = r0; d <= r1; d += 1.0f)
        if ((float)cy + sn * d > -6.0f && (float)cy + sn * d < (float)cv_h + 6.0f)
            disc(120.5f + cs * d, (float)cy + 0.5f + sn * d, th, c);
}
static int ped_bigband(int b)                    /* 0: not showing, draw the usual */
{
    static const uint8_t Y[4] = {0, MAIN_Y, KNB_Y, 240};
    const uint32_t now = plat_ms();
    const int i = ui.touched, p = en_pedal;
    int ty, c, v, j, n;
    int32_t cy;
    uint32_t h;
    float f, a;
    char t[48];
    const felucca_font_t *fo;
    if (!ped_big(now))
        return 0;
    ty = i ? 0 : EN_PED_TYPES(p), c = EN_PED_MID(p, i), v = en_ped[i];
    h = hash(hash(0x42494721u, (uint32_t)p | (uint32_t)i << 8 | (uint32_t)b << 16), (uint32_t)v);
    if (h == ui.sig[b])
        return 1;
    ui.sig[b] = h;
    cy = 124 - Y[b];
    f = ty ? (float)v / (float)(ty - 1) : c ? (float)(v + 50) * 0.01f : (float)v * 0.01f;
    cv_begin(240, (uint32_t)(Y[b + 1] - Y[b]), K_BG);
    ped_panel(Y[b] - MAIN_Y - 1);
    n = ty ? ty - 1 : 20;
    for (j = 0; j <= n; j++) {                   /* its marks: lit as the small one's */
        const float m = (float)j / (float)n;
        const int lit = ty ? j == v : c ? (f < 0.499f ? m >= f - 0.01f && m <= 0.5f : f > 0.501f ? m <= f + 0.01f && m >= 0.5f : j == 10)
                                        : f > 0.0f && m <= f + 0.01f;
        ped_bigray(cy, m, 76.0f, ty || j % 5 == 0 ? 86.0f : 82.0f, lit ? 3.0f : 1.8f, lit ? PED_HOT : PED_OFF);
    }
    a = (0.375f + 0.75f * f) * FM_TWO_PI;
    if (p == EN_MOTH && (i == 1 || i == 2)) {    /* his eye, the moon in it */
        ped_ball(120, cy, 68, 68, 0xF4F4F8, 0x8A8A94);
        ped_ball(120, cy, 64, 64, 0x6E6E7A, 0x020204);
        ped_glow(120 + (int32_t)(48.0f * fm_cosf(a)), cy + (int32_t)(48.0f * fm_sinf(a)), 24.0f, 24.0f, C_WHITE, 0.5f);
        ped_ball(120 + (int32_t)(48.0f * fm_cosf(a)), cy + (int32_t)(48.0f * fm_sinf(a)), 11, 11, 0xFFFFFF, 0xF0F0F4);
    } else if (p == EN_LION) {
        ped_ball(120, cy, 68, 68, 0xB4F0FF, 0x3C9CC8);
        ped_ball(120, cy, 65, 65, 0x1C2C5C, 0x0A1230);
        ped_bigray(cy, f, 46.0f, 58.0f, 3.5f, PED_HOT);
    } else {
        ped_glow(123, cy + 12, 76.0f, 72.0f, p == EN_MOTH ? C_BLACK : PED_INK, 0.55f);
        ped_ball(120, cy, 68, 68, p == EN_MOTH ? 0xB8B8C2 : 0xF3EBDD, p == EN_MOTH ? 0x4A4A54 : 0xC2CDBE);
        ped_ball(120, cy, 61, 61, p == EN_MOTH ? 0xFFFFFF : 0xFFFDF6, p == EN_MOTH ? 0xB4B4BE : 0xE2E0CE);
        ped_bigray(cy, f, 43.0f, 54.0f, 3.5f, p == EN_MOTH ? C_BLACK : PED_HOT);
    }
    {
        const uint16_t ink = p == EN_LION || (p == EN_MOTH && (i == 1 || i == 2)) ? C_WHITE : p == EN_MOTH ? C_BLACK : RGB(28, 26, 36);
        if (c && !v && p == 1)
            t[0] = 'O', t[1] = 'F', t[2] = 'F', t[3] = 0;
        else if (ty)
            caps(t, (p == EN_MOTH ? MOTH_TYPE : p == EN_LION ? LION_VOICE : MOG_TRICK)[v < ty ? v : 0], sizeof t);
        else
            itoa_u((uint32_t)(v < 0 ? -v : v), t);
        fo = ty || t[0] == 'O' ? &FONT_UM : &FONT_L;
        if (text_w(fo, t) > 88)
            fo = &FONT_US;
        text_c(120, cy - (int32_t)fo->h / 2, fo, t, ink);
        if (c && v)
            text_c(120, cy + 20, &FONT_XS, p == 1 ? v < 0 ? "ROCK" : "PLUCK" : v < 0 ? "DARK" : "BRIGHT", ink);
    }
    caps(t, PED_LABEL[p][i], sizeof t);
    text_c(120, 3 - Y[b], &FONT_UM, t, p == EN_MOTH || p == EN_LION ? PED_INK : ped_col(PED_TOP, PED_TOP, 0, 0, 0)); /* (on the black above the panel) */
    caps(t, PED_HELP[p][i], sizeof t);
    text_c(120, 219 - Y[b], &FONT_XS, t, PED_INK);
    cv_blit(0, Y[b]);
    return 1;
}
static void lion_face(float oy, uint32_t trip, int roar);
static void newt_body(int32_t oy);
static void pyg_body(int32_t oy, int32_t live);
static void satyr_body(int32_t oy);
static uint32_t ped_trip, sat_t;                 /* the pictures' step; and the one both halves of the screen draw Satyr at */
static int ped_live;                             /* 0..8: how much the pedal's creature is at it, eased */
static void draw_ped(uint32_t now)
{
    const float l = fm_maxf(en_fx_level[0], en_fx_level[1]);
    const float in = l < 0.01f ? 0.0f : 1.0f + 0.2171f * fm_logf(l);   /* (over 40 dB, as the other screen's bars) */
    const int busy = oct_ring_on(now) || flash_on(now) || card_on(now);
    uint32_t h = hash(0x50454455u, (uint32_t)en_pedal | (uint32_t)K_BG << 8);
    int i;
    if (ped_bigband(1))
        return;
    h = hash(h, (uint32_t)K_EIRE | (uint32_t)K_TEXT << 16);
    sat_t = ped_trip;
    h = hash(h, en_pedal == EN_PYG ? (uint32_t)ped_live : en_pedal == EN_SAT ? sat_t : 0u);
    h = hash(h, (uint32_t)(int32_t)(fm_clampf(in, 0.0f, 1.0f) * 70.0f) | (uint32_t)(int32_t)(fm_clampf(en_ped_wah, 0.0f, 1.0f) * 70.0f) << 8
                    | (uint32_t)(l >= 0.99f) << 16 | (uint32_t)(now < ui.touch_until ? ui.touched + 1 : 0) << 17);
    for (i = 0; i < 4; i++)
        h = hash(h, (uint32_t)en_ped[i]);
    if (h == ui.sig[1] && !busy)
        return;
    ui.sig[1] = busy ? 0 : h;                    /* (once more after a message has gone) */
    cv_begin(240, MAIN_H, K_BG);
    ped_panel(-1);
    if (en_pedal == EN_MOTH) {
        ped_glow(192, 25 + KNB_Y - MAIN_Y, 45.0f, 40.0f, RGB(190, 190, 200), 0.75f);   /* (the top of his moon's light) */
        ped_mothhead();
    }
    for (i = 0; i < 4; i++) {
        const int32_t cx = 34 + i * 57 + (i > 1);
        const int hot = now < ui.touch_until && ui.touched == i, ty = i ? 0 : EN_PED_TYPES(en_pedal), c = EN_PED_MID(en_pedal, i), v = en_ped[i];
        char t[16];
        caps(t, PED_LABEL[en_pedal][i], sizeof t);
        text_c(cx, 5, &FONT_B, t, hot ? PED_HOT : PED_INK);
        ped_dial(cx, 49, ty ? (float)v / (float)(ty - 1) : c ? (float)(v + 50) * 0.01f : (float)v * 0.01f, c, hot, ty ? ty - 1 : 0,
                 en_pedal == EN_MOTH && (i == 1 || i == 2));
        if (c && !v && en_pedal == 1)
            t[0] = 'O', t[1] = 'F', t[2] = 'F', t[3] = 0;
        else
            itoa_u((uint32_t)(v < 0 ? -v : v), t);
        if (ty) {
            caps(t, (en_pedal == EN_MOTH ? MOTH_TYPE : en_pedal == EN_LION ? LION_VOICE : MOG_TRICK)[v < ty ? v : 0], sizeof t);
            text_c(cx, 80, &FONT_B, t, hot ? PED_HOT : PED_INK);
        } else
            text_c(cx, 76, &FONT_C, t, hot ? PED_HOT : PED_INK);
        if (c && v)                              /* (which way the wah goes, in a word: no minus sign to miss) */
            text_c(cx, 97, &FONT_XS, en_pedal == 1 ? v < 0 ? "ROCK" : "PLUCK" : v < 0 ? "DARK" : "BRIGHT", PED_INK);
    }
    ped_meter(14, "IN", in, l >= 0.99f ? PED_HOT : PED_S.in);
    if (en_pedal == 1)
        ped_meter(128, "WAH", en_ped[2] ? en_ped_wah : 0.0f, PED_S.in2);
    else if (en_pedal == EN_MOTH)
        ped_meter(128, "SWAY", en_ped_wah, PED_S.in2);
    else if (en_pedal == EN_PYG)
        ped_meter(122, "BITE", en_ped_wah, PED_S.in2);
    else if (en_pedal == EN_NEWT)
        ped_meter(128, "ECHO", en_ped_wah, PED_S.in2);
    else if (en_pedal == EN_LION)
        ped_meter(128, "ROAR", en_ped_wah, PED_S.in2);
    else if (en_pedal == EN_MOG)
        ped_meter(122, "SWAG", en_ped_wah, PED_S.in2);
    else if (en_pedal == EN_SAT)
        ped_meter(122, "RING", en_ped_wah, PED_S.in2);
    else
        ped_meter(122, "HOLD", en_ped_wah, PED_S.in2);
    if (en_pedal == EN_PYG)
        pyg_body(KNB_Y - MAIN_Y, ped_live);      /* (his head) */
    if (en_pedal == EN_SAT)
        satyr_body(KNB_Y - MAIN_Y);              /* (his horns) */
    if (en_pedal == EN_NEWT)
        newt_body(KNB_Y - MAIN_Y);                /* (his back) */
    if (en_pedal == EN_LION)
        lion_face((float)(KNB_Y - MAIN_Y), 0, 0);   /* (the tops of his ears) */
    draw_oct(now);
    draw_card(now);
    draw_flash(now);
    cv_blit(0, MAIN_Y);
}
/* a lens of the toad's glasses, in the hole of a letter (drawn first: the letter is its frame): a kaleidoscope, soft
 * colours melting into each other, folded eight ways about its middle; turn (0..11) slides them outwards */
static void ped_lens(int32_t cx, int32_t cy, int32_t turn)   /* turn 0..23, once round */
{
    static const uint32_t C[6] = {0xFF6F9C, 0xFFF3A6, 0x4CCFA6, 0xFFFFFF, 0x5AA6FF, 0xB57BFF};
    const float cs = fm_cosf((float)turn * (FM_TWO_PI / 24.0f)), sn = fm_sinf((float)turn * (FM_TWO_PI / 24.0f));
    int32_t x, y;
    for (y = -9; y <= 9; y++)
        for (x = -8; x <= 8; x++) {
            const float rx = (float)x * cs - (float)y * sn, ry = (float)x * sn + (float)y * cs;
            const float ax = fm_fabsf(rx), ay = fm_fabsf(ry), hi = ax > ay ? ax : ay, lo = ax > ay ? ay : ax;
            const float p = (hi > 0.0f ? 2.0f * lo / hi : 0.0f) + 0.30f * hi + (float)(24 - turn) * 0.5f;   /* (a star, turning and closing in) */
            const int32_t n = (int32_t)p;
            const float f = fm_clampf((p - (float)n - 0.5f) * 2.0f, 0.0f, 1.0f);    /* (bands, their edges soft) */
            if ((float)(x * x) * (1.0f / 68.0f) + (float)(y * y) * (1.0f / 85.0f) <= 1.0f)
                cv_pset(cx + x, cy + y, ped_col(C[n % 6], C[(n + 1) % 6], (int32_t)(f * 255.0f), cx + x, cy + y));
        }
    ped_glow(cx - 3, cy - 5, 2.5f, 2.0f, C_WHITE, 0.9f);                     /* (a shine on the glass) */
}
static void ped_toad(uint32_t trip)              /* Undertoad's: his name, and beside it the toad, up to its chin in the water */
{
    const int32_t cx = 197;
    int32_t x, i, f;
    ped_glow(cx, 30, 42.0f, 19.0f, PED_INK, 0.4f);
    for (i = 1; i >= 0; i--) {                   /* the head, an edge round it first: two eye bumps, wide cheeks */
        const uint32_t hi = i ? 0x5C9C74 : 0xE4FAB8, lo = i ? 0x3F7C66 : 0x8CD096;
        ped_ball(cx - 18, 15, 13 + i, 13 + i, hi, lo);
        ped_ball(cx + 18, 15, 13 + i, 13 + i, hi, lo);
        ped_ball(cx, 29, 34 + i, 15 + i, hi, lo);
    }
    ped_glow(cx - 25, 31, 7.0f, 3.5f, RGB(255, 146, 146), 0.9f);             /* (blushing) */
    ped_glow(cx + 25, 31, 7.0f, 3.5f, RGB(255, 146, 146), 0.9f);
    for (f = -1; f <= 1; f += 2) {               /* its glasses: a frame, a lens, a bridge */
        ped_ball(cx + 18 * f, 15, 10, 11, 0x0E2C28, 0x0E2C28);
        ped_lens(cx + 18 * f, 15, f < 0 ? (int32_t)trip : 23 - (int32_t)trip);   /* (one each way round) */
    }
    cv_rect(cx - 10, 14, 21, 2, PED_INK);
    for (i = 0; i < 15; i++)                     /* a far-off, wobbly smile */
        cv_rect(cx - 7 + i, 28 + (int32_t)("012233323332210"[i] - '0'), 1, 2, PED_INK);
    for (x = 3; x < 237; x++) {                  /* the water it sits in: clear at its edge, mist below */
        const float y = 40.0f + 2.0f * fm_sinf((float)x * 0.21f);
        for (i = (int32_t)y; i < 66; i++) {
            const int32_t in = ped_in(i + 143);
            if (x >= 3 + in && x < 237 - in)
                px_blend(x, i, RGB(176, 178, 232), (uint32_t)(14 - (i - (int32_t)y) * 9 / 28));
        }
        if (x > 3 && x < 236)
            disc((float)x, y, 0.9f, RGB(236, 232, 255));
    }
    for (f = -1; f <= 1; f += 2)                 /* two front feet, on the water: three toes each, webbed */
        for (i = 0; i <= 4; i++) {
            const float k = (float)i, fx = (float)(cx + 17 * f);
            disc(fx - k, 36.0f + 0.7f * k, 1.0f, RGB(63, 124, 102));
            disc(fx, 36.0f + k, 1.0f, RGB(63, 124, 102));
            disc(fx + k, 36.0f + 0.7f * k, 1.0f, RGB(63, 124, 102));
        }
    cv_text(11, 13, &FONT_UM, "UNDERTOAD", RGB(236, 250, 240));              /* (its shadow, light: it stands clear) */
    cv_text(9, 11, &FONT_UM, "UNDERTOAD", PED_INK);
    cv_text(10, 11, &FONT_UM, "UNDERTOAD", PED_INK);
}
static void ped_snail(uint32_t trip)             /* Snailmale's: his name, and he, dead serious, at speed on a skateboard, the
                                                  * shades on his eyestalks; shell, wheels, lines and clouds move while
                                                  * he carries something */
{
    static const uint8_t LINE[6][3] = {{35, 22, 58}, {39, 46, 62}, {43, 26, 44}, {9, 147, 9}, {17, 149, 7}, {25, 147, 9}};   /* y, x, length */
    const uint16_t skin = RGB(250, 206, 168), edge = RGB(150, 92, 108);
    const int32_t sx = 177, sy = 20, hx = 214, hy = 26;
    const float roll = (float)trip * (FM_TWO_PI / 12.0f);
    int32_t i, k;
    for (k = 0; k < 6; k++) {                    /* the lines of his speed, behind him */
        const int32_t x = LINE[k][1] - (k < 3 ? (int32_t)((trip * 2u + (uint32_t)k * 3u) % 12u) : (int32_t)((trip + (uint32_t)k) & 1u));
        cv_rect(x, LINE[k][0], LINE[k][2], 2, RGB(176, 104, 138));
    }
    for (k = 0; k < 3; k++) {                    /* .. and little clouds off his back wheel, smaller as they fall behind */
        const float u = (float)((trip + (uint32_t)k * 4u) % 12u) / 12.0f, r = 5.2f - 3.0f * u, x = 150.0f - 42.0f * u, y = 41.0f - 2.0f * u;
        for (i = 1; i >= 0; i--) {
            const uint16_t c = i ? RGB(196, 132, 160) : RGB(255, 250, 246);
            disc(x, y - 0.35f * r, r + (float)i, c);
            disc(x - 0.95f * r, y + 0.2f * r, 0.7f * r + (float)i, c);
            disc(x + 0.95f * r, y + 0.2f * r, 0.7f * r + (float)i, c);
        }
    }
    ped_glow(196, 47, 42.0f, 4.0f, PED_INK, 0.4f);                           /* (the board's shadow) */
    for (k = 1; k >= 0; k--) {                   /* the snail, an edge round him first: tail, neck, two stalks */
        const uint16_t c = k ? edge : skin;
        const float e = k ? 1.0f : 0.0f;
        for (i = 157; i <= 210; i++)
            disc((float)i, 34.0f - 0.04f * (float)(i - 157), 1.2f + 2.4f * fm_minf((float)(i - 157) * 0.05f, 1.0f) + e, c);
        for (i = 0; i <= 8; i++)
            disc(206.0f + (float)i, 32.0f - 0.7f * (float)i, 4.6f + e, c);
        for (i = 0; i <= 12; i++) {
            disc(210.5f - 0.35f * (float)i, 20.0f - (float)i, 1.5f + e, c);
            disc(217.5f + 0.35f * (float)i, 20.0f - (float)i, 1.5f + e, c);
        }
    }
    ped_ball(hx, hy, 11, 9, 0x965C6C, 0x965C6C);
    ped_ball(hx, hy, 10, 8, 0xFFE2C4, 0xF2B898);
    cv_rect(hx - 4, hy + 3, 9, 2, PED_INK);      /* a straight mouth, its ends down */
    cv_rect(hx - 5, hy + 4, 2, 2, PED_INK);
    cv_rect(hx + 4, hy + 4, 2, 2, PED_INK);
    for (k = 0; k < 2; k++) {                    /* the shades, on the stalks: two lenses, frowning, a slanting shine */
        for (i = 0; i < 12; i++) {               /* (i: from the outside in) */
            const int32_t x = k ? hx + 13 - i : hx - 13 + i, y0 = 3 + i / 3, y1 = 14 - (i == 0 || i == 11 ? 3 : i == 1 || i == 10 ? 1 : 0);
            cv_rect(x, y0, 1, y1 - y0, PED_INK);
        }
        for (i = 0; i < 4; i++)
            cv_rect((k ? hx + 8 : hx - 7) - i, 7 + i, 2, 1, RGB(214, 160, 238));
    }
    cv_rect(hx - 2, 7, 5, 2, PED_INK);           /* (the bridge) */
    ped_ball(sx, sy, 17, 16, 0x9C6690, 0x7C4C7C);                            /* the shell: its edge, then the ball */
    ped_ball(sx, sy, 16, 15, 0xFFD9E2, 0xB98AD8);
    for (i = 6; i < 98; i++) {                   /* its winding, drawn out from the middle */
        const float a = (float)i * 0.13f, r = 1.16f * a, th = a + roll;
        disc((float)sx + r * fm_cosf(th), (float)sy + 0.95f * r * fm_sinf(th), 1.1f, RGB(142, 92, 156));
    }
    ped_glow(sx - 6, sy - 7, 7.0f, 5.0f, C_WHITE, 0.7f);
    for (k = 1; k >= 0; k--)                     /* the board, just under him, kicked up at both ends */
        for (i = 160 - k; i <= 232 + k; i++) {
            const float u = i < 168 ? (float)(168 - i) : i > 224 ? (float)(i - 224) : 0.0f;
            disc((float)i, 39.0f - 0.06f * u * u + (k ? 0.0f : 0.4f), k ? 2.4f : 1.0f, k ? PED_INK : RGB(255, 190, 112));
        }
    for (k = 0; k < 2; k++) {                    /* two wheels, a spot on each to see them go round */
        const int32_t x = k ? 219 : 173;
        ped_ball(x, 44, 4, 4, 0x5A3A5E, 0x5A3A5E);
        ped_ball(x, 44, 3, 3, 0xD6FFF0, 0x7CCDBB);
        disc((float)x + 1.6f * fm_cosf(roll), 44.0f + 1.6f * fm_sinf(roll), 0.8f, PED_INK);
    }
    cv_text(12, 14, &FONT_UM, "SNAILMALE", RGB(226, 176, 180));              /* (its shadow) */
    cv_text(10, 12, &FONT_UM, "SNAILMALE", PED_INK);
    cv_text(11, 12, &FONT_UM, "SNAILMALE", PED_INK);                         /* (twice: bolder) */
}
static void moth_fly(int32_t x, int32_t y, uint32_t trip)   /* he, small, in his hat, his wings going */
{
    static const uint8_t W[4] = {9, 7, 4, 7};
    const int32_t w = W[trip & 3u];
    int32_t s, k;
    for (k = 1; k >= 0; k--)                     /* (a black edge first) */
        for (s = -1; s <= 1; s += 2) {
            ped_ball(x + s * (2 + w * 3 / 4), y + 5, w * 3 / 4 + k, 4 + k, k ? 0 : 0xD0D0D8, k ? 0 : 0x787884);
            ped_ball(x + s * (2 + w), y - 1, w + k, 5 + k, k ? 0 : 0xFFFFFF, k ? 0 : 0x9C9CA8);
        }
    for (s = -1; s <= 1; s += 2)
        if (w > 5)
            disc((float)(x + s * (3 + w)), (float)(y - 1), 1.6f, C_BLACK);
    ped_ball(x, y + 4, 3, 7, 0x3A3A44, 0x000000);
    ped_ball(x, y - 4, 4, 4, 0xFFFFFF, 0xC0C0CA);
    cv_rect(x - 3, y - 5, 2, 3, C_BLACK);
    cv_rect(x + 2, y - 5, 2, 3, C_BLACK);
    cv_rect(x - 5, y - 9, 11, 2, C_BLACK);       /* his hat */
    cv_round(x - 3, y - 13, 7, 6, 2, C_BLACK);
}
static void ped_moth(uint32_t trip)              /* Man-Moth's: his name, a city at night, and he going round and round the moon */
{
    static const uint8_t ROOF[10][3] = {{128, 12, 39}, {140, 8, 35}, {148, 13, 41}, {161, 9, 34}, {170, 13, 38}, {183, 9, 42}, {192, 12, 36},
                                        {204, 9, 40}, {213, 10, 32}, {223, 11, 37}};   /* x, w, top */
    const float a = (float)trip * (FM_TWO_PI / 24.0f), sn = fm_sinf(a);
    const int32_t mx = 192, my = 21, x = mx + (int32_t)(27.0f * fm_cosf(a) + 40.5f) - 40, y = my + 2 + (int32_t)(8.0f * sn + 20.5f) - 20;
    int32_t i, k;
    ped_glow(mx, my + 4, 45.0f, 40.0f, RGB(190, 190, 200), 0.75f);           /* the light round it, breathing */
    ped_glow(mx, my, 32.0f, 21.0f, C_WHITE, 0.75f + 0.2f * fm_cosf(a));
    if (sn < 0.0f)                               /* (behind it on the way back) */
        moth_fly(x, y, trip);
    ped_ball(mx, my, 18, 18, 0xFFFFFF, 0xD6D6DE);
    ped_glow(mx - 7, my - 6, 5.0f, 4.0f, RGB(150, 150, 162), 0.7f);
    ped_glow(mx + 7, my + 3, 4.0f, 4.0f, RGB(150, 150, 162), 0.7f);
    ped_glow(mx - 3, my + 9, 4.0f, 3.0f, RGB(150, 150, 162), 0.6f);
    for (k = 0; k < 10; k++) {                   /* the roofs, black, a window lit here and there, one going on and off */
        cv_rect(ROOF[k][0], ROOF[k][2], ROOF[k][1], 58 - ROOF[k][2], RGB(8, 8, 10));
        for (i = 0; i < 2; i++)
            if ((k * 3 + i) % 4 == 0 && (k != 4 || trip < 14u))
                cv_rect(ROOF[k][0] + 2 + 4 * i, ROOF[k][2] + 3, 2, 3, RGB(250, 250, 236));
    }
    cv_rect(164, 28, 1, 6, RGB(8, 8, 10));       /* (an aerial) */
    if (sn >= 0.0f)
        moth_fly(x, y, trip);
    cv_text(14, 14, &FONT_UM, "MAN-MOTH", C_BLACK);                          /* (its shadow) */
    cv_text(12, 12, &FONT_UM, "MAN-MOTH", PED_INK);
    cv_text(13, 12, &FONT_UM, "MAN-MOTH", PED_INK);
}
static uint32_t pyg_col(uint32_t a, uint32_t b, int32_t k)   /* marble a -> pink b, k 0..8 */
{
    uint32_t c = 0;
    int32_t s;
    for (s = 0; s < 24; s += 8) {
        const int32_t x = (int32_t)(a >> s & 255u), y = (int32_t)(b >> s & 255u);
        c |= (uint32_t)(x + (y - x) * k / 8) << s;
    }
    return c;
}
static void pyg_line(float x0, float y0, float x1, float y1, float r, uint16_t c)
{
    int32_t i;
    for (i = 0; i <= 14; i++)
        disc(x0 + (x1 - x0) * (float)i * (1.0f / 14.0f), y0 + (y1 - y0) * (float)i * (1.0f / 14.0f), r, c);
}
static void pyg_heart(float x, float y, float r, uint16_t c)
{
    int32_t i;
    disc(x - 0.7f * r, y, r, c);
    disc(x + 0.7f * r, y, r, c);
    for (i = 0; i < 5; i++)
        disc(x, y + 0.35f * r * (float)i, r * (1.1f - 0.22f * (float)i), c);
}
static const uint16_t STONE_COL[32] = {RGB(0, 0, 0), RGB(227, 231, 237), RGB(78, 90, 116), RGB(144, 153, 171), RGB(91, 139, 156), RGB(103, 117, 131), RGB(188, 197, 209), RGB(119, 130, 148), RGB(164, 172, 187), RGB(84, 114, 135), RGB(130, 140, 158), RGB(248, 250, 252), RGB(88, 102, 125), RGB(87, 178, 185), RGB(205, 213, 222), RGB(85, 157, 168), RGB(0, 0, 0), RGB(190, 200, 212), RGB(76, 88, 114), RGB(129, 139, 158), RGB(164, 172, 188), RGB(90, 116, 136), RGB(92, 139, 156), RGB(227, 232, 238), RGB(144, 153, 171), RGB(84, 98, 122), RGB(119, 130, 148), RGB(104, 115, 130), RGB(91, 157, 169), RGB(80, 113, 134), RGB(95, 106, 130), RGB(177, 186, 200)};
static const uint8_t STONE_PIC[2146] = {   /* as Stephen drew it: 74 by 58, a colour a nibble, 0 clear */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 15, 153, 208, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 15, 95, 0, 0, 0, 0, 0, 156, 58, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 156, 172, 192, 0, 0, 0, 9, 81, 30, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 15, 206, 17, 50, 240, 0, 0, 242, 238, 110, 95, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 9, 49, 102, 22, 47, 0, 0, 147, 22, 102, 116, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 9, 129, 102, 97, 130, 0, 0, 38, 230, 110, 84, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 9, 129, 102, 102, 23, 80, 0, 46, 102, 110, 47, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 4, 113, 102, 102, 230, 41, 156, 33, 102, 102, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 46, 230, 104, 82, 195, 136, 38, 30, 229, 64, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 154, 22, 162, 174, 17, 17, 82, 37, 162, 64, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 4, 41, 242, 103, 198, 17, 17, 17, 17, 104, 120, 201, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 245, 22, 196, 44, 225, 17, 17, 17, 17, 17, 17, 236, 64, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 72, 187, 108, 46, 17, 17, 17, 17, 17, 17, 17, 30, 47, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 70, 187, 18, 129, 17, 17, 17, 17, 17, 17, 17, 17, 50, 148, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 72, 187, 140, 17, 17, 17, 17, 17, 17, 17, 17, 26, 39, 55, 36, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 92, 92, 88, 187, 88, 17, 17, 17, 17, 17, 17, 166, 24, 92, 110, 238, 98, 240, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 206, 230, 204, 177, 46, 17, 17, 17, 118, 22, 113, 130, 194, 38, 238, 238, 227, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 94, 238, 101, 142, 33, 17, 17, 17, 130, 34, 49, 30, 99, 94, 227, 102, 134, 32, 0, 0, 0, 0, 0, 9, 157, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 38, 238, 230, 195, 193, 17, 17, 17, 30, 110, 17, 17, 23, 62, 226, 163, 46, 32, 0, 0, 0, 0, 0, 12, 67, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 67, 238, 238, 108, 193, 17, 17, 17, 17, 17, 17, 17, 23, 62, 236, 51, 46, 32, 0, 0, 0, 0, 0, 9, 164, 137, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 76, 204, 142, 238, 227, 33, 17, 17, 17, 17, 17, 17, 17, 26, 126, 230, 230, 134, 32, 0, 0, 0, 0, 0, 9, 91, 72, 208, 0, 0, 0, 0, 0, 0, 0, 0,
    4, 113, 24, 85, 142, 230, 46, 17, 17, 17, 17, 17, 17, 17, 22, 38, 238, 238, 231, 144, 0, 0, 0, 0, 0, 255, 6, 164, 53, 0, 0, 0, 0, 0, 0, 0, 0,
    5, 107, 187, 182, 202, 238, 88, 17, 17, 17, 17, 17, 17, 17, 17, 85, 238, 238, 50, 0, 0, 0, 0, 0, 0, 144, 0, 83, 75, 192, 0, 0, 0, 0, 0, 0, 0,
    4, 59, 187, 187, 19, 86, 60, 225, 17, 17, 17, 17, 17, 17, 17, 229, 202, 172, 47, 0, 0, 0, 0, 0, 9, 0, 0, 13, 68, 144, 0, 0, 0, 0, 0, 0, 0,
    0, 206, 187, 187, 187, 108, 140, 134, 225, 17, 17, 17, 17, 17, 17, 17, 162, 148, 0, 0, 0, 0, 0, 0, 5, 0, 0, 0, 228, 54, 0, 0, 0, 0, 0, 0, 0,
    0, 76, 204, 120, 235, 182, 202, 38, 102, 225, 17, 17, 17, 174, 17, 22, 196, 0, 0, 0, 0, 0, 0, 0, 144, 0, 0, 0, 88, 73, 0, 0, 0, 0, 0, 0, 0,
    4, 88, 102, 131, 92, 129, 236, 92, 230, 102, 110, 238, 238, 162, 90, 114, 32, 0, 0, 0, 0, 0, 0, 15, 64, 0, 0, 0, 14, 74, 192, 0, 0, 0, 0, 0, 0,
    2, 110, 238, 238, 230, 172, 54, 204, 198, 230, 102, 102, 102, 104, 167, 204, 0, 0, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 13, 72, 80, 0, 0, 0, 0, 0, 0,
    12, 110, 238, 102, 136, 102, 172, 165, 194, 174, 238, 102, 102, 230, 162, 204, 44, 148, 240, 0, 0, 0, 0, 159, 0, 0, 0, 0, 12, 52, 144, 0, 0, 0, 0, 0, 0,
    15, 198, 133, 197, 119, 82, 199, 204, 40, 114, 83, 136, 131, 194, 198, 17, 230, 138, 92, 44, 149, 79, 255, 144, 0, 0, 0, 0, 0, 180, 176, 0, 89, 149, 0, 0, 0,
    0, 252, 126, 187, 187, 187, 24, 194, 97, 30, 138, 92, 87, 35, 161, 17, 17, 17, 17, 22, 131, 167, 92, 34, 34, 34, 153, 153, 157, 148, 172, 9, 65, 20, 230, 0, 0,
    0, 245, 187, 187, 187, 187, 190, 38, 17, 17, 17, 17, 22, 195, 49, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 238, 17, 17, 27, 233, 166, 5, 17, 17, 26, 80, 0,
    0, 67, 187, 187, 187, 187, 183, 161, 17, 17, 17, 17, 24, 170, 129, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 119, 119, 114, 34, 150, 9, 17, 17, 17, 53, 0,
    0, 12, 27, 27, 187, 177, 130, 97, 17, 17, 17, 17, 26, 133, 97, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 119, 119, 114, 34, 41, 217, 152, 17, 17, 27, 192,
    0, 15, 197, 167, 138, 204, 156, 17, 17, 17, 17, 17, 21, 108, 97, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 119, 119, 114, 34, 41, 217, 152, 17, 17, 27, 96,
    0, 0, 4, 131, 79, 90, 199, 17, 17, 17, 17, 17, 18, 226, 56, 136, 102, 110, 17, 17, 17, 17, 17, 17, 17, 17, 119, 119, 114, 34, 150, 9, 17, 17, 17, 53, 0,
    0, 15, 0, 126, 84, 230, 170, 17, 17, 17, 17, 17, 226, 22, 170, 117, 92, 194, 34, 44, 197, 87, 122, 170, 51, 136, 68, 255, 27, 233, 166, 5, 17, 17, 26, 80, 0,
    0, 146, 41, 67, 227, 108, 119, 17, 17, 17, 17, 17, 108, 136, 110, 17, 17, 17, 17, 230, 131, 117, 194, 201, 73, 153, 221, 217, 157, 148, 172, 9, 65, 20, 229, 0, 0,
    4, 34, 44, 201, 174, 30, 133, 17, 17, 17, 17, 17, 24, 167, 82, 34, 197, 119, 85, 194, 41, 68, 255, 144, 0, 0, 0, 0, 12, 180, 224, 0, 217, 149, 0, 0, 0,
    2, 34, 39, 101, 196, 134, 197, 110, 17, 17, 17, 17, 17, 30, 104, 136, 127, 255, 255, 0, 0, 0, 0, 159, 0, 0, 0, 0, 6, 52, 144, 0, 0, 0, 0, 0, 0,
    66, 34, 38, 102, 114, 154, 92, 136, 134, 102, 238, 238, 102, 104, 136, 136, 144, 0, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 9, 72, 96, 0, 0, 0, 0, 0, 0,
    242, 34, 54, 102, 104, 204, 56, 136, 136, 136, 136, 136, 136, 136, 134, 98, 0, 0, 0, 0, 0, 0, 0, 4, 64, 0, 0, 0, 203, 75, 0, 0, 0, 0, 0, 0, 0,
    2, 131, 102, 102, 102, 102, 102, 167, 104, 136, 136, 136, 136, 102, 230, 36, 0, 0, 0, 0, 0, 0, 0, 0, 144, 0, 0, 0, 212, 77, 0, 0, 0, 0, 0, 0, 0,
    4, 40, 102, 102, 102, 102, 102, 103, 40, 230, 102, 102, 110, 17, 130, 80, 0, 0, 0, 0, 0, 0, 0, 0, 249, 0, 0, 12, 180, 188, 0, 0, 0, 0, 0, 0, 0,
    0, 242, 54, 102, 102, 102, 102, 102, 50, 86, 17, 17, 17, 101, 44, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 240, 0, 9, 68, 144, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 39, 102, 102, 102, 102, 102, 102, 114, 37, 170, 82, 42, 137, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 144, 0, 216, 78, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 9, 200, 102, 102, 102, 102, 99, 194, 204, 165, 122, 136, 137, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 68, 13, 52, 166, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 66, 88, 102, 104, 53, 41, 240, 2, 98, 34, 34, 57, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 218, 67, 208, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 4, 146, 34, 34, 201, 148, 68, 76, 130, 34, 34, 57, 68, 68, 68, 68, 68, 64, 0, 0, 0, 0, 9, 52, 137, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 9, 115, 58, 51, 51, 51, 51, 55, 117, 34, 37, 119, 51, 51, 51, 51, 55, 144, 0, 0, 0, 0, 12, 67, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 9, 97, 17, 17, 17, 17, 17, 30, 200, 102, 104, 46, 17, 17, 17, 17, 22, 144, 0, 0, 0, 0, 9, 157, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 9, 156, 204, 204, 204, 204, 204, 204, 204, 194, 115, 114, 204, 204, 204, 204, 204, 204, 201, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 252, 102, 102, 102, 102, 102, 102, 102, 102, 102, 58, 54, 102, 102, 102, 102, 102, 102, 102, 207, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 245, 187, 187, 187, 187, 187, 187, 187, 187, 187, 187, 187, 187, 187, 187, 187, 187, 187, 187, 95, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 245, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 95, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 12, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};
static const uint16_t PIG_COL[32] = {RGB(0, 0, 0), RGB(248, 180, 191), RGB(92, 81, 103), RGB(130, 151, 184), RGB(248, 247, 247), RGB(184, 118, 124), RGB(115, 45, 72), RGB(156, 217, 220), RGB(235, 143, 159), RGB(150, 78, 97), RGB(70, 148, 158), RGB(43, 44, 43), RGB(98, 111, 126), RGB(96, 154, 170), RGB(214, 226, 229), RGB(184, 179, 186), RGB(0, 0, 0), RGB(155, 78, 44), RGB(96, 153, 169), RGB(251, 183, 193), RGB(95, 104, 122), RGB(221, 39, 93), RGB(188, 132, 133), RGB(113, 44, 70), RGB(112, 70, 94), RGB(238, 147, 165), RGB(168, 72, 15), RGB(81, 88, 110), RGB(134, 55, 81), RGB(94, 123, 137), RGB(221, 142, 149), RGB(110, 121, 122)};
static const uint8_t PIG_PIC[2146] = {   /* as Stephen drew it: 74 by 58, a colour a nibble, 0 clear */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 12, 34, 208, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 12, 205, 0, 0, 0, 0, 0, 38, 89, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 38, 150, 45, 0, 0, 0, 2, 145, 17, 109, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 12, 104, 17, 86, 192, 0, 0, 214, 24, 136, 156, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 2, 81, 136, 24, 109, 0, 0, 37, 24, 136, 156, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 2, 81, 136, 129, 86, 0, 0, 104, 136, 136, 156, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 2, 81, 136, 136, 25, 192, 0, 104, 136, 129, 109, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 12, 145, 136, 136, 24, 98, 38, 97, 136, 136, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 13, 97, 136, 136, 150, 149, 85, 104, 17, 25, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 41, 24, 150, 152, 17, 17, 150, 105, 150, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 12, 98, 214, 137, 104, 17, 17, 17, 17, 133, 149, 98, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 217, 79, 108, 102, 17, 17, 17, 17, 17, 133, 85, 86, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 207, 68, 246, 104, 17, 24, 88, 129, 17, 89, 153, 152, 108, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 207, 68, 70, 81, 17, 24, 150, 102, 97, 25, 149, 17, 86, 44, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 208, 207, 68, 249, 17, 17, 17, 25, 153, 129, 158, 229, 89, 105, 153, 108, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 194, 150, 197, 68, 149, 17, 17, 17, 158, 227, 145, 148, 187, 102, 136, 136, 86, 208, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 110, 239, 105, 68, 104, 17, 17, 17, 148, 43, 33, 148, 43, 104, 136, 136, 133, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 46, 238, 233, 94, 97, 17, 17, 17, 158, 203, 145, 137, 153, 152, 137, 136, 88, 96, 0, 0, 0, 0, 0, 2, 120, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 110, 238, 238, 149, 97, 17, 17, 17, 25, 153, 129, 17, 25, 152, 134, 153, 104, 109, 0, 0, 0, 0, 0, 6, 161, 128, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 195, 238, 238, 230, 97, 17, 17, 17, 17, 17, 17, 17, 25, 88, 134, 89, 104, 109, 0, 0, 0, 0, 0, 2, 26, 23, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 198, 102, 254, 238, 229, 97, 17, 17, 17, 136, 129, 17, 17, 25, 152, 136, 136, 88, 96, 0, 0, 0, 0, 0, 14, 65, 161, 128, 0, 0, 0, 0, 0, 0, 0, 0,
    12, 158, 239, 153, 254, 238, 104, 17, 17, 24, 136, 136, 17, 17, 24, 104, 136, 136, 137, 32, 0, 0, 0, 0, 0, 119, 4, 26, 20, 0, 0, 0, 0, 0, 0, 0, 0,
    2, 244, 68, 79, 153, 238, 149, 17, 17, 24, 136, 136, 129, 17, 17, 153, 136, 136, 150, 0, 0, 0, 0, 0, 0, 224, 0, 65, 161, 208, 0, 0, 0, 0, 0, 0, 0,
    12, 84, 68, 68, 69, 158, 246, 129, 17, 24, 136, 136, 17, 17, 17, 25, 105, 150, 109, 0, 0, 0, 0, 0, 14, 112, 0, 8, 170, 112, 0, 0, 0, 0, 0, 0, 0,
    0, 110, 68, 68, 68, 246, 246, 88, 129, 17, 136, 129, 17, 17, 17, 17, 150, 44, 0, 0, 0, 0, 0, 0, 14, 0, 0, 2, 202, 29, 0, 0, 0, 0, 0, 0, 0,
    0, 198, 153, 149, 228, 79, 101, 104, 136, 129, 17, 17, 17, 152, 17, 24, 108, 0, 0, 0, 0, 0, 0, 0, 224, 0, 0, 0, 65, 167, 0, 0, 0, 0, 0, 0, 0,
    12, 159, 238, 245, 150, 84, 230, 150, 136, 136, 136, 129, 17, 150, 153, 150, 96, 0, 0, 0, 0, 0, 0, 7, 112, 0, 0, 0, 33, 161, 32, 0, 0, 0, 0, 0, 0,
    6, 238, 238, 238, 238, 86, 95, 150, 104, 136, 136, 136, 136, 136, 153, 98, 0, 0, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 8, 161, 64, 0, 0, 0, 0, 0, 0,
    6, 238, 238, 239, 255, 254, 89, 89, 102, 152, 24, 136, 136, 136, 150, 102, 98, 44, 205, 0, 0, 0, 0, 224, 0, 0, 0, 0, 13, 26, 112, 0, 0, 0, 0, 0, 0,
    12, 46, 249, 105, 153, 150, 153, 102, 101, 150, 149, 85, 85, 102, 104, 17, 24, 89, 150, 102, 44, 204, 211, 240, 0, 0, 0, 0, 0, 26, 16, 2, 135, 120, 32, 0, 0,
    0, 198, 158, 68, 68, 68, 239, 102, 129, 24, 89, 150, 153, 101, 145, 17, 17, 17, 17, 24, 85, 153, 150, 102, 102, 102, 119, 119, 120, 122, 18, 7, 85, 85, 116, 0, 0,
    0, 217, 68, 68, 68, 68, 78, 104, 17, 17, 17, 17, 24, 149, 81, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 136, 153, 153, 236, 199, 29, 12, 85, 85, 92, 128, 0,
    0, 197, 68, 68, 68, 68, 73, 145, 17, 17, 17, 17, 21, 153, 81, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 51, 51, 55, 119, 116, 7, 85, 85, 85, 200, 0,
    0, 6, 228, 68, 68, 78, 86, 129, 17, 17, 17, 17, 25, 89, 129, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 51, 51, 55, 119, 119, 135, 124, 85, 85, 92, 240,
    0, 12, 105, 153, 89, 38, 38, 17, 17, 17, 17, 17, 25, 134, 129, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 51, 51, 55, 119, 119, 135, 124, 85, 85, 92, 208,
    0, 0, 12, 85, 204, 41, 153, 17, 17, 17, 17, 17, 22, 134, 85, 85, 136, 136, 17, 17, 17, 17, 17, 17, 17, 17, 51, 51, 55, 119, 116, 7, 85, 85, 85, 200, 0,
    0, 13, 0, 152, 44, 136, 153, 17, 17, 17, 17, 17, 134, 24, 153, 153, 150, 102, 102, 102, 105, 153, 153, 153, 85, 85, 102, 238, 236, 199, 29, 44, 85, 85, 92, 128, 0,
    0, 38, 98, 197, 133, 130, 153, 17, 17, 17, 17, 17, 134, 85, 136, 17, 17, 17, 17, 136, 85, 153, 102, 108, 204, 34, 136, 136, 120, 122, 18, 7, 85, 85, 116, 0, 0,
    12, 102, 102, 98, 152, 24, 82, 17, 17, 17, 17, 17, 21, 153, 150, 102, 105, 153, 153, 102, 98, 204, 208, 224, 0, 0, 0, 0, 2, 26, 192, 2, 135, 120, 32, 0, 0,
    6, 102, 105, 137, 44, 88, 98, 63, 17, 17, 17, 17, 17, 31, 243, 51, 204, 204, 205, 208, 0, 0, 0, 231, 0, 0, 0, 0, 4, 26, 128, 0, 0, 0, 0, 0, 0,
    198, 102, 104, 136, 150, 41, 146, 51, 51, 255, 255, 255, 243, 51, 51, 51, 32, 0, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 7, 161, 64, 0, 0, 0, 0, 0, 0,
    198, 102, 88, 136, 133, 102, 85, 51, 51, 51, 51, 51, 51, 51, 51, 246, 208, 0, 0, 0, 0, 0, 0, 7, 112, 0, 0, 0, 33, 161, 32, 0, 0, 0, 0, 0, 0,
    6, 85, 136, 136, 136, 136, 136, 156, 51, 51, 51, 51, 51, 63, 248, 108, 0, 0, 0, 0, 0, 0, 0, 0, 224, 0, 0, 0, 138, 168, 0, 0, 0, 0, 0, 0, 0,
    12, 101, 136, 136, 136, 136, 136, 137, 101, 255, 255, 255, 255, 17, 86, 192, 0, 0, 0, 0, 0, 0, 0, 0, 126, 0, 0, 13, 26, 29, 0, 0, 0, 0, 0, 0, 0,
    0, 198, 88, 136, 136, 136, 136, 136, 86, 152, 17, 17, 17, 137, 102, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14, 0, 0, 7, 170, 128, 0, 0, 0, 0, 0, 0, 0,
    0, 13, 105, 136, 136, 136, 136, 136, 136, 150, 105, 153, 150, 105, 82, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 224, 0, 129, 172, 32, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 2, 104, 136, 136, 136, 136, 133, 102, 38, 153, 153, 85, 82, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 119, 11, 26, 20, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 198, 149, 136, 136, 89, 98, 192, 6, 134, 102, 102, 82, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14, 129, 161, 128, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 10, 38, 102, 102, 34, 202, 170, 162, 86, 102, 102, 82, 170, 170, 170, 170, 170, 160, 0, 0, 0, 0, 2, 26, 24, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 12, 195, 51, 51, 51, 51, 51, 60, 153, 102, 105, 156, 51, 51, 51, 51, 60, 192, 0, 0, 0, 0, 6, 161, 128, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 12, 254, 238, 238, 238, 238, 238, 238, 101, 136, 133, 110, 238, 238, 238, 238, 239, 192, 0, 0, 0, 0, 2, 120, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 12, 204, 204, 204, 204, 204, 204, 204, 204, 38, 149, 150, 44, 204, 204, 204, 204, 204, 204, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 220, 255, 255, 255, 255, 255, 255, 255, 255, 255, 89, 95, 255, 255, 255, 255, 255, 255, 255, 205, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 220, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 205, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 172, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 205, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 2, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};
static void pyg_body(int32_t oy, int32_t live)    /* the statue, or the pig he is when played: he comes to life from the trotter up, live 0..8 */
{
    int32_t x, y;
    for (y = 0; y < 58; y++)
        for (x = 0; x < 74; x++) {
            const int warm = (57 - y) * 8 + ((x * 5 + y * 3) & 7) * 2 < live * 60;
            const uint32_t b = (warm ? PIG_PIC : STONE_PIC)[y * 37 + (x >> 1)], i = x & 1 ? b & 15u : b >> 4;
            if (i)
                px_blend(156 + x, y - 11 + oy, (warm ? PIG_COL : STONE_COL)[i + (x >= 52 ? 16u : 0u)], 16u);
        }
}
static void ped_pyg(uint32_t trip, int32_t live)  /* Pygmalion's (Stephen's drawing): his name, and a pig as Cupid, in marble until somebody plays */
{
    int32_t i;
    pyg_body(0, live);
    if (live > 6)
        for (i = 0; i < 2; i++) {                /* hearts, off the arrow */
            const float u = (float)(trip & 3u), x = (i ? 226.0f : 222.5f) + 1.3f * u, y = (i ? 17.0f : 9.0f) - 1.6f * u, r = (i ? 1.5f : 1.1f) + (u > 0.0f && u < 3.0f ? 0.3f : 0.0f);
            disc(x - 0.8f * r, y, r, RGB(255, 128, 156)), disc(x + 0.8f * r, y, r, RGB(255, 128, 156));
            pyg_line(x, y + 0.6f * r, x, y + 1.7f * r, 0.7f * r, RGB(255, 128, 156));
        }
    if (live == 8 && (trip & 7u) == 5u)          /* (a gleam down the bow) */
        for (i = 0; i < 7; i++) {
            const float v = ((float)i - 3.0f) / 3.0f;
            disc(217.0f - 7.0f * v * v, 24.0f + 14.0f * v, 0.9f, RGB(255, 206, 130));
        }
    cv_text(10, 14, &FONT_UM, "PYGMALION", RGB(255, 255, 255));
    cv_text(8, 12, &FONT_UM, "PYGMALION", PED_INK);
    cv_text(9, 12, &FONT_UM, "PYGMALION", PED_INK);
}
static void newt_desert(void)                    /* where he stands: two dunes, the near one rippled, and a cactus */
{
    int32_t x, y;
    for (x = 3; x < 237; x++) {
        const float u = (float)x;
        const int32_t far = (int32_t)(36.5f + 3.5f * fm_sinf(u * 0.030f + 2.2f)), near = (int32_t)(46.5f + 4.5f * fm_sinf(u * 0.022f + 5.2f));
        for (y = far; y < (int32_t)cv_h; y++) {
            const int32_t in = ped_in(y + 143);
            if (x < 3 + in || x >= 237 - in)
                continue;
            if (y < near)
                cv_pset(x, y, y == far ? RGB(255, 238, 190) : ped_col(0xF6D69A, 0xE2B06A, (y - far) * 20, x, y));
            else if (y == near)
                cv_pset(x, y, RGB(255, 232, 176));
            else {                               /* (ripples, bent with the dune) */
                const int32_t w = y * 2 + (int32_t)(3.0f * fm_sinf(u * 0.085f + (float)y * 0.25f));
                cv_pset(x, y, ped_col((w & 7) < 2 ? 0xDDA65C : 0xEEC07C, 0xD69A50, (y - near) * 12, x, y));
            }
        }
    }
    ped_glow(18, 54, 9.0f, 2.6f, RGB(150, 96, 44), 0.7f);   /* a round one, in flower */
    disc(14.0f, 49.0f, 6.4f, RGB(36, 70, 40));
    ped_ball(14, 49, 5, 5, 0xA4CE80, 0x4E8A4C);
    for (x = -1; x <= 1; x++)
        pyg_line(14.0f + 2.2f * (float)x, 46.0f, 14.0f + 3.0f * (float)x, 52.5f, 0.4f, RGB(64, 112, 62));
    disc(12.2f, 43.0f, 1.6f, RGB(232, 84, 120)), disc(15.8f, 43.0f, 1.6f, RGB(232, 84, 120)), disc(14.0f, 41.8f, 1.6f, RGB(250, 132, 152));
}
static const uint16_t NEWT_COL[32] = {0, RGB(33, 140, 130), RGB(245, 239, 217), RGB(147, 180, 160), RGB(30, 31, 26), RGB(115, 118, 94), RGB(23, 72, 70), RGB(192, 217, 198), RGB(82, 158, 138), RGB(74, 97, 82), RGB(139, 150, 120), RGB(85, 60, 38), RGB(23, 102, 96), RGB(195, 190, 161), RGB(60, 77, 64), RGB(101, 184, 163), RGB(0, 0, 0), RGB(230, 105, 49), RGB(249, 242, 224), RGB(72, 48, 27), RGB(188, 174, 137), RGB(119, 95, 65), RGB(238, 210, 159), RGB(233, 105, 115), RGB(237, 166, 130), RGB(148, 127, 94), RGB(95, 67, 44), RGB(208, 176, 116), RGB(226, 196, 140), RGB(206, 196, 174), RGB(175, 150, 108), RGB(246, 218, 201)};
static const uint8_t NEWT_PIC[2688] = {   /* Newtral as Stephen drew him, his own tape: 96 by 56, a colour a nibble, 0 clear; the N has its own fifteen */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 170, 85, 153, 153, 238, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 110, 153, 153, 149, 90, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 150, 102, 204, 204, 204, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 28, 204, 204, 198, 102, 149, 160, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 10, 150, 204, 193, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 28, 198, 101, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 5, 108, 193, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 28, 105, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 108, 17, 17, 17, 17, 17, 17, 17, 17, 17, 255, 17, 17, 24, 241, 17, 17, 31, 129, 17, 17, 255, 17, 17, 17, 241, 17, 17, 17, 17, 17, 17, 28, 105, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 86, 17, 17, 17, 17, 17, 23, 241, 17, 17, 17, 119, 17, 17, 19, 120, 17, 17, 135, 49, 17, 17, 119, 17, 17, 31, 127, 17, 17, 17, 24, 17, 17, 17, 28, 96, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 9, 193, 17, 17, 241, 17, 17, 23, 49, 17, 17, 17, 136, 17, 17, 17, 241, 17, 17, 31, 17, 17, 17, 136, 17, 17, 17, 241, 17, 17, 17, 135, 49, 17, 17, 17, 198, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 156, 17, 17, 24, 115, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 31, 129, 17, 17, 17, 17, 106, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 9, 193, 17, 17, 17, 248, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 22, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 92, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 19, 113, 17, 17, 96, 0, 0, 0, 0,
    0, 0, 0, 0, 97, 17, 17, 17, 17, 17, 17, 28, 204, 198, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 204, 193, 17, 17, 17, 31, 113, 17, 17, 206, 0, 0, 0, 0,
    0, 0, 0, 6, 17, 17, 115, 17, 17, 17, 198, 105, 90, 61, 208, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 10, 221, 58, 89, 102, 193, 17, 17, 17, 17, 17, 28, 80, 0, 0, 0,
    0, 0, 0, 92, 17, 17, 63, 17, 17, 198, 160, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 86, 193, 17, 17, 17, 17, 17, 96, 0, 0, 0,
    0, 0, 0, 97, 17, 17, 17, 17, 22, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 156, 17, 17, 17, 17, 17, 201, 0, 0, 0,
    0, 0, 5, 193, 17, 17, 17, 17, 99, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 193, 17, 17, 241, 17, 22, 0, 0, 0,
    0, 0, 6, 17, 17, 17, 17, 22, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 156, 17, 24, 115, 17, 28, 80, 0, 0,
    0, 0, 6, 17, 17, 17, 17, 106, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14, 193, 17, 248, 17, 17, 224, 0, 0,
    0, 0, 92, 17, 243, 17, 28, 224, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 97, 17, 17, 17, 17, 96, 0, 0,
    0, 0, 145, 17, 55, 17, 22, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 11, 149, 155, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 156, 17, 17, 17, 17, 202, 0, 0,
    0, 0, 97, 17, 17, 17, 22, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 170, 158, 154, 164, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 60, 17, 17, 17, 17, 197, 0, 0,
    0, 0, 97, 17, 17, 17, 201, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 67, 66, 34, 34, 67, 64, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 17, 17, 17, 17, 25, 0, 0,
    0, 0, 97, 17, 17, 17, 106, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 52, 248, 242, 40, 244, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14, 17, 17, 241, 17, 22, 0, 0,
    0, 0, 193, 17, 17, 17, 109, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 82, 97, 18, 241, 130, 89, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 193, 24, 115, 17, 22, 0, 0,
    0, 0, 193, 17, 17, 17, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 66, 97, 24, 241, 130, 74, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 193, 17, 248, 17, 22, 0, 0,
    0, 0, 97, 24, 49, 17, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 10, 210, 97, 113, 193, 130, 211, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 193, 17, 17, 17, 22, 0, 0,
    0, 0, 97, 31, 127, 17, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 10, 210, 97, 103, 17, 130, 218, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14, 17, 17, 17, 17, 22, 0, 0,
    0, 0, 97, 17, 129, 17, 197, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 162, 97, 102, 17, 130, 229, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 17, 17, 17, 17, 25, 0, 0,
    0, 0, 225, 17, 17, 17, 206, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 11, 50, 97, 98, 129, 194, 174, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 60, 17, 17, 17, 17, 197, 0, 0,
    0, 0, 92, 17, 17, 17, 22, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 85, 34, 34, 34, 37, 86, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 156, 17, 24, 17, 17, 202, 0, 0,
    0, 0, 6, 17, 17, 17, 22, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 164, 34, 45, 170, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 97, 17, 247, 241, 17, 96, 0, 0,
    0, 0, 6, 17, 17, 17, 28, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 234, 51, 58, 156, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 193, 17, 19, 129, 17, 224, 0, 0,
    0, 0, 5, 193, 17, 63, 17, 110, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 187, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 236, 17, 17, 17, 17, 28, 80, 0, 0,
    0, 0, 0, 97, 24, 127, 17, 22, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14, 193, 17, 17, 17, 17, 22, 0, 0, 0,
    0, 0, 0, 156, 17, 17, 17, 28, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 108, 17, 17, 17, 17, 17, 22, 0, 0, 0,
    0, 0, 0, 166, 17, 17, 17, 17, 102, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 10, 170, 163, 51, 86, 17, 17, 24, 17, 17, 17, 28, 224, 0, 0,
    0, 0, 0, 97, 17, 17, 17, 17, 28, 102, 229, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 102, 102, 108, 204, 204, 204, 193, 17, 17, 247, 241, 17, 17, 17, 206, 0, 0,
    0, 0, 9, 193, 17, 17, 17, 17, 17, 17, 198, 102, 110, 224, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 102, 198, 204, 102, 17, 17, 17, 17, 17, 17, 19, 129, 17, 17, 17, 28, 144, 0,
    0, 0, 92, 17, 17, 17, 17, 17, 17, 17, 17, 17, 204, 198, 102, 149, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 108, 17, 108, 204, 204, 193, 17, 17, 17, 17, 17, 17, 17, 28, 17, 17, 17, 96, 0,
    0, 0, 97, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 28, 198, 102, 144, 0, 0, 0, 0, 0, 0, 0, 0, 5, 108, 17, 17, 108, 108, 198, 97, 17, 17, 17, 17, 17, 17, 17, 198, 97, 17, 17, 22, 0,
    0, 9, 193, 17, 17, 102, 193, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 204, 102, 149, 0, 0, 0, 0, 0, 0, 156, 17, 17, 17, 105, 68, 58, 193, 17, 17, 17, 17, 17, 17, 28, 96, 92, 17, 17, 28, 80,
    0, 6, 17, 17, 28, 80, 150, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 204, 102, 105, 80, 0, 0, 5, 193, 17, 17, 17, 201, 75, 41, 193, 17, 17, 17, 17, 17, 17, 198, 0, 9, 193, 17, 17, 96,
    0, 172, 17, 17, 22, 0, 10, 230, 193, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 28, 204, 102, 229, 6, 17, 17, 17, 17, 28, 154, 204, 17, 17, 17, 17, 17, 17, 28, 105, 0, 0, 97, 17, 17, 96,
    0, 92, 17, 17, 202, 0, 0, 0, 94, 102, 204, 193, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 28, 230, 17, 17, 17, 17, 17, 204, 17, 17, 17, 17, 17, 17, 28, 102, 198, 0, 0, 12, 17, 17, 192,
    0, 92, 17, 17, 96, 0, 0, 0, 0, 0, 165, 150, 102, 102, 108, 204, 204, 193, 17, 17, 17, 17, 17, 17, 17, 204, 230, 17, 204, 204, 193, 17, 17, 17, 17, 17, 17, 17, 28, 102, 204, 198, 0, 0, 92, 17, 17, 96,
    0, 12, 17, 17, 202, 0, 0, 0, 0, 0, 0, 14, 204, 204, 198, 160, 85, 153, 238, 102, 102, 102, 238, 238, 153, 153, 9, 193, 204, 204, 204, 102, 17, 17, 17, 17, 17, 17, 198, 108, 204, 198, 160, 0, 97, 17, 17, 96,
    0, 6, 17, 17, 206, 0, 0, 0, 0, 0, 0, 6, 204, 204, 198, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 108, 17, 17, 17, 17, 17, 17, 17, 17, 17, 198, 150, 204, 204, 198, 160, 5, 193, 17, 28, 144,
    0, 6, 17, 17, 22, 0, 0, 0, 0, 5, 144, 236, 204, 204, 201, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 102, 204, 193, 17, 17, 17, 17, 17, 198, 101, 236, 204, 204, 198, 102, 150, 17, 17, 22, 0,
    0, 92, 17, 17, 28, 224, 0, 0, 0, 166, 198, 108, 204, 204, 99, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 218, 89, 102, 108, 204, 198, 110, 230, 198, 108, 204, 204, 102, 17, 204, 17, 17, 201, 0,
    0, 92, 17, 17, 17, 96, 0, 0, 0, 86, 204, 204, 204, 198, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 51, 13, 0, 92, 204, 204, 204, 204, 230, 17, 17, 17, 17, 109, 0,
    0, 86, 193, 17, 17, 192, 0, 0, 0, 150, 204, 204, 204, 198, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 150, 204, 204, 204, 198, 6, 193, 17, 17, 28, 80, 0,
    0, 97, 17, 17, 17, 96, 0, 0, 0, 108, 204, 204, 204, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 108, 204, 204, 204, 96, 92, 17, 17, 17, 22, 0, 0,
    0, 236, 17, 17, 28, 224, 0, 0, 0, 230, 204, 204, 102, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 102, 204, 204, 102, 0, 6, 17, 17, 28, 96, 0, 0,
    0, 6, 193, 17, 105, 0, 0, 0, 0, 6, 204, 198, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 204, 198, 144, 0, 9, 97, 17, 198, 0, 0, 0,
    0, 5, 193, 22, 0, 0, 0, 0, 0, 9, 108, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14, 108, 96, 0, 0, 0, 97, 28, 144, 0, 0, 0,
    0, 0, 108, 96, 0, 0, 0, 0, 0, 0, 153, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 153, 0, 0, 0, 0, 150, 105, 0, 0, 0, 0,
};
static void newt_body(int32_t oy)                /* him, and the N between the reels; oy: the foot's top in this picture */
{
    int32_t x, y;
    for (y = 0; y < 56; y++)
        for (x = 0; x < 96; x++) {
            const uint32_t b = NEWT_PIC[y * 48 + (x >> 1)], i = x & 1 ? b & 15u : b >> 4;
            if (i)
                px_blend(132 + x, y - 10 + oy, NEWT_COL[i + (x > 38 && x < 56 && y > 17 && y < 33 ? 16u : 0u)], 16u);
        }
}
static void ped_newt(uint32_t trip)              /* Newtral's (Stephen's drawing): his name, and a newt with no opinion who is
                                                  * the tape, tail to mouth round two reels, which turn */
{
    int32_t i, k;
    newt_desert();
    ped_glow(184, 44, 40.0f, 3.4f, RGB(170, 112, 56), 0.45f);   /* his shadow */
    for (i = 0; i < 2; i++) {
        const float x = i ? 201.5f : 158.0f, y = 15.0f;
        disc(x, y, 13.9f, RGB(82, 50, 32));
        disc(x, y, 12.8f, RGB(238, 222, 180));
        disc(x, y, 2.9f, RGB(118, 86, 54));
        disc(x, y, 2.0f, RGB(250, 243, 223));
        for (k = 0; k < 3; k++) {
            const float a = FM_TWO_PI * ((float)k * (1.0f / 3.0f) - 0.25f - (float)trip * (1.0f / 18.0f));
            disc(x + 7.8f * fm_cosf(a), y + 7.8f * fm_sinf(a), 3.4f, RGB(107, 70, 50));
        }
    }
    newt_body(0);
    cv_text(12, 14, &FONT_UM, "NEWTRAL", RGB(255, 255, 255));
    cv_text(10, 12, &FONT_UM, "NEWTRAL", PED_INK);
    cv_text(11, 12, &FONT_UM, "NEWTRAL", PED_INK);
}
static const uint8_t LION_WORD[405] = {   /* L-ion, small capitals, as Stephen drew it: 54 by 15, a level a nibble */
    0, 40, 136, 136, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 2, 255, 247, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 239, 244, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 68, 32, 0, 0, 2, 0, 0, 0, 0, 0, 0,
    0, 0, 239, 244, 0, 0, 0, 0, 0, 0, 5, 239, 247, 0, 6, 223, 186, 238, 128, 0, 14, 64, 0, 1, 159, 252, 48,
    0, 0, 239, 244, 0, 0, 0, 0, 0, 0, 0, 175, 224, 0, 175, 226, 0, 28, 252, 16, 13, 244, 0, 0, 15, 246, 0,
    0, 0, 239, 244, 0, 0, 0, 0, 0, 0, 0, 175, 224, 6, 255, 80, 0, 2, 255, 144, 13, 255, 80, 0, 15, 246, 0,
    0, 0, 239, 244, 0, 0, 0, 0, 0, 0, 0, 175, 224, 12, 254, 0, 0, 0, 191, 241, 13, 255, 245, 0, 15, 246, 0,
    0, 0, 239, 244, 0, 0, 0, 102, 102, 101, 0, 175, 224, 15, 251, 0, 0, 0, 159, 244, 13, 251, 207, 96, 15, 246, 0,
    0, 0, 239, 244, 0, 0, 2, 255, 255, 255, 0, 175, 224, 31, 250, 0, 0, 0, 143, 245, 13, 250, 27, 246, 15, 246, 0,
    0, 0, 239, 244, 0, 0, 0, 34, 34, 34, 0, 175, 224, 15, 251, 0, 0, 0, 159, 244, 13, 250, 1, 191, 127, 246, 0,
    0, 0, 239, 244, 0, 0, 40, 0, 0, 0, 0, 175, 224, 12, 254, 0, 0, 0, 191, 241, 13, 250, 0, 10, 255, 246, 0,
    0, 0, 239, 244, 0, 0, 165, 0, 0, 0, 0, 175, 224, 6, 255, 80, 0, 2, 255, 128, 13, 250, 0, 0, 175, 246, 0,
    0, 0, 239, 244, 0, 58, 242, 0, 0, 0, 0, 175, 224, 0, 159, 227, 0, 28, 252, 0, 13, 250, 0, 0, 9, 246, 0,
    0, 42, 255, 255, 255, 255, 224, 0, 0, 0, 6, 239, 247, 0, 5, 207, 186, 237, 112, 0, 127, 254, 80, 0, 0, 152, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 52, 32, 0, 0, 0, 0, 0, 0, 0, 2, 0,
};

static void lion_seg(float x0, float y0, float x1, float y1, float r, uint16_t c)   /* a line, its edges smooth */
{
    const float dx = x1 - x0, dy = y1 - y0, n = dx * dx + dy * dy, il = n > 0.0f ? 1.0f / n : 0.0f;
    const int32_t ax = (int32_t)fm_floorf(fm_minf(x0, x1) - r - 1.0f), bx = (int32_t)(fm_maxf(x0, x1) + r + 1.0f);
    const int32_t ay = (int32_t)fm_floorf(fm_minf(y0, y1) - r - 1.0f), by = (int32_t)(fm_maxf(y0, y1) + r + 1.0f);
    int32_t x, y;
    for (y = ay < 0 ? 0 : ay; y <= by && y < (int32_t)cv_h; y++)
        for (x = ax; x <= bx; x++) {
            const float px = (float)x + 0.5f - x0, py = (float)y + 0.5f - y0, u = fm_clampf((px * dx + py * dy) * il, 0.0f, 1.0f);
            const float ex = px - u * dx, ey = py - u * dy;
            px_blend(x, y, c, (uint32_t)(fm_clampf(r + 0.5f - fm_sqrtf(ex * ex + ey * ey), 0.0f, 1.0f) * 16.0f + 0.5f));
        }
}
/* the face is kept in fifteenths of a pixel, one side of it: x out from the middle, y down from ten pixels over the foot */
#define LN_X(i) (120.0f + s * (float)(i) * (1.0f / 15.0f))
#define LN_Y(i) ((float)(i) * (1.0f / 15.0f) - 10.33f + oy)
static void lion_line(const int16_t *p, int n, float s, float oy, float r, uint16_t c)
{
    for (; n > 1; n--, p += 2)
        lion_seg(LN_X(p[0]), LN_Y(p[1]), LN_X(p[2]), LN_Y(p[3]), r, c);
}
static void lion_fill(const int16_t *p, int n, float s, float oy, uint16_t c)   /* a closed shape, four looks a pixel */
{
    float x0 = 240.0f, x1 = 0.0f, y0 = 240.0f, y1 = -240.0f;
    int32_t x, y;
    int i, k;
    for (i = 0; i < n; i++) {
        x0 = fm_minf(x0, LN_X(p[2 * i])), x1 = fm_maxf(x1, LN_X(p[2 * i]));
        y0 = fm_minf(y0, LN_Y(p[2 * i + 1])), y1 = fm_maxf(y1, LN_Y(p[2 * i + 1]));
    }
    for (y = y0 < 0.0f ? 0 : (int32_t)y0; y <= (int32_t)y1 && y < (int32_t)cv_h; y++)
        for (x = (int32_t)x0; x <= (int32_t)x1; x++) {
            uint32_t in = 0;
            for (k = 0; k < 4; k++) {
                const float qx = (float)x + (k & 1 ? 0.75f : 0.25f), qy = (float)y + (k & 2 ? 0.75f : 0.25f);
                int odd = 0;
                for (i = 0; i < n; i++) {
                    const int j = i + 1 < n ? i + 1 : 0;
                    const float ya = LN_Y(p[2 * i + 1]), yb = LN_Y(p[2 * j + 1]);
                    if ((ya > qy) != (yb > qy) && qx < LN_X(p[2 * i]) + (qy - ya) * (LN_X(p[2 * j]) - LN_X(p[2 * i])) / (yb - ya))
                        odd = !odd;
                }
                in += odd ? 4u : 0u;
            }
            px_blend(x, y, c, in);
        }
}
static void lion_face(float oy, uint32_t trip, int roar)   /* his head, full on, a mane of circuit round it. The tops of his ears are
                                                            * in the canvas above: it draws the same, oy lower, and sees only those */
{
    static const int16_t MANE[8][6] = {{428, 60, 235, 60, 215, 85}, {593, 122, 288, 122, 265, 145}, {482, 184, 315, 184, 255, 232}, {718, 254, 330, 254, 255, 300},
                                       {718, 640, 330, 640, 220, 580}, {510, 708, 310, 708, 195, 635}, {635, 771, 285, 771, 155, 690}, {442, 833, 230, 833, 95, 730}};
    static const int16_t EAR[] = {247, 270, 265, 120, 188, 72, 125, 175}, EARIN[] = {235, 150, 198, 125, 165, 175, 212, 205, 235, 150};
    static const int16_t HEAD[] = {0, 172, 110, 153, 210, 215, 260, 330, 252, 450, 210, 595, 145, 690, 55, 725, 0, 785};
    static const int16_t EYE[] = {180, 300, 48, 368, 82, 400, 168, 365}, NOSE[] = {0, 468, 94, 468, 45, 540, 0, 558};
    static const int16_t BRIDGE[] = {34, 202, 62, 300, 40, 380, 88, 470}, CHEEK[] = {208, 418, 159, 458, 159, 522}, LIP[] = {0, 605, 85, 640, 170, 570};
    const uint16_t cy = RGB(98, 220, 255), or_ = RGB(255, 154, 56), dark = RGB(10, 21, 51), white = RGB(242, 253, 255);
    const float d = (float)roar;
    int i, k;
    for (k = 0; k < 2; k++) {
        const float s = k ? 1.0f : -1.0f;
        for (i = 0; i < 8; i++) {
            const int16_t *m = MANE[i];
            const uint16_t c = i == 2 || i == 5 ? cy : or_;
            const float x = LN_X(m[0]), y = LN_Y(m[1]);
            const uint32_t t = (trip * 2u + (uint32_t)i * 7u) % 24u;
            if (y < -6.0f || y > (float)cv_h + 6.0f)
                continue;
            ped_glow((int32_t)x, (int32_t)y, 7.0f, 6.0f, c, 0.22f);
            lion_line(m, 3, s, oy, 0.55f, c);
            if (oy == 0.0f && i > 1 && t < 16u) {   /* a spark running out from him to the end of it */
                const float u = (float)t * (1.0f / 15.0f), sx = LN_X(m[2]) + (x - LN_X(m[2])) * u;
                ped_glow((int32_t)sx, (int32_t)y, 4.0f, 3.0f, c, 0.6f);
                lion_seg(sx - 1.5f, y, sx + 1.5f, y, 0.8f, C_WHITE);
            }
            disc(x, y, 2.0f, oy == 0.0f && i > 1 && (t == 14u || t == 15u || t == 16u) ? C_WHITE : c);
            disc(x, y, 0.95f, dark);
        }
    }
    ped_glow(120, (int32_t)(18.0f + oy), 29.0f, 30.0f, cy, 0.22f + 0.02f * d);
    for (k = 0; k < 2; k++) {
        const float s = k ? 1.0f : -1.0f;
        lion_fill(EAR, 4, s, oy, dark);
        lion_fill(EARIN, 4, s, oy, RGB(94, 40, 18));
        lion_line(EARIN, 5, s, oy, 0.2f, or_);
        lion_line(EAR, 4, s, oy, 0.75f, cy);
    }
    for (k = 0; k < 2; k++)
        lion_fill(HEAD, 9, k ? 1.0f : -1.0f, oy, dark);
    if (oy == 0.0f && roar > 1) {                /* his throat, alight, and the jaw's line dropping away from the lip */
        ped_glow(120, 32, 4.0f + 0.6f * d, 1.5f + 0.4f * d, or_, 1.0f);
        ped_glow(120, 32, 2.0f + 0.4f * d, 0.8f + 0.25f * d, RGB(255, 236, 190), 1.0f);
    }
    for (k = 0; k < 2; k++) {
        const float s = k ? 1.0f : -1.0f;
        lion_line(HEAD, 9, s, oy, 0.8f, cy);
        if (oy > 0.0f)
            continue;
        lion_line(BRIDGE, 4, s, oy, 0.25f, cy);
        lion_line(CHEEK, 3, s, oy, 0.25f, cy);
        disc(LN_X(159), LN_Y(522), 1.0f, cy);
        lion_line(LIP, 3, s, oy, 0.3f, cy);
        lion_seg(LN_X(118), LN_Y(218), LN_X(118), LN_Y(278), 0.3f, or_);
        disc(LN_X(118), LN_Y(218), 1.0f, or_);
        if (roar)
            ped_glow((int32_t)LN_X(115), 14, 6.0f + 0.5f * d, 4.0f + 0.4f * d, C_WHITE, 0.08f * d);
        lion_fill(EYE, 4, s, oy, white);
        lion_fill(NOSE, 4, s, oy, or_);
    }
    if (oy == 0.0f) {
        lion_seg(120.0f, LN_Y(545), 120.0f, LN_Y(605), 0.3f, cy);
        lion_seg(117.0f - 0.15f * d, LN_Y(682) + 0.22f * d, 123.0f + 0.15f * d, LN_Y(682) + 0.22f * d, 0.3f, cy);
    }
}
static void lion_wave(int32_t x0, int32_t n, float amp, float per, float ph, uint16_t c)   /* n across, from x0: swelling to amp and away */
{
    int8_t f[212];                               /* (its height every half a pixel, in sixths of one) */
    const int32_t m = 2 * n + 12, h = (int32_t)amp + 7;
    int32_t x, y, j;
    for (j = 0; j < m && j < 212; j++) {
        const float u = (float)(j - 6) * 0.5f, q = fm_clampf(u / (float)n, 0.0f, 1.0f), w = fm_sinf(q * (FM_TWO_PI * 0.5f));
        f[j] = (int8_t)(6.0f * amp * w * w * fm_sinf(u * (FM_TWO_PI / per) - ph));
    }
    for (y = -h; y <= h; y++)
        for (x = 0; x < n; x++) {
            int32_t best = 1 << 20;
            float d;
            if (x0 + x >= 237)
                break;
            for (j = 0; j <= 12; j++) {
                const int32_t ex = (j - 6) * 3 - 3, ey = y * 6 + 3 - f[2 * x + j], e = ex * ex + ey * ey;
                best = e < best ? e : best;
            }
            if (best > 36 * 25)
                continue;
            d = fm_sqrtf((float)best) * (1.0f / 6.0f);
            px_blend(x0 + x, 19 + y, c, (uint32_t)(fm_clampf((4.6f - d) * 0.6f, 0.0f, 1.0f) * 4.5f));   /* its light, itself, and the white of it */
            px_blend(x0 + x, 19 + y, c, (uint32_t)(fm_clampf(1.6f - d, 0.0f, 1.0f) * 16.0f));
            px_blend(x0 + x, 19 + y, C_WHITE, (uint32_t)(fm_clampf(1.0f - d, 0.0f, 1.0f) * 15.0f));
        }
}
static void ped_lion(uint32_t trip, int roar)    /* L-ion's (Stephen's drawing): the harp comes in on the left, a thin blue wave, and
                                                  * goes out of him on the right, big and orange; a grid slides by below (roar 0..8) */
{
    const uint16_t cy = RGB(98, 220, 255), or_ = RGB(255, 154, 56), dim = RGB(44, 78, 156), ink = RGB(5, 14, 36);
    const float d = (float)roar * 0.125f, turn = (float)trip * (FM_TWO_PI / 24.0f);
    int32_t x, y, i;
    for (i = 0; i < 6; i++) {                    /* the grid: across, nearer and nearer, and away to one point */
        const float t = ((float)i + (float)(trip % 8u) * 0.125f) * (1.0f / 6.0f), gy = 35.0f + 31.0f * t * t;
        lion_seg(3.0f, gy, 237.0f, gy, 0.05f + 0.25f * t, dim);
    }
    lion_seg(3.0f, 35.0f, 237.0f, 35.0f, 0.2f, dim);
    for (i = -7; i <= 7; i++) {
        const float k = 1.25f * (float)i;
        lion_seg(120.0f + k * 13.0f, 35.0f, 120.0f + k * 46.0f, 68.0f, 0.1f, dim);
    }
    for (i = 0; i < 2; i++) {                    /* in along the floor, up, and to him */
        const float r = i ? 1.0f : 2.8f;
        const uint16_t c = i ? cy : RGB(42, 82, 122);
        lion_seg(8.0f, 36.5f, 64.5f, 36.5f, r, c);
        lion_seg(64.5f, 19.5f, 64.5f, 36.5f, r, c);
    }
    lion_seg(8.0f, 36.5f, 64.5f, 36.5f, 0.0f, C_WHITE);
    lion_seg(64.5f, 19.5f, 64.5f, 36.5f, 0.0f, C_WHITE);
    lion_wave(65, 38, 4.0f + 3.5f * d, 7.2f, 3.0f * turn, cy);
    lion_wave(136, 100, 8.5f + 7.5f * d, 10.4f, 3.0f * turn, or_);
    for (i = 0; i < 5; i++)                      /* his name, a dark edge round it first */
        for (y = 0; y < 15; y++)
            for (x = 0; x < 54; x++) {
                const uint32_t b = LION_WORD[y * 27 + (x >> 1)], a = x & 1 ? b & 15u : b >> 4;
                px_blend(8 + x + (i == 0 ? -1 : i == 1 ? 1 : 0), 9 + y + (i == 2 ? -1 : i == 3 ? 1 : 0), i < 4 ? ink : PED_INK, a + (a >> 3));
            }
    lion_face(0.0f, trip, roar);
    for (y = 0; y < (int32_t)cv_h; y++) {        /* (nothing over the panel's round corners) */
        const int32_t in = ped_in(y + 143);
        for (x = 0; x < 3 + in; x++) {
            cv_pset(x, y, K_BG);
            cv_pset(239 - x, y, K_BG);
        }
    }
}
/* Mogpie's (Stephen's drawing): his name, and a magpie having his jawline measured: the lines are ruled, the angle is
 * read off as the jaw is traced, and at 120 degrees he is certified SMUG */
static const uint16_t MOG_COL[16] = {RGB(0, 0, 0), RGB(28, 25, 50), RGB(139, 139, 187), RGB(75, 75, 100), RGB(253, 253, 254), RGB(45, 42, 89), RGB(104, 107, 128), RGB(168, 169, 204), RGB(116, 119, 148), RGB(131, 132, 163), RGB(224, 226, 230), RGB(153, 157, 172), RGB(38, 37, 64), RGB(62, 62, 93), RGB(93, 96, 117), RGB(50, 50, 74)};
static const uint8_t MOG_PIC[1395] = {   /* as Stephen drew it: 62 by 45, a colour a nibble, 0 clear */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 11, 152, 139, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 9, 60, 17, 17, 17, 17, 56, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 6, 193, 17, 17, 17, 17, 17, 17, 198, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 11, 241, 17, 28, 211, 237, 17, 17, 17, 17, 203, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 97, 17, 206, 146, 34, 34, 17, 17, 17, 17, 17, 128, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 14, 17, 30, 34, 158, 223, 193, 17, 17, 17, 17, 17, 24, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 225, 28, 146, 133, 17, 17, 17, 17, 17, 17, 17, 17, 17, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 8, 17, 201, 35, 17, 17, 17, 21, 209, 17, 17, 17, 17, 17, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 177, 17, 146, 209, 17, 17, 17, 22, 137, 150, 63, 17, 17, 17, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 49, 30, 35, 17, 17, 17, 17, 29, 225, 31, 54, 153, 99, 241, 17, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 11, 17, 242, 129, 17, 17, 17, 17, 17, 145, 17, 17, 17, 222, 137, 142, 241, 207, 54, 144, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 3, 17, 98, 193, 17, 17, 17, 17, 17, 134, 63, 17, 17, 17, 17, 195, 147, 51, 223, 241, 254, 176, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 1, 17, 245, 17, 17, 17, 17, 17, 17, 31, 54, 146, 131, 241, 17, 21, 142, 136, 134, 238, 63, 31, 128, 0, 0, 0, 0, 0,
    0, 0, 0, 129, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 164, 170, 114, 38, 62, 142, 187, 0, 11, 152, 227, 252, 128, 0, 0, 0, 0,
    0, 0, 0, 49, 17, 17, 17, 17, 17, 17, 17, 17, 17, 19, 68, 74, 209, 232, 56, 110, 238, 238, 104, 176, 9, 99, 207, 176, 0, 0, 0,
    0, 0, 0, 193, 17, 17, 17, 17, 17, 17, 17, 17, 17, 22, 68, 73, 17, 30, 17, 238, 238, 238, 238, 238, 139, 9, 237, 30, 0, 0, 0,
    0, 0, 0, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 29, 68, 64, 17, 19, 17, 238, 238, 238, 238, 238, 238, 139, 184, 236, 48, 0, 0,
    0, 0, 9, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 4, 68, 131, 129, 17, 238, 238, 238, 238, 238, 238, 238, 144, 158, 255, 0, 0,
    0, 0, 8, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 203, 68, 64, 193, 17, 62, 238, 238, 238, 238, 238, 238, 232, 142, 239, 208, 0,
    0, 0, 6, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 243, 241, 17, 17, 62, 238, 238, 51, 51, 51, 51, 51, 61, 221, 19, 0,
    0, 0, 6, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 204, 204, 204, 255, 255, 51, 54, 0,
    0, 0, 14, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 28, 204, 204, 204, 204, 204, 204, 204, 28, 0, 0, 0,
    0, 0, 6, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 31, 255, 255, 255, 255, 255, 255, 252, 203, 0, 0, 0,
    0, 0, 6, 17, 17, 17, 17, 63, 24, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 31, 255, 255, 255, 255, 255, 252, 204, 176, 0, 0, 0,
    0, 0, 8, 17, 17, 17, 17, 38, 24, 129, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 204, 204, 255, 251, 0, 0, 0, 0,
    0, 0, 8, 17, 17, 17, 17, 38, 17, 152, 17, 17, 17, 17, 17, 17, 17, 204, 197, 85, 86, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 9, 17, 17, 17, 17, 38, 92, 201, 129, 17, 17, 17, 197, 85, 85, 85, 85, 85, 57, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 9, 17, 17, 17, 17, 38, 85, 92, 130, 209, 17, 17, 85, 85, 85, 85, 85, 85, 34, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 11, 17, 17, 17, 17, 38, 85, 85, 83, 41, 239, 17, 85, 85, 85, 85, 85, 93, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 11, 17, 17, 17, 17, 40, 85, 85, 85, 83, 130, 41, 133, 85, 85, 85, 85, 83, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 11, 17, 17, 17, 17, 40, 85, 85, 85, 85, 85, 93, 213, 85, 85, 85, 85, 94, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 11, 17, 17, 17, 17, 40, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 53, 86, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 11, 17, 17, 17, 17, 34, 53, 85, 85, 85, 85, 85, 85, 85, 85, 85, 147, 88, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 9, 17, 17, 17, 17, 242, 40, 85, 85, 85, 85, 85, 85, 85, 85, 85, 45, 88, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 9, 17, 17, 17, 17, 17, 130, 157, 85, 85, 85, 85, 85, 85, 85, 93, 37, 210, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 8, 17, 17, 17, 17, 17, 19, 34, 53, 85, 85, 85, 85, 85, 85, 94, 147, 34, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 6, 17, 17, 17, 17, 17, 17, 242, 40, 85, 85, 85, 85, 85, 85, 94, 130, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 14, 17, 17, 17, 17, 17, 17, 28, 130, 157, 85, 85, 85, 85, 85, 88, 41, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 3, 17, 17, 17, 17, 17, 17, 17, 30, 34, 34, 34, 34, 34, 34, 34, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 15, 17, 17, 17, 17, 17, 17, 17, 17, 88, 153, 153, 153, 153, 153, 153, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 1, 17, 17, 17, 17, 17, 17, 17, 17, 19, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 177, 17, 17, 17, 17, 17, 17, 17, 17, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 97, 17, 17, 17, 17, 17, 17, 17, 17, 22, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 49, 17, 17, 17, 17, 17, 17, 17, 17, 24, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 193, 17, 17, 17, 17, 17, 17, 17, 17, 25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};
static void mog_rule(int32_t x0, int32_t x1, int32_t y, uint16_t c)   /* a dashed line */
{
    int32_t x;
    for (x = x0; x < x1; x++)
        if ((x - 127) & 3 ? 1 : 0 || x == x0)
            px_blend(x, y, c, 16u);
}
static void ped_mog(uint32_t trip)
{
    static const float JAW[5][2] = {{152.5f, 22.5f}, {152.5f, 29.0f}, {153.5f, 32.5f}, {162.0f, 39.5f}, {173.0f, 39.5f}};
    static const uint8_t AT[5] = {0, 3, 4, 6, 8};   /* (how far round, in eighths) */
    static const uint8_t GLINT[9] = {1, 2, 4, 2, 0, 2, 4, 2, 0};
    const uint16_t blue = RGB(13, 74, 148);
    const int f = trip > 20u ? 20 : (int)trip, n = f < 3 ? 0 : f > 11 ? 8 : f - 3;
    int32_t x, y, i;
    char t[8];
    for (y = 0; y < 45; y++)
        for (x = 0; x < 62; x++) {
            const uint32_t b = MOG_PIC[y * 31 + (x >> 1)], k = x & 1 ? b & 15u : b >> 4;
            if (k)
                px_blend(138 + x, y, MOG_COL[k], 16u);
        }
    if (f) {
        const int32_t e = f == 1 ? 158 : f == 2 ? 192 : 229;
        mog_rule(127, e, 0, blue), mog_rule(127, e, 39, blue);
        if (f > 1)
            mog_rule(176, f == 2 ? 208 : 229, 21, blue);
    }
    if (f > 2) {
        lion_seg(226.5f, 0.5f, 226.5f, 39.5f, 0.5f, blue);
        for (i = 0; i < 4; i++) {                /* the jaw, traced */
            const float u = fm_clampf((float)(n - AT[i]) / (float)(AT[i + 1] - AT[i]), 0.0f, 1.0f);
            if (u > 0.0f)
                lion_seg(JAW[i][0], JAW[i][1], JAW[i][0] + u * (JAW[i + 1][0] - JAW[i][0]), JAW[i][1] + u * (JAW[i + 1][1] - JAW[i][1]), 0.8f, C_WHITE);
        }
        disc(152.5f, 21.5f, 1.9f, blue), disc(152.5f, 21.5f, 0.8f, C_WHITE);
        if (n > 5)
            disc(162.0f, 39.5f, 2.0f, blue), disc(162.0f, 39.5f, 0.9f, C_WHITE);
        if (n > 7) {
            disc(173.5f, 39.5f, 2.0f, blue), disc(173.5f, 39.5f, 0.9f, C_WHITE);
            lion_seg(154.0f, 25.5f, 157.5f, 27.5f, 0.7f, RGB(240, 206, 96)), lion_seg(157.5f, 27.5f, 160.5f, 31.5f, 0.7f, RGB(240, 206, 96));
            lion_seg(160.5f, 31.5f, 162.0f, 37.0f, 0.7f, RGB(240, 206, 96));
        }
        i = 0;
        if (n * 15 >= 100)
            t[i++] = (char)('0' + n * 15 / 100);
        if (n * 15 >= 10)
            t[i++] = (char)('0' + n * 15 / 10 % 10);
        t[i++] = (char)('0' + n * 15 % 10);
        t[i] = 0;
        text_c(n > 6 ? 206 : n ? 208 : 211, 25, &FONT_XS, t, blue);
        disc(216.0f, 27.5f, 2.0f, blue), disc(216.0f, 27.5f, 0.9f, RGB(182, 187, 197));
    }
    if (f > 12)
        text_c(210, 5, &FONT_XS, "SMUG", PED_INK);
    if (f > 11 && GLINT[f - 12]) {               /* the glint on his chin */
        const float r = (float)GLINT[f - 12];
        lion_seg(178.5f - r, 35.5f, 178.5f + r, 35.5f, 1.2f, PED_INK), lion_seg(178.5f, 35.5f - r, 178.5f, 35.5f + r, 1.2f, PED_INK);
        lion_seg(178.5f - r, 35.5f, 178.5f + r, 35.5f, 0.5f, C_WHITE), lion_seg(178.5f, 35.5f - r, 178.5f, 35.5f + r, 0.5f, C_WHITE);
        disc(178.5f, 35.5f, 0.45f * r + 0.3f, C_WHITE);
    }
    cv_text(12, 14, &FONT_UM, "MOGPIE", C_WHITE);
    cv_text(10, 12, &FONT_UM, "MOGPIE", PED_INK);
    cv_text(11, 12, &FONT_UM, "MOGPIE", PED_INK);
}
static const uint16_t SAT_COL[64] = {RGB(0, 0, 0), RGB(240, 224, 192), RGB(66, 24, 34), RGB(157, 120, 100), RGB(235, 173, 132), RGB(123, 73, 49), RGB(211, 152, 45), RGB(202, 152, 97), RGB(218, 194, 166), RGB(158, 108, 45), RGB(123, 92, 67), RGB(191, 162, 141), RGB(85, 40, 36), RGB(170, 130, 80), RGB(103, 58, 41), RGB(247, 246, 246), RGB(0, 0, 0), RGB(242, 224, 188), RGB(96, 52, 39), RGB(221, 161, 45), RGB(232, 175, 132), RGB(171, 129, 89), RGB(123, 74, 46), RGB(248, 205, 114), RGB(208, 155, 98), RGB(188, 130, 44), RGB(199, 164, 138), RGB(218, 188, 162), RGB(69, 26, 34), RGB(174, 85, 51), RGB(131, 96, 77), RGB(153, 103, 46), RGB(0, 0, 0), RGB(121, 71, 47), RGB(233, 175, 135), RGB(67, 25, 34), RGB(213, 149, 39), RGB(164, 29, 86), RGB(152, 113, 89), RGB(250, 211, 140), RGB(234, 159, 60), RGB(200, 149, 103), RGB(146, 96, 50), RGB(242, 194, 106), RGB(110, 28, 54), RGB(192, 125, 46), RGB(97, 52, 38), RGB(248, 226, 175), RGB(0, 0, 0), RGB(124, 73, 50), RGB(231, 176, 132), RGB(210, 150, 37), RGB(63, 21, 33), RGB(164, 29, 85), RGB(249, 205, 108), RGB(150, 111, 89), RGB(235, 160, 59), RGB(197, 145, 103), RGB(110, 28, 54), RGB(186, 126, 50), RGB(82, 38, 35), RGB(154, 100, 43), RGB(234, 202, 161), RGB(102, 56, 39)};
static const uint8_t SAT_PIC[8007] = {   /* as Stephen drew it: 102 wide, a colour a nibble, 0 clear; 49 rows upright, half nodded, nodded, and the 10 under them */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 108, 204, 47, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 236, 250, 187, 162, 201, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 105, 153, 150, 0, 0, 0, 0, 0, 98, 155, 177, 17, 187, 172, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 110, 42, 154, 226, 233, 0, 0, 0, 6, 43, 17, 129, 17, 171, 27, 38, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 41, 17, 17, 113, 220, 230, 0, 0, 108, 177, 17, 129, 17, 81, 17, 188, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 184, 17, 24, 177, 17, 172, 96, 0, 154, 17, 17, 181, 194, 81, 17, 21, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 43, 23, 129, 24, 177, 17, 26, 224, 0, 203, 24, 119, 82, 153, 108, 170, 138, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 145, 17, 216, 187, 136, 129, 17, 201, 6, 33, 123, 139, 195, 0, 15, 251, 17, 195, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 129, 17, 213, 236, 171, 183, 120, 220, 9, 225, 17, 30, 240, 0, 3, 193, 17, 195, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 158, 17, 27, 198, 6, 82, 129, 17, 18, 149, 235, 177, 130, 51, 47, 0, 203, 17, 195, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 154, 125, 122, 96, 0, 9, 225, 27, 226, 44, 204, 194, 204, 15, 44, 255, 203, 26, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 158, 17, 130, 0, 9, 96, 201, 204, 229, 85, 85, 85, 226, 99, 202, 204, 161, 30, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 17, 18, 96, 82, 224, 82, 229, 94, 204, 206, 94, 204, 207, 42, 187, 17, 252, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 12, 177, 30, 89, 45, 230, 37, 238, 236, 215, 220, 34, 44, 204, 156, 171, 162, 35, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 161, 24, 162, 221, 94, 204, 92, 39, 68, 76, 41, 68, 44, 242, 204, 47, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 57, 48, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 205, 17, 24, 30, 146, 41, 221, 215, 68, 77, 221, 68, 92, 47, 95, 44, 240, 0, 0, 0, 0, 0, 0, 0, 3, 0, 37, 35, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 108, 203, 187, 146, 146, 201, 194, 34, 84, 122, 188, 231, 82, 68, 68, 72, 198, 0, 0, 0, 0, 0, 0, 0, 38, 35, 103, 249, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 158, 194, 34, 194, 36, 218, 178, 229, 154, 26, 231, 82, 136, 72, 132, 76, 240, 0, 0, 0, 0, 98, 249, 247, 99, 98, 32, 0, 9, 240, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 37, 116, 68, 43, 218, 190, 220, 71, 157, 68, 246, 68, 68, 72, 44, 144, 0, 0, 246, 153, 247, 99, 47, 32, 15, 32, 3, 108, 201, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 148, 71, 119, 233, 75, 212, 124, 221, 68, 68, 44, 102, 102, 204, 243, 0, 153, 57, 103, 35, 104, 32, 54, 32, 3, 195, 252, 45, 38, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 229, 71, 68, 68, 220, 68, 68, 213, 85, 238, 212, 207, 246, 255, 144, 0, 9, 101, 41, 247, 32, 146, 96, 9, 195, 57, 204, 198, 221, 108, 48, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 45, 68, 68, 125, 194, 148, 92, 238, 206, 94, 197, 32, 0, 0, 0, 0, 9, 87, 32, 242, 96, 15, 192, 9, 194, 242, 90, 189, 221, 220, 240, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 156, 34, 34, 46, 150, 45, 206, 236, 94, 238, 146, 144, 0, 0, 0, 0, 3, 34, 96, 242, 32, 3, 198, 194, 229, 27, 137, 137, 214, 44, 32, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 102, 102, 0, 0, 146, 220, 148, 71, 226, 201, 0, 0, 0, 0, 0, 0, 6, 98, 38, 44, 46, 234, 168, 138, 116, 186, 92, 204, 105, 48, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 34, 204, 204, 236, 224, 0, 0, 0, 0, 0, 0, 9, 194, 68, 66, 111, 148, 120, 168, 168, 204, 41, 48, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 85, 85, 92, 144, 0, 0, 0, 0, 0, 3, 85, 38, 68, 69, 203, 184, 122, 230, 207, 147, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 197, 85, 92, 96, 0, 0, 0, 0, 133, 102, 102, 246, 68, 68, 37, 94, 82, 105, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 37, 85, 82, 0, 0, 0, 137, 110, 46, 74, 152, 92, 68, 68, 92, 38, 243, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 74, 64, 13, 19, 51, 17, 19, 29, 3, 215, 201, 119, 155, 226, 233, 156, 146, 34, 148, 68, 68, 16, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 129, 62, 26, 51, 169, 147, 225, 225, 166, 119, 113, 146, 226, 157, 41, 39, 241, 18, 145, 68, 216, 139, 204, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 64, 0, 0, 0, 0, 0, 0, 0, 74, 49, 146, 51, 98, 34, 41, 49, 51, 97, 146, 233, 187, 110, 153, 217, 65, 27, 76, 193, 75, 136, 136, 140, 208, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 174, 51, 51, 62, 160, 0, 0, 0, 0, 10, 49, 146, 34, 174, 34, 41, 174, 227, 57, 153, 214, 46, 153, 103, 23, 123, 63, 18, 153, 33, 248, 136, 136, 141, 192, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 163, 49, 221, 221, 218, 51, 160, 0, 0, 13, 62, 146, 34, 34, 35, 170, 106, 150, 110, 50, 41, 210, 153, 124, 113, 31, 65, 212, 34, 34, 47, 216, 136, 136, 139, 64, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 78, 61, 136, 136, 136, 136, 141, 62, 64, 4, 227, 98, 34, 34, 34, 42, 54, 169, 47, 154, 171, 153, 119, 124, 25, 34, 34, 145, 199, 34, 34, 47, 24, 136, 136, 139, 192, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 4, 49, 136, 136, 136, 221, 216, 136, 129, 52, 211, 162, 34, 34, 34, 34, 34, 54, 154, 185, 249, 155, 110, 119, 34, 34, 34, 34, 34, 34, 34, 34, 44, 72, 136, 136, 140, 16, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 67, 24, 136, 141, 238, 170, 30, 168, 136, 19, 57, 34, 34, 34, 34, 34, 41, 234, 41, 45, 102, 22, 106, 201, 34, 34, 34, 34, 34, 34, 34, 34, 156, 252, 56, 136, 28, 48, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 30, 136, 136, 161, 39, 123, 119, 110, 72, 19, 146, 34, 34, 34, 34, 41, 19, 29, 150, 22, 234, 146, 34, 20, 25, 34, 34, 34, 34, 34, 34, 34, 205, 63, 76, 196, 195, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 13, 61, 136, 138, 167, 135, 123, 119, 178, 225, 50, 34, 34, 34, 34, 41, 19, 230, 150, 49, 153, 153, 153, 34, 41, 68, 25, 34, 34, 34, 34, 34, 45, 192, 0, 61, 219, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 14, 24, 136, 222, 119, 183, 119, 119, 135, 163, 146, 34, 34, 34, 41, 19, 17, 230, 102, 34, 34, 34, 34, 34, 41, 67, 20, 25, 34, 34, 34, 34, 116, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 67, 216, 136, 25, 178, 151, 119, 119, 121, 57, 34, 34, 34, 41, 19, 230, 110, 58, 34, 34, 34, 34, 34, 34, 45, 192, 3, 220, 205, 146, 34, 145, 203, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 211, 136, 136, 231, 138, 55, 119, 119, 115, 98, 34, 34, 34, 163, 51, 234, 221, 227, 170, 34, 34, 34, 34, 41, 28, 253, 221, 219, 223, 196, 68, 77, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 174, 136, 136, 231, 121, 57, 127, 255, 225, 34, 34, 34, 46, 51, 51, 51, 51, 51, 227, 146, 34, 34, 34, 35, 204, 204, 204, 204, 68, 68, 76, 241, 176, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 17, 136, 136, 231, 119, 31, 255, 249, 226, 34, 34, 41, 51, 238, 17, 17, 17, 17, 19, 98, 34, 34, 34, 35, 17, 17, 17, 17, 17, 17, 31, 252, 76, 208, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 17, 136, 136, 231, 135, 17, 255, 250, 162, 34, 34, 147, 49, 17, 17, 17, 17, 17, 19, 162, 34, 34, 34, 35, 17, 17, 17, 17, 17, 17, 17, 17, 31, 77, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 174, 136, 136, 25, 119, 154, 39, 118, 18, 34, 41, 62, 225, 17, 17, 17, 17, 17, 30, 162, 34, 34, 34, 35, 17, 17, 17, 17, 17, 17, 17, 17, 17, 244, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 211, 136, 136, 222, 123, 131, 151, 123, 57, 34, 147, 163, 238, 225, 17, 17, 17, 17, 30, 226, 34, 34, 34, 19, 17, 17, 17, 17, 31, 17, 17, 17, 17, 28, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 67, 216, 136, 138, 171, 185, 187, 123, 211, 238, 58, 211, 238, 17, 30, 225, 17, 17, 30, 51, 169, 153, 163, 51, 17, 17, 17, 17, 31, 241, 17, 193, 17, 17, 67, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 14, 24, 136, 136, 174, 39, 187, 119, 110, 170, 216, 19, 17, 17, 238, 17, 17, 17, 30, 234, 227, 51, 234, 211, 17, 17, 17, 17, 17, 255, 31, 241, 17, 17, 67, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 13, 61, 72, 136, 141, 238, 170, 19, 29, 221, 77, 62, 17, 17, 17, 17, 17, 17, 30, 224, 77, 170, 174, 51, 241, 17, 17, 17, 17, 17, 31, 17, 17, 17, 67, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 150, 34, 38, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 105, 236, 233, 96, 0, 0, 0, 0, 0, 110, 206, 170, 174, 198, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 101, 42, 187, 186, 46, 96, 0, 0, 0, 9, 35, 187, 17, 17, 182, 201, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 197, 129, 17, 23, 19, 37, 0, 0, 0, 156, 129, 24, 17, 26, 177, 92, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 108, 49, 113, 17, 139, 17, 142, 80, 0, 6, 40, 17, 24, 17, 24, 17, 21, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 234, 17, 184, 17, 184, 17, 24, 201, 0, 14, 49, 17, 186, 162, 232, 17, 17, 41, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 193, 17, 29, 170, 216, 136, 17, 188, 0, 98, 24, 183, 174, 47, 242, 81, 27, 86, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 49, 17, 181, 169, 229, 187, 119, 28, 144, 149, 27, 129, 226, 48, 3, 37, 138, 162, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14, 187, 187, 201, 0, 110, 225, 17, 19, 224, 235, 17, 24, 195, 0, 0, 246, 17, 172, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 12, 184, 131, 80, 0, 0, 203, 17, 186, 44, 44, 91, 131, 96, 150, 48, 146, 17, 162, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14, 177, 26, 144, 9, 144, 156, 50, 206, 229, 94, 236, 34, 144, 194, 32, 102, 17, 86, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 49, 19, 80, 156, 38, 98, 197, 85, 238, 229, 85, 94, 195, 37, 44, 43, 17, 41, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 193, 24, 46, 43, 38, 206, 229, 92, 197, 236, 238, 194, 34, 242, 181, 17, 21, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 195, 17, 138, 59, 201, 204, 204, 206, 68, 67, 34, 44, 204, 156, 161, 26, 34, 48, 0, 0, 0, 0, 0, 0, 0, 0, 57, 48, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 49, 17, 21, 94, 37, 119, 52, 68, 76, 227, 68, 236, 246, 204, 204, 243, 0, 0, 0, 0, 0, 0, 0, 3, 0, 37, 35, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 226, 90, 194, 156, 35, 34, 34, 84, 68, 53, 52, 140, 198, 98, 198, 48, 0, 0, 0, 0, 0, 0, 0, 46, 99, 231, 249, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 82, 46, 226, 36, 117, 162, 231, 53, 130, 227, 140, 68, 68, 70, 201, 0, 0, 0, 0, 0, 98, 249, 247, 227, 98, 32, 0, 9, 240, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 195, 68, 68, 43, 51, 190, 85, 53, 58, 228, 82, 136, 136, 132, 92, 48, 0, 0, 246, 153, 247, 99, 47, 32, 15, 32, 3, 108, 201, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 92, 68, 119, 116, 227, 67, 163, 188, 68, 119, 68, 230, 68, 68, 68, 140, 96, 153, 57, 231, 35, 104, 32, 54, 32, 3, 195, 252, 45, 38, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 39, 119, 68, 68, 174, 68, 68, 50, 202, 68, 68, 34, 229, 85, 226, 207, 57, 101, 105, 247, 32, 146, 96, 9, 195, 57, 204, 198, 221, 108, 48, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 46, 55, 119, 58, 194, 116, 174, 238, 92, 236, 167, 207, 98, 34, 105, 0, 15, 87, 32, 242, 96, 15, 192, 9, 194, 252, 234, 189, 221, 220, 240, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 105, 92, 44, 229, 149, 229, 197, 94, 206, 238, 94, 240, 0, 0, 0, 0, 3, 34, 96, 242, 32, 3, 198, 194, 229, 27, 137, 137, 214, 44, 32, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 202, 94, 83, 115, 162, 172, 0, 0, 0, 0, 0, 0, 6, 98, 46, 44, 44, 104, 170, 138, 116, 186, 92, 204, 105, 48, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 108, 194, 202, 174, 194, 38, 0, 0, 0, 0, 0, 0, 9, 194, 68, 66, 37, 212, 120, 168, 168, 204, 41, 48, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 204, 238, 238, 82, 96, 0, 0, 0, 0, 0, 3, 150, 46, 68, 69, 202, 184, 122, 226, 207, 144, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 85, 85, 236, 0, 0, 0, 0, 0, 133, 44, 238, 230, 68, 68, 37, 94, 82, 105, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14, 229, 85, 229, 0, 0, 0, 57, 110, 46, 74, 213, 140, 68, 68, 92, 38, 243, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 74, 208, 13, 19, 49, 17, 51, 29, 3, 17, 121, 23, 153, 226, 233, 156, 114, 34, 148, 68, 68, 24, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 222, 62, 58, 51, 166, 49, 17, 54, 102, 119, 247, 210, 34, 41, 41, 39, 241, 18, 113, 68, 216, 139, 207, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 72, 0, 0, 0, 0, 0, 0, 0, 222, 58, 34, 227, 98, 34, 147, 30, 51, 97, 146, 235, 153, 238, 157, 121, 65, 23, 76, 193, 75, 136, 136, 140, 208, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 161, 51, 51, 62, 160, 0, 0, 0, 0, 163, 230, 34, 34, 110, 34, 41, 163, 238, 105, 153, 214, 46, 153, 103, 241, 29, 143, 18, 153, 33, 248, 136, 136, 141, 192, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 163, 49, 212, 221, 209, 51, 160, 0, 0, 163, 230, 34, 34, 34, 35, 166, 106, 150, 51, 34, 34, 146, 153, 124, 119, 31, 65, 212, 34, 34, 47, 216, 136, 136, 139, 64, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 78, 61, 136, 136, 136, 136, 141, 62, 64, 211, 233, 34, 34, 34, 34, 42, 54, 169, 191, 174, 219, 41, 119, 116, 121, 34, 34, 145, 199, 34, 34, 47, 24, 136, 136, 141, 192, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 4, 49, 136, 136, 132, 221, 216, 136, 129, 49, 54, 34, 34, 34, 34, 34, 41, 57, 154, 121, 249, 155, 99, 199, 114, 34, 34, 34, 34, 34, 34, 34, 44, 67, 136, 136, 143, 16, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 131, 24, 136, 141, 238, 170, 30, 168, 132, 62, 146, 34, 34, 34, 34, 34, 41, 54, 41, 185, 102, 22, 106, 201, 34, 34, 34, 34, 34, 34, 34, 34, 148, 252, 56, 136, 244, 48, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 30, 136, 136, 174, 39, 123, 119, 110, 211, 18, 34, 34, 34, 34, 34, 38, 227, 25, 150, 102, 58, 146, 34, 20, 25, 34, 34, 34, 34, 34, 34, 34, 253, 129, 76, 196, 195, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 13, 52, 136, 138, 167, 135, 123, 119, 185, 58, 34, 34, 34, 34, 34, 154, 62, 166, 150, 62, 169, 153, 153, 34, 41, 68, 25, 34, 34, 34, 34, 34, 39, 192, 0, 61, 219, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 1, 24, 136, 222, 119, 183, 119, 119, 147, 162, 34, 34, 34, 34, 110, 49, 97, 230, 102, 34, 34, 34, 34, 34, 41, 67, 20, 25, 34, 34, 34, 34, 116, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 67, 216, 136, 25, 178, 151, 119, 119, 234, 34, 34, 34, 34, 110, 49, 17, 238, 58, 34, 34, 34, 34, 34, 34, 39, 240, 3, 220, 193, 146, 34, 145, 75, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 211, 136, 136, 231, 138, 55, 119, 118, 226, 34, 34, 34, 158, 58, 227, 234, 221, 238, 170, 34, 34, 34, 34, 38, 28, 253, 221, 219, 223, 68, 68, 77, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 174, 136, 136, 231, 121, 57, 127, 246, 162, 34, 34, 33, 51, 51, 51, 51, 51, 62, 227, 98, 34, 34, 34, 35, 204, 204, 204, 196, 68, 68, 68, 241, 176, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 17, 136, 136, 231, 119, 31, 255, 118, 226, 34, 41, 51, 62, 225, 17, 17, 17, 17, 19, 98, 34, 34, 34, 35, 17, 17, 17, 17, 17, 17, 17, 252, 76, 208, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 17, 136, 136, 231, 71, 26, 255, 247, 58, 34, 163, 161, 225, 17, 17, 17, 17, 17, 19, 98, 34, 34, 34, 35, 17, 17, 17, 17, 17, 17, 17, 17, 31, 77, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 174, 136, 136, 25, 119, 214, 39, 119, 33, 51, 237, 222, 225, 17, 17, 17, 17, 17, 30, 162, 34, 34, 34, 35, 17, 17, 17, 17, 17, 17, 17, 17, 17, 244, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 211, 136, 136, 222, 123, 179, 103, 119, 183, 209, 221, 67, 238, 17, 17, 17, 17, 17, 30, 226, 34, 34, 34, 19, 17, 17, 17, 17, 31, 17, 17, 17, 17, 28, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 67, 216, 136, 138, 171, 185, 187, 123, 185, 237, 221, 211, 238, 17, 30, 17, 17, 17, 30, 51, 105, 153, 99, 51, 17, 17, 17, 17, 31, 241, 17, 255, 17, 17, 67, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 1, 24, 136, 136, 174, 39, 187, 119, 110, 221, 216, 19, 17, 17, 238, 17, 17, 17, 30, 234, 227, 51, 234, 67, 17, 17, 17, 17, 17, 255, 31, 241, 17, 17, 67, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 13, 61, 72, 136, 141, 238, 170, 30, 29, 221, 77, 62, 17, 17, 17, 17, 17, 17, 30, 224, 77, 170, 30, 51, 241, 17, 17, 17, 17, 17, 31, 17, 17, 17, 67, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 105, 194, 34, 86, 0, 0, 0, 0, 0, 0, 3, 246, 111, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 37, 184, 139, 210, 230, 0, 0, 0, 0, 6, 44, 101, 94, 194, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 82, 184, 17, 17, 113, 210, 144, 0, 0, 0, 82, 91, 161, 17, 26, 207, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 200, 23, 17, 24, 177, 27, 41, 0, 0, 14, 88, 17, 129, 17, 187, 178, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 146, 129, 27, 129, 27, 129, 17, 178, 96, 0, 85, 17, 17, 81, 17, 129, 27, 201, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 227, 17, 17, 210, 237, 136, 17, 21, 144, 6, 40, 17, 27, 170, 234, 161, 17, 172, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 40, 129, 140, 86, 156, 171, 119, 187, 32, 9, 168, 183, 138, 98, 110, 225, 17, 18, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 40, 183, 213, 0, 6, 195, 17, 129, 38, 2, 184, 129, 18, 96, 3, 38, 170, 174, 240, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 33, 17, 38, 0, 0, 98, 17, 24, 85, 146, 129, 17, 226, 0, 0, 6, 171, 30, 240, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 33, 17, 38, 9, 230, 12, 58, 34, 44, 194, 34, 216, 195, 15, 144, 2, 161, 30, 240, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 43, 17, 41, 98, 85, 14, 44, 85, 85, 85, 85, 194, 32, 252, 195, 2, 161, 18, 144, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 90, 17, 178, 45, 89, 146, 85, 85, 204, 206, 85, 85, 207, 146, 226, 34, 17, 188, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 177, 24, 177, 38, 46, 34, 194, 155, 181, 204, 34, 44, 60, 182, 225, 17, 102, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 42, 177, 26, 233, 44, 116, 221, 68, 77, 34, 197, 204, 242, 81, 17, 182, 35, 0, 0, 0, 0, 0, 0, 0, 0, 57, 48, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 101, 34, 34, 94, 45, 34, 197, 212, 77, 171, 68, 172, 47, 198, 86, 198, 48, 0, 0, 0, 0, 0, 0, 3, 0, 37, 35, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 226, 90, 172, 36, 181, 194, 196, 183, 85, 84, 76, 204, 44, 198, 48, 0, 0, 0, 0, 0, 0, 0, 38, 35, 103, 243, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 164, 68, 68, 43, 219, 130, 201, 172, 252, 205, 172, 164, 68, 92, 96, 0, 0, 0, 0, 0, 98, 249, 247, 227, 98, 32, 0, 9, 240, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 45, 71, 119, 116, 205, 77, 85, 124, 189, 85, 84, 82, 136, 136, 74, 38, 0, 0, 0, 246, 153, 247, 99, 47, 32, 15, 32, 3, 108, 201, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 39, 68, 68, 68, 165, 68, 68, 222, 219, 68, 68, 102, 68, 68, 136, 172, 144, 63, 57, 228, 35, 104, 32, 54, 32, 3, 195, 252, 45, 38, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 146, 37, 157, 165, 34, 68, 218, 85, 85, 219, 68, 194, 88, 164, 133, 44, 243, 101, 41, 247, 32, 146, 96, 9, 195, 57, 204, 198, 221, 108, 48, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 153, 85, 89, 108, 156, 238, 236, 206, 236, 169, 47, 44, 204, 194, 243, 15, 87, 32, 242, 96, 15, 192, 9, 194, 252, 234, 189, 221, 220, 240, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 45, 204, 206, 236, 204, 210, 144, 0, 0, 0, 0, 3, 34, 96, 242, 32, 3, 198, 204, 101, 20, 137, 137, 214, 44, 32, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 156, 46, 116, 77, 204, 41, 0, 0, 0, 0, 0, 0, 6, 98, 46, 44, 34, 234, 170, 136, 132, 186, 92, 204, 105, 48, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 46, 194, 44, 194, 144, 0, 0, 0, 0, 0, 0, 9, 194, 68, 66, 37, 148, 117, 138, 168, 204, 47, 48, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 206, 85, 85, 197, 0, 0, 0, 0, 0, 0, 3, 246, 46, 68, 69, 202, 184, 26, 226, 207, 144, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 156, 85, 85, 198, 0, 0, 0, 0, 0, 63, 44, 238, 246, 68, 68, 37, 94, 82, 105, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 98, 85, 85, 32, 0, 0, 0, 57, 98, 229, 74, 216, 172, 68, 68, 92, 194, 243, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 209, 160, 13, 19, 225, 30, 51, 29, 3, 223, 121, 23, 217, 226, 233, 188, 114, 34, 148, 68, 68, 16, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 174, 58, 58, 51, 26, 225, 19, 150, 30, 31, 247, 210, 226, 41, 34, 39, 127, 18, 113, 68, 216, 139, 207, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 64, 0, 0, 0, 0, 0, 0, 13, 227, 22, 34, 19, 98, 34, 225, 238, 19, 17, 178, 235, 146, 46, 157, 121, 76, 71, 76, 193, 75, 136, 136, 140, 208, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 174, 51, 51, 62, 160, 0, 0, 0, 65, 62, 98, 34, 34, 110, 34, 41, 19, 49, 41, 157, 158, 46, 155, 103, 241, 29, 63, 18, 153, 33, 248, 136, 136, 141, 192, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 163, 49, 164, 221, 161, 51, 160, 0, 222, 49, 146, 34, 34, 34, 35, 161, 22, 99, 61, 183, 151, 146, 151, 119, 113, 31, 65, 212, 34, 34, 47, 216, 136, 136, 139, 64, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 78, 58, 136, 136, 136, 136, 138, 62, 222, 58, 34, 34, 34, 34, 34, 33, 49, 173, 178, 169, 146, 41, 215, 116, 23, 34, 34, 145, 199, 34, 34, 47, 24, 136, 136, 141, 192, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 4, 49, 136, 136, 136, 221, 216, 136, 142, 58, 34, 34, 34, 34, 34, 34, 38, 50, 153, 121, 121, 107, 99, 247, 146, 34, 34, 34, 34, 34, 34, 34, 44, 72, 136, 136, 143, 16, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 67, 24, 136, 141, 238, 170, 30, 29, 238, 146, 34, 34, 34, 34, 34, 34, 41, 57, 121, 153, 161, 97, 170, 201, 34, 34, 34, 34, 34, 34, 34, 34, 156, 252, 56, 136, 28, 48, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 30, 136, 136, 17, 183, 123, 119, 163, 162, 34, 34, 34, 34, 34, 34, 145, 51, 25, 150, 102, 58, 146, 34, 20, 25, 34, 34, 34, 34, 34, 34, 34, 253, 49, 76, 196, 195, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 13, 52, 136, 138, 167, 135, 123, 123, 54, 34, 34, 34, 34, 34, 41, 19, 54, 102, 158, 62, 169, 153, 153, 34, 41, 68, 25, 34, 34, 34, 34, 34, 39, 192, 0, 61, 219, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 14, 24, 136, 222, 119, 183, 119, 118, 18, 34, 34, 34, 34, 145, 51, 29, 145, 62, 22, 34, 34, 34, 34, 34, 41, 67, 20, 25, 34, 34, 34, 34, 116, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 67, 216, 136, 25, 187, 151, 119, 122, 162, 34, 34, 34, 110, 49, 106, 166, 238, 58, 34, 34, 34, 34, 34, 34, 39, 240, 3, 220, 193, 146, 34, 145, 75, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 211, 136, 136, 231, 138, 55, 119, 121, 226, 34, 41, 19, 234, 105, 51, 234, 221, 238, 170, 34, 34, 34, 34, 38, 28, 253, 221, 219, 223, 196, 68, 77, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 174, 136, 136, 231, 121, 57, 127, 255, 30, 102, 19, 17, 51, 51, 51, 51, 51, 62, 227, 98, 34, 34, 34, 35, 204, 204, 204, 204, 68, 68, 68, 241, 176, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 17, 136, 136, 231, 119, 18, 255, 127, 246, 30, 232, 129, 62, 225, 17, 17, 17, 17, 19, 98, 34, 34, 34, 35, 17, 17, 17, 17, 17, 17, 31, 252, 76, 208, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 17, 136, 136, 231, 135, 22, 255, 247, 123, 182, 168, 74, 225, 17, 17, 17, 17, 17, 19, 98, 34, 34, 34, 35, 17, 17, 17, 17, 17, 17, 17, 17, 31, 77, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 174, 136, 136, 25, 119, 102, 39, 119, 119, 126, 132, 222, 225, 17, 17, 17, 17, 17, 30, 162, 34, 34, 34, 35, 17, 17, 17, 17, 17, 17, 17, 17, 17, 244, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 211, 136, 136, 222, 123, 147, 103, 119, 183, 145, 77, 67, 238, 17, 17, 17, 17, 17, 30, 226, 34, 34, 34, 19, 17, 17, 17, 17, 31, 17, 17, 17, 17, 28, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 67, 216, 136, 138, 171, 185, 187, 123, 185, 237, 221, 211, 238, 17, 30, 17, 17, 17, 30, 51, 105, 153, 99, 51, 17, 17, 17, 17, 31, 241, 17, 241, 17, 17, 67, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 14, 24, 136, 136, 17, 183, 187, 119, 110, 221, 216, 19, 17, 17, 238, 17, 17, 17, 30, 234, 227, 51, 234, 211, 17, 17, 17, 17, 17, 255, 31, 241, 17, 17, 67, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 13, 61, 72, 136, 141, 238, 170, 30, 29, 221, 68, 62, 17, 17, 17, 17, 17, 17, 30, 224, 77, 170, 174, 51, 241, 17, 17, 17, 17, 17, 31, 17, 17, 17, 67, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 17, 221, 221, 77, 221, 170, 221, 221, 216, 142, 225, 17, 17, 17, 17, 17, 17, 30, 62, 51, 51, 51, 51, 241, 17, 17, 17, 17, 17, 17, 17, 17, 31, 192, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 67, 173, 221, 221, 221, 221, 221, 212, 136, 19, 17, 17, 17, 17, 17, 17, 17, 17, 238, 17, 19, 51, 51, 241, 17, 17, 17, 17, 17, 17, 17, 17, 20, 208, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 4, 49, 68, 221, 221, 221, 68, 136, 142, 49, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 19, 51, 51, 241, 17, 17, 17, 17, 17, 17, 17, 17, 207, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 4, 68, 68, 222, 61, 136, 136, 136, 136, 141, 51, 225, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 19, 49, 170, 241, 17, 17, 17, 17, 17, 17, 17, 28, 203, 51, 51, 51, 51, 51, 51, 51, 51, 51, 0, 0, 0, 0,
    0, 0, 13, 51, 51, 51, 51, 51, 49, 221, 221, 209, 51, 51, 62, 17, 17, 17, 17, 17, 17, 17, 17, 17, 17, 19, 51, 51, 241, 17, 17, 17, 17, 17, 17, 31, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 203, 0, 0, 0,
    0, 0, 19, 197, 85, 85, 85, 85, 195, 51, 51, 51, 197, 85, 195, 62, 17, 17, 17, 17, 17, 17, 17, 17, 17, 19, 51, 51, 241, 17, 17, 17, 17, 17, 31, 196, 165, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 164, 16, 0, 0,
    0, 222, 53, 85, 85, 187, 187, 187, 187, 187, 187, 187, 187, 187, 187, 163, 62, 225, 17, 17, 17, 17, 17, 17, 17, 227, 51, 51, 193, 17, 17, 17, 17, 252, 196, 214, 102, 102, 102, 102, 102, 102, 102, 102, 102, 101, 85, 85, 204, 176, 0,
    1, 60, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 204, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 68, 68, 76, 204, 68, 76, 165, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 85, 90, 65, 0,
    163, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 208,
    4, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 68, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 51, 0,
};
static const uint16_t SAT_NOTE[2][12] = {{0x0, 0x6, 0x1c, 0x34, 0x24, 0xc, 0x8, 0xe, 0xe, 0x6, 0x0, 0x0}, {0x1c0, 0x3fe, 0x106, 0x106, 0x102, 0x182, 0x182, 0x1e2, 0x1f3, 0xfb, 0x71, 0x0}};
static void satyr_body(int32_t oy)               /* nodding as he plays, and the notes he lets go of */
{
    static const uint8_t NOD[4] = {0, 1, 2, 1};
    const int32_t k = NOD[sat_t & 3u] * 49;
    int32_t x, y, i;
    for (y = 0; y < 59; y++) {
        const uint8_t *r = &SAT_PIC[(y < 49 ? k + y : 98 + y) * 51];
        for (x = 0; x < 102; x++) {
            const uint32_t c = x & 1 ? r[x >> 1] & 15u : (uint32_t)r[x >> 1] >> 4;
            if (c)
                px_blend(114 + x, y - 10 + oy, SAT_COL[c + (y >= 28 ? 32u : 0u) + (x >= 56 ? 16u : 0u)], 16u);
        }
    }
    for (i = 0; i < 2; i++) {                    /* (up they go, swaying, in and out like breath) */
        const int32_t p = (int32_t)((sat_t + 12u * (uint32_t)i) % 24u), a = p < 4 ? 4 * p + 4 : p > 17 ? 2 * (24 - p) + 2 : 16;
        const int32_t nx = (i ? 213 : 115) + (int32_t)("011222110011222110011222"[p] - '0'), ny = (i ? 7 : 12) - p * 14 / 23;
        for (y = 0; y < 12; y++)
            for (x = 0; x < 14; x++)
                if (SAT_NOTE[i][y] >> x & 1)
                    px_blend(nx + x, ny + y + oy, RGB(176, 28, 92), (uint32_t)(a > 16 ? 16 : a));
    }
}
static void ped_satyr(void)                      /* Satyr's (Stephen's drawing): his name, and a satyr on a rug, lost in his sitar */
{
    satyr_body(0);
    cv_text(12, 14, &FONT_UM, "SATYR", C_WHITE);
    cv_text(10, 12, &FONT_UM, "SATYR", PED_INK);
    cv_text(11, 12, &FONT_UM, "SATYR", PED_INK);
}
static void draw_ped_foot(void)                  /* .. and its foot, where the knob strip is */
{
    static const char *const ST[3] = {"NO COMPUTER OR SOUND CARD", "NO SOUND SENT YET", "WAITING FOR SOUND"};
    const uint32_t now = plat_ms();
    const int hot = now < ui.touch_until && ui.touched >= 0 && ui.touched < 4;
    struct plat_fx s;
    char t[48];
    uint32_t h;
    static uint32_t trip_t;                      /* (the pictures move: eight steps a second while something is played, a third of that at rest) */
    int live, k;
    if (ped_bigband(2))
        return;
    plat_fx(&s);
    live = s.state >= 3u;
    if (now - trip_t >= ((en_pedal == 2 ? en_ped_wah > 0.02f : live && fm_maxf(en_fx_level[0], en_fx_level[1]) > 0.02f) ? 125u : 375u)) {
        trip_t = now;
        ped_trip = (ped_trip + 1u) % 24u;
        k = en_pedal == EN_PYG ? (en_ped_wah > 0.15f ? 8 : 0) : en_pedal >= EN_LION && en_pedal != EN_MOG ? (int)(fm_clampf(en_ped_wah * 1.15f, 0.0f, 1.0f) * 8.0f + 0.5f) : 0;
        ped_live += ped_live < k ? 1 : ped_live > k ? -1 : 0;
    }
    h = hash(hash(0x464F4F54u, (uint32_t)en_pedal | s.state << 4 | s.card << 8 | (uint32_t)(hot ? ui.touched + 1 : 0) << 16),
             (uint32_t)K_BG | (uint32_t)K_EIRE << 16);
    h = hash(h, en_pedal == 2 ? ped_trip >> 1 : en_pedal == EN_SAT ? sat_t : ped_trip);
    if (en_pedal == EN_PYG || en_pedal >= EN_LION)   /* (eased, a step a frame of his, so he doesn't flicker) */
        h = hash(h, (uint32_t)ped_live);
    if (h == ui.sig[2])
        return;
    ui.sig[2] = h;
    cv_begin(240, KNB_H, K_BG);
    ped_panel(143);
    if (en_pedal == 1)
        ped_toad(ped_trip);
    else if (en_pedal == EN_MOTH)
        ped_moth(ped_trip);
    else if (en_pedal == EN_PYG)
        ped_pyg(ped_trip, ped_live);
    else if (en_pedal == EN_NEWT)
        ped_newt(ped_trip);
    else if (en_pedal == EN_LION)
        ped_lion(ped_trip, ped_live);
    else if (en_pedal == EN_MOG)
        ped_mog(ped_trip);
    else if (en_pedal == EN_SAT)
        ped_satyr();
    else
        ped_snail(ped_trip >> 1);
    if (hot)
        caps(t, PED_HELP[en_pedal][ui.touched], sizeof t);
    if (en_pedal >= EN_LION && en_pedal != EN_MOG && (hot || live || en_pedal == EN_SAT))   /* (an edge, to stand clear of his grid, or of Satyr) */
        for (k = 0; k < 9; k++)
            if (en_pedal >= EN_MOG ? k != 4 : k & 1)
                text_c(119 + k % 3, 45 + k / 3, &FONT_XS, hot ? t : live ? "PRESETS: CHANGE PEDAL" : s.card && s.state < 3u ? ST[2] : ST[s.state > 2u ? 2u : s.state],
                       en_pedal == EN_SAT ? RGB(230, 169, 37) : RGB(9, 15, 41));
    text_c(120, 46, &FONT_XS, hot ? t : live ? "PRESETS: CHANGE PEDAL" : s.card && s.state < 3u ? ST[2] : ST[s.state > 2u ? 2u : s.state],
           hot || live ? PED_INK : PED_HOT);
    cv_blit(0, KNB_Y);
}
#endif

static void draw_main(void)
{
    uint32_t now = plat_ms(), h = hash(2166136261u, (uint32_t)en_frozen << 16 | proj.piece << 24 | (uint32_t)en_playing << 17), i;
    static uint8_t moving;
    echo_take(now);                              /* (the ECHO meter: each frame) */
    orbits_take();
    if (ui.frame % 3u)                           /* 20 frames a second is plenty */
        return;
    if (grid_up()) {                             /* REC held: the effects grid (ui_frame draws it, whole;
                                                  * before the Chords and Pattern pages, which would draw over it) */
        if (!ui.grid_said && ann_on()) {         /* the grid in words: the white keys' effects, a group at a time */
            int e;
            sp_n = 0;
            sp_buf[0] = 0;
            sp_cat("EFFECTS GRID. White keys");
            for (e = 0; e < EN_NFX; e++) {
                sp_cat(e == 0 ? ": " : (e & 3) ? ", " : "; ");
                sp_cat(EN_FX_NAME[e]);
            }
            ann_say(sp_buf, 0, ANN_NOW);
            ui.grid_said = 1;
        }
        return;
    }
    ui.grid_said = 0;
    if (ui.perf && ui.view == V_PERF) {          /* (1.3) PERFORM at rest: its keys' effects */
        draw_pmap();
        return;
    }
    {   /* (1.8) a knob turning: the dial */
        const int k = ui.perf ? -1 : dial_knob();
        if (k >= 0) {
            h = hash(hash(0x4449414Cu, (uint32_t)k | (uint32_t)ui.view << 12 | (uint32_t)ui.touched << 20),
                     (uint32_t)(knob_get(k) + 1000) ^ (uint32_t)proj.light << 24);
            if (h != ui.sig[1]) {
                ui.sig[1] = h;
                cv_begin(240, MAIN_H, K_BG);
                draw_dial(k);
                cv_blit(0, MAIN_Y);
            }
            return;
        }
    }
#ifdef AISLING_FX                                /* every other page: the sound coming in */
    if (PED_FACE)                                /* (a pedal in use: its own face) */
        draw_ped(now);
    else if (ui.view == V_SET) {                 /* (GLO again: the pedals' list) */
        ui.sig[1] = 0;
        cv_begin(240, MAIN_H, K_BG);
        draw_pedlist();
        draw_flash(now);
        cv_blit(0, MAIN_Y);
    } else {
        ui.sig[1] = 0;                           /* (drawn each time; the face, whole when it comes back) */
        draw_fx(now);
    }
    return;
#endif
    if (ui.view == V_PAT) {                      /* the Pattern page: the steps */
        h = hash(hash(0x50415454u, ui.lane | (uint32_t)proj.par[P_SMODE] << 4 | (uint32_t)en_drum_pos[0] << 8), en_playing);
        for (i = 0; i < EN_NDRUM; i++)
            h = hash(hash(h, lane_steps((int)i)), (uint32_t)(uint16_t)proj.par[P_SACC0 + lane_seq((int)i)]);
        h = hash(h, (uint32_t)oct_ring_on(now) | (uint32_t)flash_on(now) << 1);
        if (h != ui.sig[1] || oct_ring_on(now) || flash_on(now)) {
            ui.sig[1] = h;
            cv_begin(240, MAIN_H, K_BG);
            draw_pattern();
            draw_oct(now);
            draw_flash(now);
            cv_blit(0, MAIN_Y);
        }
        return;
    }
    if (ui.view == V_CHORDS) {                   /* the Chords page: the slots */
        h = hash(hash(0x43484F52u, ui.slot | (uint32_t)proj.par[P_PMODE] << 4), (uint32_t)en_prog_pos + 1u);
        for (i = 0; i < EN_NPROG; i++)
            h = hash(h, (uint32_t)proj.par[P_CR0 + i] | (uint32_t)proj.par[P_CQ0 + i] << 4 | (uint32_t)proj.par[P_CX0 + i] << 8);
        h = hash(h, (uint32_t)flash_on(now) | (uint32_t)proj.light << 1 | (uint32_t)proj.par[P_ROOT] << 4 | proj.pool << 8);
        if (h != ui.sig[1] || flash_on(now)) {
            ui.sig[1] = h;
            cv_begin(240, MAIN_H, K_BG);
            draw_slots();
            draw_flash(now);
            cv_blit(0, MAIN_Y);
        }
        return;
    }
    if (ui.view == V_KEY) {                      /* (1.8) the Key page: the scale on a keyboard */
        h = hash(hash(0x4B455953u, (uint32_t)proj.par[P_ROOT] | (uint32_t)proj.par[P_MODE] << 4 | proj.pool << 8),
                 (uint32_t)flash_on(now) | (uint32_t)proj.light << 1);
        for (i = 0; i < EN_NPAD; i++)
            h = hash(h, en_chord[i]);
        if (h != ui.sig[1] || flash_on(now)) {
            ui.sig[1] = h;
            cv_begin(240, MAIN_H, K_BG);
            draw_key();
            draw_flash(now);
            cv_blit(0, MAIN_Y);
        }
        return;
    }
    if (ui.view == V_TEXTURE || ui.view == V_DRUMS || ui.view == V_PFM) {   /* (1.8) a Sequence page: its steps (and
                                                                              * the Repeats page: theirs) */
        const int l = ui.view == V_DRUMS, rp = ui.view == V_PFM;
        h = hash(hash(0x53544550u, (uint32_t)l | (uint32_t)en_loop_pos[l] << 4 | (uint32_t)(uint8_t)en_seq_now[l] << 12 |
                                       (uint32_t)en_playing << 20 | (uint32_t)proj.light << 21 | (uint32_t)oct_ring_on(now) << 22),
                 lane_steps(l) | lane_steps(2 + l) << 16);
        h = hash(h, lane_steps(4) | (uint32_t)proj.par[l ? P_SEQ2LEN : P_SEQLEN] << 16 | (uint32_t)proj.par[P_SEQGRID] << 24);
        for (i = 0; i < 16; i++)
            h = hash(h, en_seq_pitch[l][i]);
        h = hash(h, (uint32_t)rp | (uint32_t)proj.par[P_TAPA] << 1 | (uint32_t)proj.par[P_TAPAT] << 9 |
                        (uint32_t)proj.par[P_TAPB] << 13 | (uint32_t)proj.par[P_TAPBT] << 21);
        if (h != ui.sig[1] || oct_ring_on(now) || card_on(now) || flash_on(now)) {
            ui.sig[1] = h;
            cv_begin(240, MAIN_H, K_BG);
            draw_steps(l, rp);
            draw_oct(now);
            draw_card(now);
            draw_flash(now);
            cv_blit(0, MAIN_Y);
        }
        return;
    }
#ifndef AISLING_FX
    if (ui.view == V_SET) {                      /* (1.4) the Set list page */
        h = hash(hash(0x5345544Cu, ui.jr_out | (uint32_t)ui.jr_cur << 8 | (uint32_t)jr.stay << 12 | (uint32_t)proj.piece << 16),
                 (uint32_t)flash_on(now));
        if (h != ui.sig[1] || flash_on(now)) {
            ui.sig[1] = h;
            cv_begin(240, MAIN_H, K_BG);
            draw_setlist();
            draw_flash(now);
            cv_blit(0, MAIN_Y);
        }
        return;
    }
#endif
    for (i = 0; i < EN_NPAD; i++)
        h = hash(h, en_chord[i]);
    for (i = 0; i < 6; i++)
        h = hash(h, en_lane[i] | (uint32_t)proj.par[i < 4 ? i : 0] << 16);
    h = hash(h, en_drum_pos[0] | (uint32_t)q16(en_duck) << 4 | (uint32_t)q16(en_pad_level) << 9 | (uint32_t)q16(en_bass_level) << 14);
    h = hash(h, (uint32_t)(en_prog_pos + 1) << 12);
    {
        int rl, rn = ring_dots(&rl);
        h = hash(h, (uint32_t)(rn + 1) | (uint32_t)rl << 7);
    }
    h = hash(h, (uint32_t)(en_drift * 40.0f) | en_section << 8 | (uint32_t)en_phrase_bar << 12 | (uint32_t)ui.perf << 16 | ui.solo << 20 |
                (uint32_t)ui.lock << 28);
    for (i = 0; i < EN_NLOOP; i++)
        h = hash(h, (uint32_t)q16(en_loop_glow[i]) | (uint32_t)en_loop_pos[i] << 8);
    for (i = 0; i < EN_NDRUM; i++)
        h = hash(h, (uint32_t)q16(en_drum_glow[i]));
    h = hash(h, ui.view | (uint32_t)oct_ring_on(now) << 8 | (uint32_t)(en_voice_piece(3) >= EN_S2_DARB) << 9 |
                 (uint32_t)(en_voice_piece(3) >= EN_S2_DHOL) << 10 |
                 (uint32_t)(en_voice_piece(3) >= EN_S2_TAIKO) << 11 |
                 (uint32_t)(en_voice_piece(3) == EN_S2_TUMB) << 12);   /* (1.11: the kanun, the dhol or the harp; the xylophone) */
    if (parent_of(ui.view) >= 0) {               /* a sound or FM page: redrawn as its values move */
        for (i = 0; i < 4; i++)
            h = hash(h, (uint32_t)(proj.par[view_knob(ui.view, i)] + 64));
        h = hash(h, (uint32_t)proj.par[view_voice(ui.view)] | (uint32_t)proj.par[P_DECAY] << 8 | (uint32_t)proj.par[P_SEQGRID] << 16);
    }
    h = hash(h, (uint32_t)card_on(now) | (uint32_t)flash_on(now) << 1);
    if (h == ui.sig[1] && !moving && !oct_ring_on(now) && !card_on(now) && !flash_on(now))
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, K_BG);
    draw_stars();
    moving = (uint8_t)(draw_orbits() | en_playing);
    draw_ring();                                 /* (the chord's progress, round it: over the orbits, under its name) */
    const int named = parent_of(ui.view) < 0 || scr_layer(ui.view) >= 0;   /* (a sound page: as its layer's) */
    static char ch_last[16];
    static uint32_t ch_t;
    char nm[16];
    uint32_t ch_age;
    uint16_t ch_c;
    chord_now(nm);
    if (!str_begins(nm, ch_last) || !str_begins(ch_last, nm)) {                   /* (1.3.0) a new chord: it comes in big and teal, then settles */
        if (ch_last[0])
            ch_t = now | 1u;
        if (card_on(now) && str_begins(ui.card_head, "NEXT CHORD") && now < ui.card_until)
            ui.card_until = now - CARD_FADE;     /* (the next chord's card gone at once, for it) */
        memcpy(ch_last, nm, sizeof ch_last);
    }
    ch_age = ch_t ? now - ch_t : 1000u;
    ch_c = en_frozen ? K_FROST : ch_age < 900u ? mix(K_ACC, K_TEXT, (int)(ch_age * 16u / 900u)) : K_TEXT;   /* (white over
                                                  * the orbits, the user; a new chord: cyan, settling) */
    if (ch_age < 900u)
        moving = 1;
    if (named) {                                 /* the chord, in the middle */
        if ((ch_age < 200u || (ch_age >= 400u && ch_age < 600u)) && text_w(&FONT_L, nm) <= 92) {   /* (big, small, big,
                                                                                         * small: a ping-pong) */
            text_c(SCX, SCY - 16, &FONT_L, nm, ch_c);
        } else if (text_w(&FONT_C, nm) <= 66) {  /* (the bigger face, the rings behind it; a long name, smaller) */
            text_c(SCX, SCY - 11, &FONT_C, nm, ch_c);
        } else if (text_w(&FONT_B, nm) <= 72) {
            text_c(SCX, SCY - 8, &FONT_B, nm, ch_c);
        }
        else
            text_c(SCX, SCY - 6, &FONT_XS, nm, ch_c);
        if (en_following) {                      /* (SESH) a leader's chord: its own place in its Loop means nothing */
            cv_round(SCX - 12, SCY + 14, 24, 11, 3, K_BG);
            text_c(SCX, SCY + 11, &FONT_XS, "SESH", K_DIM);
        } else if ((proj.par[P_PMODE] & EN_PLOOP) && en_prog_pos >= 0 && prog_count()) {   /* Loop: where it is ("2/4") */
            char t[8];
            t[0] = (char)('1' + en_prog_pos), t[1] = '/', t[2] = (char)('0' + prog_count()), t[3] = 0;
            cv_round(SCX - 12, SCY + 14, 24, 11, 3, K_BG);     /* (1.4.1) clear of the orbits' dots: it is small */
            text_c(SCX, SCY + 11, &FONT_XS, t, K_DIM);
        }
    }
    {   /* top left: the phrase's section and its eight bars; under it, the mode the keys are in */
        char t[12];
        int b;
        caps(t, EN_SEC_NAME[en_section], sizeof t);
        cv_text(8, 2, &FONT_XS, t, en_section == EN_SEC_FLOW ? K_DIM : K_ACC);
        for (b = 0; b < 8; b++) {                /* (1.3.0: bars 4 and 8, the B bars, whiter) */
            const int bb = (b == 3 || b == 7) && !ui.lock, lit = en_playing && b <= en_phrase_bar;   /* (Lock: all alike) */
            uint16_t c = lit ? (bb ? K_TEXT : K_DIM) : (bb ? K_DIM : K_LINE);   /* (B bars: ahead, as bright as one played) */
            if (!b)                              /* (1.8.2) in ogham: a stem, a stroke a bar under it, the B bars across it */
                cv_rect(7, 22, 43, 1, K_LINE);
            cv_rect(10 + b * 5, bb ? 19 : 23, 2, bb ? 8 : 4, c);
        }
    }
    {   /* (1.3.0) top right: the page's name (PERFORM's too); to its left, LOCK and SOLO while on */
        char pn[16];
        int32_t x;
        int k;
        caps(pn, VIEW_NAME[ui.view], sizeof pn);
        x = 232 - text_w(&FONT_US, pn);          /* (1.3: the uncial hand) */
        cv_text(x, 10, &FONT_US, pn, K_ACC);
        triskele((float)x - 11.0f, 20.0f, 4.0f, 1.5f, 1.6f, 1.0f, K_EIRE);   /* (AISLING) a small green triskele before
                                                  * its name (1.8.2: every page's, the user's; it was the main page's) */
        x -= 20;
        if (ui.view == V_DUB && ui.day)          /* (1.4) the day on: its sun or moon */
            draw_sun();
        for (k = 0; k < NROUND; k++)             /* (under it, the round's dots, in the panel's order: FX ENV LFO GLO
                                                  * HOME SAVE ARP SEQ) */
            cv_round(212 - NROUND * 6 + 2 + k * 6, 31, 4, 4, 2, PAGE_ORDER[k] == page_of(ui.view) ? K_ACC : K_LINE);
        if (ui.solo) {                           /* (a solo on, in PERFORM or kept after it) */
            x -= 6 + text_w(&FONT_XS, "SOLO");
            cv_text(x, 14, &FONT_XS, "SOLO", K_CLAP);
        }
    }
    cv_text(232 - text_w(&FONT_XS, AISLING_BY), -2, &FONT_XS, AISLING_BY, K_DIM);   /* (the user's: over the page) */
    {   /* hold and Lock, in red, after the section's name (top left) */
        char t[12];
        int32_t x;
        caps(t, EN_SEC_NAME[en_section], sizeof t);
        x = 8 + text_w(&FONT_XS, t) + 6;
        if (en_frozen) {
            cv_text(x, 2, &FONT_XS, "hold", K_FROST);
            x += text_w(&FONT_XS, "hold") + 6;
        }
        if (ui.lock)
            cv_text(x, 2, &FONT_XS, "lock", K_FROST);
    }
    if (draw_meters())
        moving = 1;
    draw_duck();
    {   /* (BERLIN) a sound page: its brightness knob's filter, moved by the filter motion, said under the lanes */
        int layer;
        float per;
        if (bright_of(ui.view, &layer, &per) >= 0 && fm_fabsf(en_fo[layer]) >= 0.1f) {
            char t[32], *q = t;
            const int dark = en_fo[layer] < 0.0f, tenths = (int)(fm_fabsf(en_fo[layer]) * 10.0f + 0.5f);
            const char *w = dark ? "DARKER " : "BRIGHTER ", *w2 = " OCT";   /* (1.8.2) under the chord's ring, a line */
            while (*w)
                *q++ = *w++;
            *q++ = dark ? '-' : '+';
            *q++ = (char)('0' + tenths / 10 % 10), *q++ = '.', *q++ = (char)('0' + tenths % 10);
            while (*w2)
                *q++ = *w2++;
            *q = 0;
            cv_text(232 - text_w(&FONT_XS, t), 104, &FONT_XS, t, K_ACC);
        }
    }
    draw_oct(now);
    draw_card(now);
    draw_flash(now);
    cv_blit(0, MAIN_Y);
}

/* the knob strip (X0X's): a rule with the page's name and five page dots at its right end; under
 * it a cell a knob: its name, a ring (or pips, for a switch of a few positions), the value. The
 * knob being turned is drawn on a tint. Only redrawn when what it shows changes (the rings cost a
 * square root and an arctangent per pixel). */
static void draw_knobs(void)
{
    uint32_t h = hash(2166136261u, ui.view | (uint32_t)ui.touched << 8), i;
#ifdef AISLING_FX
    if (PED_FACE && !grid_up() && plat_ms() >= ui.sel_until) {
        draw_ped_foot();
        return;
    }
    h = hash(h, (uint32_t)en_pedal | (uint32_t)en_chain << 8);
#endif
    if (view_voice(ui.view) >= 0)
        h = hash(h, (uint32_t)proj.par[view_voice(ui.view)]);
    if (ui.view == V_CHORDS)
        h = hash(h, (uint32_t)proj.par[P_PMODE]);
    if (atm_view(ui.view))
        h = hash(h, (uint32_t)proj.par[P_NCHAR]);
    if (ui.view == V_MIX)
        h = hash(h, ui.mutes);
    if (ui.view == V_SETUP)
        h = hash(h, 0x534C50u ^ sl.set ^ (uint32_t)jr.stay << 8);
    if (ui.view == V_DUB)                        /* (1.2) Evolve's timing, lit while Evolve is above 40 */
        h = hash(h, 0x455642u ^ (uint32_t)evb() << 1 ^ (uint32_t)(proj.par[P_EVOLVE] > 40));
    int now_touch = plat_ms() < ui.touch_until, sel_on = ui.view == V_DUB && plat_ms() < ui.sel_until;
    for (i = 0; i < 4; i++)
        h = hash(h, (uint32_t)knob_get(view_knob(ui.view, i)));
    if (sel_on)
        h = hash(h, 0x53454Cu ^ (uint32_t)(knob_get(K_ENERGY) + 64) << 24);
    h = hash(h, (uint32_t)now_touch | (uint32_t)(knob_dot(ui.view) + 1000) << 1);   /* (the filter's dot moving) */
    if (h == ui.sig[2])
        return;
    ui.sig[2] = h;
    cv_begin(240, KNB_H, K_BG);
    {   /* the rule; at its right end, where you are: the page, then the dots */
        char t[12];
        int k;
        int32_t xd = 237 - NROUND * 6, xt;
        int32_t x0 = 4;
        if (view_voice(ui.view) >= 0 || ui.view == V_CHORDS || atm_view(ui.view)) {   /* a layer's page: its voice, at the rule's start;
                                                                   * the Chords page: the walk's; Noise: its character */
            char vn[12];
            if (ui.view == V_CHORDS || atm_view(ui.view)) {
                const char *w = ui.view != V_CHORDS ? EN_NCHAR_NAME[proj.par[P_NCHAR] % EN_NNCHAR]
                                                  : EN_WALK_NAME[(proj.par[P_PMODE] & 3) % EN_NWALK];
                int j;
                for (j = 0; j < 11 && w[j]; j++)
                    vn[j] = w[j];
                vn[j] = 0;
            } else {
                en_param_text(view_voice(ui.view), proj.par[view_voice(ui.view)], vn);
            }
            caps(t, vn, sizeof t);
            x0 = cv_text(6, -1, &FONT_XS, t, K_DIM) + 5;
        } else if (ui.view == V_SETUP) {         /* (1.1) Setup: the sleep timer (ALGORITHM's), at the rule's start */
            x0 = cv_text(6, -1, &FONT_XS, "SLEEP", K_DIM) + 4;
            x0 = cv_text(x0, -1, &FONT_XS, SLEEP_NAME[sl.set], sl.set ? K_ACC : K_DIM) + 7;
#ifndef AISLING_FX
            x0 = cv_text(x0, -1, &FONT_XS, "JOURNEY", K_DIM) + 4;   /* (1.4) and the journey's stay (SELECT's) */
            x0 = cv_text(x0, -1, &FONT_XS, JR_NAME[jr.stay], jr.stay ? K_ACC : K_DIM) + 5;
#endif
        }
#ifndef AISLING_FX                               /* (FX-1: nothing evolves) */
        else if (ui.view == V_DUB && evb()) {  /* (1.2) HOME: Evolve's timing, when it's set (ALGORITHM's); dim while
                                                  * Evolve is 40 or under, so nothing moves */
            x0 = cv_text(6, -1, &FONT_XS, "EVOLVE", K_DIM) + 4;
            x0 = cv_text(x0, -1, &FONT_XS, EVB_NAME[evb()], proj.par[P_EVOLVE] > 40 ? K_ACC : K_DIM) + 5;
        }
#endif
        if (sel_on) {                            /* (HOME) SELECT turning: Energy, its value and a bar from the
                                                  * middle (as PERFORM's knob, -50..50), the rule's whole width */
            char v[8];
            const int en = knob_get(K_ENERGY);
            knob_text(K_ENERGY, v);
            cv_rect(0, 0, 240, 12, K_BG);
            xt = cv_text(6, -1, &FONT_XS, "ENERGY", K_TEXT) + 5;
            xt = cv_text(xt, -1, &FONT_XS, v + (v[0] == '+'), K_ACC) + 6;
            cv_round(xt, 3, 50, 5, 2, K_LINE);
            if (en)
                cv_round(en > 0 ? xt + 25 : xt + 25 + en / 2, 3, (en > 0 ? en : -en) / 2 + 1, 5, 2, K_ACC);
            cv_rect(xt + 25, 2, 1, 7, K_TEXT);
            xt += 56;
            if (xt < 234)
                plait(xt, 234, 5, K_LINE);
        } else if (now_touch && ui.touched >= 0 && ui.touched < 4) {   /* a knob turning: what it does, the rule's
                                                                          * whole width */
            char hp[48];
            caps(hp, knob_help(ui.view, ui.touched), sizeof hp);
            cv_rect(0, 0, 240, 12, K_BG);
            xt = cv_text(6, -1, &FONT_XS, hp, K_TEXT) + 5;
            if (xt < 234)
                plait(xt, 234, 5, K_LINE);
        } else {
            int at = 0, n = page_dots(ui.view, &at);
            xt = 234 - n * 8;                    /* (1.3.0: the page's name and the round's dots top right; here the rule,
                                                  * and at its end (0.5) a dot for each page of this button) */
            plait(x0, xt, 5, K_LINE);
            for (k = 0; k < n; k++)
                cv_round(xt + 3 + k * 8, 3, 5, 5, 2, k == at ? K_ACC : K_LINE);
            (void)xd;
        }
    }
    for (i = 0; i < 4; i++) {
        const int moff = ui.view == V_MIX && (ui.mutes & LAYER_MUTE[i]) == LAYER_MUTE[i];   /* (the mix: a muted
                                                                                       * layer grey, its level kept) */
        int k = view_knob(ui.view, i), lo, hi, v, hot = now_touch && ui.touched == (int)i;
        int32_t x = (int32_t)i * 60, cx = x + 30;
        char t[16];
        const uint16_t MIXC[4] = {K_PAD, K_BELL, K_BASS, K_PULSE};   /* (the Mix page: the layers' colours) */
        uint16_t bg = hot ? K_PANEL : K_BG, fill = moff ? K_LINE : ui.view == V_MIX ? MIXC[i] : hot ? K_ACC : K_PAD;
        if (k == K_NONE)
            continue;
        if (i)
            cv_rect(x, 26, 1, 36, K_LINE);       /* (1.4.1) from under the names: TRANSPOSE (57 px of its 60)
                                                  * ran into it (the host's knobfit) */
        if (hot)
            cv_round(x + 3, 11, 54, 57, 6, K_PANEL);
        knob_range(k, &lo, &hi);
        v = knob_get(k);
        caps(t, knob_label(ui.view, i), sizeof t);
        text_c(cx, 12, &FONT_XS, t, hot ? K_TEXT : K_DIM);
        if (k == K_SAVE) {                       /* (Save: a dot, lit while there's something to save) */
            cv_disc(cx, 37, 5, v ? K_ACC : K_LINE);
        } else if (k != K_CPU && hi - lo < 10) { /* a switch: its positions as pips (up to ten) */
            int n = hi - lo + 1, j, pw = n > 6 ? 3 : n > 4 ? 6 : 9, gap = n > 6 ? 2 : 3, w0 = n * (pw + gap) - gap;
            for (j = 0; j < n; j++)
                cv_round(cx - w0 / 2 + j * (pw + gap), 33, pw, 8, 2, j == v - lo ? fill : K_LINE);
        } else if (k != K_CPU) {
            arc(cx, 37, 12, hi > lo ? (float)(v - lo) / (float)(hi - lo) : 0.0f, K_LINE, fill, bg, lo < 0);
            if (knob_dot(ui.view) > -999 && (int)i == bright_of(ui.view, &(int){0}, &(float){0.0f}) && hi > lo) {
                /* (BERLIN) the filter motion: where the filter is now, a cyan dot on the ring */
                const float a = (0.375f + 0.75f * (float)(knob_dot(ui.view) - lo) / (float)(hi - lo)) * FM_TWO_PI;
                cv_disc(cx + (int32_t)(fm_cosf(a) * 12.0f + 0.5f), 37 + (int32_t)(fm_sinf(a) * 12.0f + 0.5f), 2, K_ACC);
            }
            if (k == P_MOTION) {                 /* (Motion's three regions: the loop held, variations, Breaks) */
                arc_mark(cx, 37, 12, 0.4f, K_TEXT);
                arc_mark(cx, 37, 12, 0.7f, K_TEXT);
            }
        }
        knob_text(k, t);
        text_c(cx, 50, &FONT_B, t + (t[0] == '+'), moff ? K_DIM : hot ? K_ACC : K_TEXT);   /* (the user: no plus, "1";
                                                  * the font's thin plus read as a minus; the reader still says it) */
    }
    cv_blit(0, KNB_Y);
}

static void leds(void)
{
    uint32_t b = 0, k = 0, i, ap = pool_abs();
    if (VIEW_BTN[page_of(ui.view)] != B_NONE && ((parent_of(ui.view) < 0 && ui.view != V_KEY && ui.view != V_TUNE && ui.view != V_ESND && ui.view != V_NSND2 && ui.view != V_AMOVE) || (plat_ms() / 300u) & 1u))
        b |= 1u << VIEW_BTN[page_of(ui.view)];   /* (a sound page, or Key: its button blinks) */
    if (en_playing)
        b |= 1u << B_PLAY;
    if (en_frozen)
        b |= 1u << B_REC;
    if (ui.view == V_PAT && !ui.perf && !grid_up()) {   /* the Pattern page: the lane's steps on the white keys */
        uint32_t p = lane_steps(ui.lane);
        for (i = 0; i < 16; i++)
            if (p >> i & 1u)
                k |= 1u << STEP_KEY[i];
    } else if (ui.view == V_CHORDS && !ui.perf && !grid_up()) {   /* the Chords page: the slot's root (if it has one) */
        if (!slot_is_gap(ui.slot)) {
            int r = proj.par[P_CR0 + ui.slot], q, x;
            if (slot_is_walk(ui.slot))
                walk_written(ui.slot, &r, &q, &x);
            for (i = 0; i < NKEYS; i++)
                if ((5u + i) % 12u == (uint32_t)r)
                    k |= 1u << i;
        }
    } else if (grid_up()) {                      /* the grid: each group's first key, and the effects held */
        for (i = 0; i < EN_NFX; i++)
            if (!(i & 3) || (ui.fx >> i & 1u))
                k |= 1u << FX_KEY[i];
    } else if (ui.perf) {                        /* PERFORM: each effect's key lit, dark while held, blinking latched */
        const int blink = (plat_ms() / 250u) & 1u;
        b |= 1u << B_SEL;
        for (i = 0; i < PERF_N; i++) {
            if (PKEY[i].d == PK_SOON || ((ui.pheld | ui.pcc) >> i & 1u))
                continue;
            if (!(ui.platch >> i & 1u) || blink)
                k |= 1u << i;
        }
    } else if (proj.leds) {                      /* (BERLIN) the white key of the note the Lead sounds */
        const int d = en_lead_deg;
        (void)ap;
#ifndef AISLING_FX
        int bk;
#endif
#ifdef AISLING_FX
        (void)d;
        int q;
        for (q = 1; q < EN_NPED; q++)            /* (the pedals on; Snail's two, while they have something to do) */
            if (en_chain >> q & 1u)
                k |= 1u << STEP_KEY[q - 1];
        if (en_chain >> 2 & 1u)
            k |= (en_ped_kept ? 0u : 1u << STEP_KEY[15]) | (en_ped_kept || (en_pedal == 2 && en_ped_wah > 0.01f) ? 1u << STEP_KEY[14] : 0u);
#else
        if (d >= 0 && d < 16)
            k |= 1u << STEP_KEY[d];
#endif
#ifndef AISLING_FX
        for (bk = 0; bk < NBLACK; bk++)          /* (the user: the black keys lit, the effects apart from the Lead's
                                                  * white keys; one dark while its effect is held, as PERFORM's moves) */
            if (!(BLACK_DO[bk] >= 100 ? ui.mv & (BLACK_DO[bk] - 100) : ui.bfx >> BLACK_DO[bk] & 1u))
                k |= 1u << BLACK_KEY[bk];
#endif
    }
    if (ui.btn >> B_HOME & 1u) {                 /* (0.5) HOME held: what OCT- and OCT+ can do now */
        if (ud.un)
            b |= 1u << B_OCTDN;
        if (ud.rn)
            b |= 1u << B_OCTUP;
    } else {   /* (the user, 2026-10-28) a layer's page: OCT+ lit while its octave is above its home (oct_home), OCT- below */
        const int l = oct_layer(ui.view);
        if (l >= 0 && LAYER_OCT[l] != NO_OCT) {
            const int v = knob_get(LAYER_OCT[l]);
            if (v != ui.oct_home[l])
                b |= 1u << (v > ui.oct_home[l] ? B_OCTUP : B_OCTDN);
        }
    }
#ifdef AISLING_FX
    b &= FX_BTNS;                                /* (FX-1: only what does something) */
#endif
    plat_glow(proj.leds == 1);
    link_lit_b = b, link_lit_k = k;
    plat_leds(b, k);
}

/* AUTOSAVE: a few seconds after a change, while resting and quiet, nothing touched (a flash erase
 * silences the audio for a moment: never while the garden grows; SAVE saves then) */
#define AUTOSAVE_QUIET 4000u
static void autosave(void)
{
    uint32_t now = plat_ms();
    if (!ui.dirty || en_playing || ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_QUIET || en_pad_level > 0.01f)
        return;
    if (project_save() == 0) {
        ui.dirty = 0;
        ui.saved_t = now;
    }
}

/* ------------------------------------------------------ screen reader --- */
/* The screen as text for a screen reader on the computer (announce.c; fm1-reader): a page once it settles,
 * with its knobs; a knob's value as it turns; the chord as it moves (queued: the
 * garden moves it by itself, every 20 s at the quickest); growing and resting from MIDI, and a MIDI clock
 * arriving or going; what a button did (say). WHERE (the reader asks, or it has just started listening) is
 * the whole screen in two: the page, its knobs and the header, then the garden (the chord, the scale).
 * Nothing is built while no reader listens. */
static struct {
    uint8_t view, ext, started;
    int16_t val[4];
    uint32_t chord;                            /* the chord's name, hashed */
} sp;
static char sp_buf[ANN_MAX + 1];
static uint32_t sp_n;
/* (the user, 2026-10-28) Filter, Wet and Energy as the engine moves them (Motion's, or back to 0 for a new piece),
 * into their knobs once it has taken every turn sent (a turn in flight never undone): shown, not said (the reader's
 * copy moved with them) */
static void mac_take(void)
{
    int i, j, v;
    for (i = 0; i < EN_MAC_SPACE; i++)
        if ((v = en_macro_now(i)) != EN_MAC_BUSY && v != ui.mac[i]) {
            ui.mac[i] = (int8_t)v;
            for (j = 0; j < 4; j++)
                if (view_knob(sp.view, j) == K_FILTER + i)
                    sp.val[j] = (int16_t)v;
        }
}
/* the chord names (en_chord_name's, after the root) in words: "m" and "M7" differ only in capitals, which
 * the words file ignores */
static const char *const CHORD_Q[][2] = {
    {"", "major"}, {"m", "minor"}, {"7", "7"}, {"M7", "major 7"}, {"m7", "minor 7"}, {"6", "6"},
    {"m6", "minor 6"}, {"add9", "add 9"}, {"madd9", "minor add 9"}, {"aug", "augmented"}, {"dim", "diminished"},
    {"dim7", "diminished 7"}, {"m7b5", "half diminished"}, {"mM7", "minor major 7"}, {"sus2", "suspended 2"},
    {"sus4", "suspended 4"}, {"7sus4", "7 suspended 4"}, {"5", "5"},
};
#define NCHORD_Q (sizeof CHORD_Q / sizeof CHORD_Q[0])

static void sp_cat(const char *s)
{
    while (*s && sp_n < ANN_MAX)
        sp_buf[sp_n++] = sp_plain(*s++);
    sp_buf[sp_n] = 0;
}
static void sp_int(uint32_t v)
{
    char t[12];
    itoa_u(v, t);
    sp_cat(t);
}
static int sp_same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* a value as it is said: as shown */
static void sp_value(int k)
{
    char t[16];
    knob_text(k, t);
    sp_cat(t);
}
static void sp_knob(int view, int i)           /* "Stabs 30": the name the page gives it, then its value */
{
    sp_cat(knob_label(view, i));
    sp_cat(" ");
    sp_value(view_knob(view, i));
}

static void sp_chord_q(int root, const char *q)   /* "E minor 7" */
{
    uint32_t i;
    sp_cat(EN_NOTE_NAME[root % 12]);
    sp_cat(" ");
    for (i = 0; i < NCHORD_Q; i++)
        if (sp_same(q, CHORD_Q[i][0])) {
            sp_cat(CHORD_Q[i][1]);
            return;
        }
    sp_cat(q);
}
static void sp_chord(void)                     /* the chord in the middle of the garden */
{
    char nm[16];
    const char *q = chord_now(nm), *r = EN_NOTE_NAME[en_chord_root % 12u];
    while (*r && *q == *r)
        q++, r++;
    sp_chord_q(en_chord_root % 12u, q);
}

/* the page: its name and its knobs; all: the header too (the piece, its key, the tempo, playing or resting) */
static void sp_page(int all)
{
    int i;
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(VIEW_NAME[ui.view]);
    sp_cat(" page");
    if (atm_view(ui.view)) {
        sp_cat(", character ");
        sp_cat(EN_NCHAR_NAME[proj.par[P_NCHAR] % EN_NNCHAR]);
    } else if (view_voice(ui.view) >= 0) {
        char vn[12];
        en_param_text(view_voice(ui.view), proj.par[view_voice(ui.view)], vn);
        sp_cat(", voice ");
        sp_cat(vn);
    }
    if (ui.view == V_CHORDS) {
        sp_cat(", walk ");
        sp_cat(EN_WALK_NAME[(proj.par[P_PMODE] & 3) % EN_NWALK]);
    }
    if (ui.view == V_SETUP) {                    /* (1.1) the sleep timer */
        sp_cat(", ");
        sp_cat(SLEEP_SAID[sl.set]);
#ifndef AISLING_FX
        sp_cat(", ");
        sp_cat(JR_SAID[jr.stay]);
#endif
    }
    if (ui.view == V_DUB && evb()) {             /* (1.2) Evolve's timing */
        sp_cat(", ");
        sp_cat(EVB_SAID[evb()]);
    }
    for (i = 0; i < 4; i++) {
        if (view_knob(ui.view, i) == K_NONE)
            continue;
        sp_cat(i ? ", " : ": ");
        sp_knob(ui.view, i);
    }
    if (!all)
        return;
#ifdef AISLING_FX
    sp_cat(". Pedal ");
    sp_cat(PED_NAME[en_pedal]);
    return;                                      /* (no key, no tempo) */
#else
    sp_cat(". Piece ");
    sp_cat(piece_name(proj.piece));
#endif
    sp_cat(", ");
    sp_cat(EN_NOTE_NAME[proj.par[P_ROOT]]);
    sp_cat(" ");
    sp_cat(mode_name());
    if (en_ext) {
        sp_cat(", tempo EXT");
    } else if (ui.view != V_KEY) {             /* (the Key page's first knob says it) */
        sp_cat(", tempo ");
        sp_int((uint32_t)proj.par[P_TEMPO]);
    }
    sp_cat(sp_tp.playing ? ", playing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (ui.view == V_SETUP) {
        sp_cat(". CPU ");
        sp_int(plat_cpu_pct());
        sp_cat("%, peak ");
        sp_int(plat_cpu_peak());
        sp_cat("%");
        if (plat_usb_power()) {
            sp_cat(", on USB power");
        } else if (plat_battery() >= 0) {
            sp_cat(", battery about ");
            sp_int((uint32_t)batt_pct());
            sp_cat("%");
        }
        if (plat_xruns()) {
            sp_cat(", ");
            sp_int(plat_xruns());
            sp_cat(" dropouts");
        }
    }
}

/* the main screen: the chord and how far to the next, the section, the scale from the root up ("F and F
 * sharp": one letter's two notes joined, so they are heard as two) */
static void sp_garden(void)
{
    uint32_t ap = pool_abs();
    int i, last = -1;
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Chord ");
    sp_chord();
    if (en_frozen) {
        sp_cat(", hold");
    } else if (en_drift_bars(proj.par[P_DRIFT])) {
        sp_cat(", next chord ");
        sp_int((uint32_t)(fm_clampf(en_drift, 0.0f, 1.0f) * 100.0f + 0.5f));
        sp_cat("% of the way");
    } else {
        sp_cat(", held");
    }
    sp_cat(". Section ");
    sp_cat(EN_SEC_NAME[en_section]);
    {   /* (BERLIN) on a sound page: where its brightness knob's filter is moved ("Cutoff moving darker, about -1 octave") */
        int layer;
        float per;
        const int k = bright_of(ui.view, &layer, &per);
        if (k >= 0 && fm_fabsf(en_fo[layer]) >= 0.25f) {
            const int oct = (int)(fm_fabsf(en_fo[layer]) + 0.5f);
            sp_cat(". ");
            sp_cat(knob_label(ui.view, k));
            sp_cat(en_fo[layer] < 0.0f ? " moving darker, about " : " moving brighter, about ");
            if (oct) {
                sp_cat(en_fo[layer] < 0.0f ? "-" : "+");
                sp_int((uint32_t)oct);
                sp_cat(oct == 1 ? " octave" : " octaves");
            } else {
                sp_cat("half an octave");
            }
        }
    }
    sp_cat(". Scale");
    for (i = 0; i < 12; i++) {
        int pc = (proj.par[P_ROOT] + i) % 12;
        if (ap >> pc & 1u) {
            sp_cat(last < 0 ? " " : EN_NOTE_NAME[last][0] == EN_NOTE_NAME[pc][0] ? " and " : ", ");
            sp_cat(EN_NOTE_NAME[pc]);
            last = pc;
        }
    }
}


static void sp_piece_text(void)                /* "PIECE Timewind, D Minor, tempo 96" */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("PIECE ");
    sp_cat(piece_name(proj.piece));
    sp_cat(", ");
    sp_cat(EN_NOTE_NAME[proj.par[P_ROOT]]);
    sp_cat(" ");
    sp_cat(mode_name());
    sp_cat(", tempo ");
    sp_int((uint32_t)proj.par[P_TEMPO]);
}
static void sp_piece(void)
{
    if (!ann_on())
        return;
    sp_piece_text();
    ann_say(sp_buf, 0, ANN_NOW);
    sp_said = 1;
}

static uint32_t sp_chord_sig(void)
{
    char nm[16];
    const char *s = chord_now(nm);
    uint32_t h = 2166136261u;
    while (*s)
        h = hash(h, (uint8_t)*s++);
    return h;
}
static void sp_snap(void)
{
    int i;
    for (i = 0; i < 4; i++)
        sp.val[i] = (int16_t)knob_get(view_knob(ui.view, i));
    sp.view = ui.view;
    sp.ext = en_ext;
    sp.chord = sp_chord_sig();
}

static void speak(void)
{
    uint32_t now = plat_ms(), c;
    int where = ann_where(), i, changed = -1;
    if (!ann_on()) {
        sp.started = 0;
        sp_said = 0;
        return;
    }
    if (!sp.started || where) {                       /* everything on the screen, in two */
        sp.started = 1;
        sp_snap();
        sp_page(1);
        ann_say(sp_buf, 0, ANN_NOW);
        sp_garden();
        ann_say(sp_buf, 0, 0);
        sp_said = 0;
        return;
    }
    if (sp_said) {                                    /* a button said what it did (and what it changed) */
        sp_said = 0;
        sp_snap();
        return;
    }
    if (en_playing != sp_tp.playing && now - sp_tp.play_t > 150u) {   /* MIDI start / stop */
        sp_tp.playing = en_playing;
        ann_say(en_playing ? "PLAYING" : "RESTING", 0, 0);
    }
    if (en_ext != sp.ext) {                           /* a MIDI clock arrived, or stopped */
        sp.ext = en_ext;
        sp_n = 0;
        sp_cat("Tempo ");
        if (en_ext)
            sp_cat("EXT");
        else
            sp_int((uint32_t)proj.par[P_TEMPO]);
        ann_say(sp_buf, 0, 0);
    }
    if (ui.view != sp.view) {                         /* a new page: said when it settles */
        sp_snap();
        sp_page(0);
        ann_later(sp_buf, ANN_NOW, 200u, now);
        return;
    }
    for (i = 0; i < 4; i++) {                         /* a knob turning */
        int v = knob_get(view_knob(ui.view, i));
        if (v != sp.val[i]) {
            sp.val[i] = (int16_t)v;
            if (changed < 0)
                changed = i;
        }
    }
    if (changed >= 0) {
        sp_n = 0;
        sp_knob(ui.view, changed);
        ann_later(sp_buf, ANN_NOW, 120u, now);
    }
    c = sp_chord_sig();
    if (c != sp.chord) {                              /* the chord moved: queued, after what is being said */
        sp.chord = c;
        sp_n = 0;
        sp_cat("Chord ");
        sp_chord();
        ann_say(sp_buf, 0, 0);
    }
}

#ifdef EN_HOST
/* every page, knob value, chord and message as a screen reader gets them (the "speakdump"
 * command): KIND <tab> the text sent (fm1-reader/tools/audit.mjs puts it in words with web/words/ and checks it) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"NEXT CHORD", "ON THE BAR"}, {"NEXT CHORD", 0}, {"RESTING", 0},
                                         {"PLAYING", 0}, {"HOLD", "ON"}, {"HOLD", "OFF"}, {"SAVED", 0},
                                         {"PERFORM", "ON"}, {"PERFORM", "OFF"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    uint8_t keep_ext = en_ext, keep_frozen = en_frozen, keep_rest = en_pulse_rest, keep_sec = en_section;
    int v, i, x, lo, hi;
    char t[48];
    for (v = 0; v < NVIEWS; v++) {
        ui.view = (uint8_t)v;
        sp_page(0);
        sp_print("SCREEN", sp_buf);
        for (i = 0; i < 4; i++) {
            int k = view_knob(v, i);
            knob_range(k, &lo, &hi);
            for (x = lo; x <= hi; x++) {
                if (k < P_NPARAMS)
                    proj.par[k] = (int16_t)x;
                else if (k == K_SLOT)
                    ui.slot = (uint8_t)x;
                else if (k == K_SCR)
                    proj.light = (uint8_t)((x + 2) % 3);
                else if (k == K_DAY)
                    ui.day = (uint8_t)(x == hi ? 0 : x);   /* (left off) */
                else if (k == K_JRP)
#ifdef AISLING_FX
                    en_pedal = x + 1;
#else
                    ui.jr_cur = (uint8_t)x;
#endif
                else if (k == K_JRIN)
                    ui.jr_out = (uint8_t)(x ? 0 : 1u << ui.jr_cur);
                else if (k == K_CQ || k == K_CX)
                    proj.par[(k == K_CQ ? P_CQ0 : P_CX0) + ui.slot] = (int16_t)x;
                else if (k == K_LANE)
                    ui.lane = (uint8_t)x;
                else if (k == K_LCH)
                    proj.par[P_SCH0 + lane_seq(ui.lane)] = (int16_t)x;
                else
                    proj.leds = (uint8_t)x;
                sp_n = 0;
                sp_knob(v, i);
                sp_print("KNOB", sp_buf);
            }
            proj = keep;
        }
    }
    for (x = 0; x < 8; x++) {                         /* WHERE: playing, resting, unsaved, a clock, held, custom */
        ui.view = (uint8_t)(x * 3 % NPAGES);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_ext = (uint8_t)(x == 3);
        en_frozen = (uint8_t)(x == 5);
        en_pulse_rest = (uint8_t)(x == 2);
        en_section = (uint8_t)(x % EN_NSEC);
        proj.pool = x == 6 ? 0xFFFu : x == 7 ? 0x91u : keep.pool;
        proj.par[P_ROOT] = (int16_t)(x * 5 % 12);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_garden();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    ui.dirty = keep_dirty;
    sp_tp.playing = keep_play;
    en_ext = keep_ext;
    en_frozen = keep_frozen;
    en_pulse_rest = keep_rest;
    en_section = keep_sec;
    ui.view = keep_view;
    for (x = 0; x < 12; x++)
        for (i = 0; i < (int)NCHORD_Q; i++) {
            sp_n = 0;
            sp_cat("Chord ");
            sp_chord_q(x, CHORD_Q[i][0]);
            sp_print("CHORD", sp_buf);
        }
    for (i = 0; i < (int)(sizeof MSG / sizeof MSG[0]); i++) {
        msg_text(MSG[i][0], MSG[i][1], t);
        sp_print("MSG", t);
    }
    for (i = 0; i < (int)(sizeof WARN / sizeof WARN[0]); i++) {
        msg_text(WARN[i][0], WARN[i][1], t);
        sp_print("WARN", t);
    }
    for (x = 10; x < LPERF_N; x++) {
        msg_text("SOLO", LPERF_NAME[x], t);
        sp_print("MSG", t);
        msg_text(LPERF_NAME[x], "SOLO OFF", t);
        sp_print("MSG", t);
    }
    msg_text("SOLO", "OFF", t);
    sp_print("MSG", t);
    for (x = 0; x < 10; x++) {
        msg_text(LPERF_NAME[x], x < 5 ? "OFF" : 0, t);
        sp_print("MSG", t);
        if (x < 5) {
            msg_text(LPERF_NAME[x], "ON", t);
            sp_print("MSG", t);
        }
    }
    for (x = 0; x < PERF_N; x++) {               /* (1.3) PERFORM's keys, the ones to come too */
        msg_text(PKEY[x].name, 0, t);
        sp_print("MSG", t);
    }
    msg_text("LATCH", "ON", t);
    sp_print("MSG", t);
    msg_text("LATCH", "OFF", t);
    sp_print("MSG", t);
    msg_text("LATCH", "CLEAR", t);
    sp_print("MSG", t);
    for (x = 0; x < EN_NMODES; x++) {
        msg_text("MODE", EN_MODE_NAME[MODE_ORDER[x]], t);
        sp_print("MSG", t);
    }
    for (x = 0; x < NSLEEP; x++)                 /* (1.1) the sleep timer: said in words, not the screen's */
        sp_print("MSG", SLEEP_SAID[x]);
    sp_print("MSG", "sleeping");
    sp_print("MSG", "awake");
    for (x = 0; x < NLAYER; x++) {                    /* OCT- / OCT+: a level, a mute */
        msg_text(LAYER_NAME[x], "55", t);
        sp_print("MSG", t);
        msg_text(LAYER_NAME[x], "MUTED", t);
        sp_print("MSG", t);
        msg_text(LAYER_NAME[x], "ON", t);
        sp_print("MSG", t);
    }
    for (x = 90; x <= 140; x += 25) {
        char o[8];
        itoa_u((uint32_t)x, o);
        msg_text("TEMPO", o, t);
        sp_print("MSG", t);
    }
    for (x = 0; x < NPIECES; x++) {
        project_piece(x);
        sp_piece_text();
        sp_print("MSG", sp_buf);
        msg_text("RESET", piece_name(x), t);
        sp_print("MSG", t);
    }
    proj = keep;
    sp_print("MSG", "Tempo EXT");
    sp_print("MSG", "Tempo 122");
}
#endif

void ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    memset(&sl, 0, sizeof sl);                   /* (1.1) the sleep timer: off at every start */
    ui_gain_q12 = 4096u;
    plat_screen(1);
    ui.touched = -1;
    oct_home_take();
    undo_clear();
    lcd_fill(0, 0, 240, 240, K_BG);
    if (!en_playing)
        en_play(1);                              /* it plays from the start */
#ifdef AISLING_FX
    if (proj.par[P_MIDI]) {                      /* (FX-1: the piece underneath sends no notes and no clock) */
        proj.par[P_MIDI] = 0;
        en_set(P_MIDI, 0);
    }
#endif
    sp_tp.playing = 1;
    sp_tp.play_t = plat_ms();
}

#include "link.c"
#ifndef EN_WEB
#include "run4.c"                                /* (RUN4 CTL) the FM-1 as RUN4's controller: OCT- + OCT+ tapped */
#else
#define run4_frame_tick() 0                      /* (not in the emulator or the editor) */
#define run4_input_tick() 0
#endif

/* (1.1) the sleep timer (SLEEP, above), each frame */
static uint32_t later(uint32_t a, uint32_t b) { return (int32_t)(a - b) > 0 ? a : b; }
static void sleep_fall(void)                     /* the music stopped as PLAY stops it; dark */
{
    sl.asleep = 1;
    sl.was_playing = (uint8_t)(en_playing != 0);
    if (en_playing) {
        sp_tp.playing = 0;
        sp_tp.play_t = plat_ms();
        en_play(0);
    }
    if (ann_on()) {
        ann_say("sleeping", 0, ANN_NOW);
        sp_said = 1;
    }
    plat_glow(0);
    plat_leds(0, 0);
    link_lit_b = link_lit_k = 0;
    lcd_fill(0, 0, 240, 240, 0);                 /* (black, and black again when it wakes, until the frame draws) */
    plat_screen(0);                              /* (the panel's own sleep: not the backlight, plat_fm1.c) */
}
static void sleep_wake(void)
{
    const uint32_t now = plat_ms();
    sl.asleep = 0;
    sl.waking = 1;
    sl.quiet_t = now;
    ui.act_t = ui.turn_t = now;                  /* (the time starts again) */
    memset(ui.sig, 0, sizeof ui.sig);            /* every band drawn again */
    lcd_fill(0, 0, 240, 240, K_BG);              /* (drawn before the panel wakes: no old picture flashes up) */
    plat_screen(1);
    if (sl.was_playing && !en_playing) {         /* (as PLAY starts it) */
        sp_tp.playing = 1;
        sp_tp.play_t = now;
        en_seed(now);
        en_play(1);
    }
    if (ann_on()) {
        ann_say("awake", 0, ANN_NOW);
        sp_said = 1;
    }
}
/* the gain (the fade out, the fade back in) and falling asleep: 1 while asleep */
static int sleep_tick(void)
{
    const uint32_t now = plat_ms();
    uint32_t want = 4096u, dt = now - sl.gain_t;
    if (!sl.asleep && sl.set) {
        const uint32_t gone = now - later(ui.act_t, ui.turn_t), span = SLEEP_MIN[sl.set] * 60000u;
        if (gone >= span) {
            sleep_fall();
        } else if (span - gone < SLEEP_FADE) {
            const uint32_t r = span - gone;
            want = r * r / SLEEP_FADE * 4096u / SLEEP_FADE;
        }
    }
    if (sl.asleep)
        want = 0;
    if (want <= ui_gain_q12) {                   /* down: at once (the fade is slow already) */
        ui_gain_q12 = want;
    } else {                                     /* up: the whole way in WAKE_FADE at most */
        const uint32_t up = (dt > WAKE_FADE ? WAKE_FADE : dt) * 4096u / WAKE_FADE;
        ui_gain_q12 = ui_gain_q12 + up < want ? ui_gain_q12 + up : want;
    }
    sl.gain_t = now;
    return sl.asleep;
}
/* the touches while asleep, and just woken: 1, input() is not to see them. Asleep: a new press, key or turn wakes it;
 * MIDI is dropped. Woken: the touch that woke it, and any till nothing has been touched for WAKE_QUIET, held back
 * (the panel's state taken as it is, so its release does nothing either) */
static int sleep_input(void)
{
    uint32_t btn, keys, now;
    int k, turned = 0;
    if (!sl.asleep && !sl.waking)
        return 0;
    now = plat_ms();
    btn = plat_buttons() | link_v_btn, keys = plat_keys() | link_v_keys;
    for (k = 0; k < NE; k++)
        turned |= plat_enc(k) != 0;              /* (taken: a turn that wakes it moves nothing) */
    if (sl.asleep) {
        uint32_t pkt;
        while (plat_midi_in(&pkt))
            ;
        if ((btn & ~ui.btn) || (keys & ~ui.keys) || turned)
            sleep_wake();
    } else {
        midi_in();
        if (btn || keys || turned)
            sl.quiet_t = ui.act_t = now;
        else if (now - sl.quiet_t >= WAKE_QUIET)
            sl.waking = 0;
    }
    ui.btn = btn, ui.keys = keys;
    return 1;
}

static void pal_sync(void)
{
    const uint16_t *want = KPAL[screen_light()];
    if (kpal != want) {
        kpal = want;
        memset(ui.sig, 0, sizeof ui.sig);        /* every band drawn again */
    }
}
/* (1.8) the idle quilt: on the Aisling page, after 10 s with nothing touched, the whole screen turns into patchwork, 8 x 8
 * blocks: (1.8.2) Celtic ones (a knot's crossing, a ringed cross) among traditional pieces (half-square
 * triangle, pinwheel, log cabin, flying geese; bars is still here, unused), each a
 * turn of four. Each piece starts from its own quilt (seeded by the piece: the same each time it comes up); a block is
 * pieced again on each new chord and the whole quilt stitched again at a new section. The fabrics lean green while the
 * Drone leads, orange while the Sequence does. Any knob, key or button brings the page straight back (and still does
 * its job). Half the blocks are gnomes, always upright, scattered so the knots still plait. A picture, so the same fabrics on the light screen. quilt_ok: the host's tests keep it off unless asked. */
#define QUILT_IDLE 20000u /* (1.10: twenty seconds untouched, where 1.8's was ten) */
static uint8_t quilt_ok = 1, quilt_on;
static uint16_t quilt_b[64];                     /* a block: piece 3 bits, turn 2, fabrics a, b, c 3 bits each;
                                                  * a gnome (piece 7): beard pattern, ground, hat, beard, and its hat's tip 2 bits */
static uint32_t quilt_rng, quilt_sig, quilt_chord, quilt_t;
#define QUILT_EVERY 3000u                        /* (the user: a block every 3 seconds, and at each chord) */
static uint8_t quilt_sec;
static const uint16_t QUILT_FAB[9] = {RGB(63, 168, 100), RGB(31, 107, 60), RGB(124, 196, 143), RGB(108, 64, 168),
                                      RGB(240, 138, 44), RGB(196, 96, 26), RGB(246, 178, 107), RGB(245, 241, 230),
                                      RGB(255, 75, 0)};   /* (the last only for a gnome's nose) */
static uint32_t quilt_rand(void)
{
    quilt_rng ^= quilt_rng << 13;
    quilt_rng ^= quilt_rng >> 17;
    quilt_rng ^= quilt_rng << 5;
    return quilt_rng;
}
static uint32_t quilt_fabric(uint32_t lean)     /* lean: 0..100, how green */
{
    if (quilt_rand() % 100u < 8u)
        return 7u;                               /* (a little bainin) */
    return quilt_rand() % 100u < lean ? quilt_rand() % 4u : 4u + quilt_rand() % 3u;
}
/* a gnome's beard and its pattern: pale, so the nose always shows */
static const uint8_t GNOME_BEARD[4] = {7, 2, 7, 6}, GNOME_TRIM[4] = {0, 1, 3, 3};
static int quilt_near(uint32_t i, uint32_t j, int least)   /* two fabrics too alike to lie side by side */
{
    const int p = QUILT_FAB[i], q = QUILT_FAB[j], r = (p >> 11) - (q >> 11), g = (p >> 5 & 63) - (q >> 5 & 63),
              b = (p & 31) - (q & 31);
    return (r < 0 ? -r : r) * 2 + (g < 0 ? -g : g) * 2 + (b < 0 ? -b : b) < least;
}
static uint16_t quilt_gnome(uint32_t lean)
{
    const uint32_t beard = quilt_rand() & 3u, kind = quilt_rand() % 3u, tip = quilt_rand() % 3u, bf = GNOME_BEARD[beard];
    uint32_t hat, ground, n = 0;
    do
        hat = quilt_fabric(lean);
    while ((hat == 7u || quilt_near(hat, bf, 24)) && n++ < 40u);
    n = 0;
    do
        ground = quilt_fabric(lean);
    while ((ground == 4u || quilt_near(ground, hat, 34) || quilt_near(ground, bf, 34)) && n++ < 60u);
    return (uint16_t)(7u | kind << 3 | ground << 5 | hat << 8 | beard << 11 | tip << 14);
}
/* a gnome's pixel, its fabric: hat, nose, beard, ground (centred on 14: the seam has column 29) */
static uint32_t gnome_px(uint16_t k, int u, int v)
{
    const int kind = k >> 3 & 3, tip = (k >> 14) - 1, beard = k >> 11 & 3, x2 = 2 * u - 28, ax = x2 < 0 ? -x2 : x2;
    int trim;
    if (v >= 13 && v <= 17 && ax <= 5)
        return 8u;
    if (v >= 1 && v <= 12) {
        const int half = v >= 11 ? 23 : 2 + (v - 1) * 19 / 10, d = x2 - (v < 6 ? tip * (6 - v) * 3 / 2 : 0);
        if (d >= -half && d <= half)
            return k >> 8 & 7;
    }
    if (v < 13 || v > 27 || ax > (v < 19 ? 20 : 20 - (v - 19) * 2))
        return k >> 5 & 7;
    if (kind == 0)
        trim = (u + v) % 8 < 2 || (u - v + 64) % 8 < 2;                      /* knotwork */
    else if (kind == 1)
        trim = (v - 13) % 5 >= 3;                                            /* stripes */
    else
        trim = (v + (u % 8 < 4 ? u % 8 : 8 - u % 8)) % 6 < 2;                /* zigzag */
    return trim ? GNOME_TRIM[beard] : GNOME_BEARD[beard];
}
static uint16_t quilt_block(uint32_t lean)
{
    if (quilt_rand() & 256u)
        return quilt_gnome(lean);
    const uint32_t a = quilt_fabric(lean);
    uint32_t b = quilt_fabric(lean), c = quilt_fabric(lean), n = 0;
    while (b == a && n++ < 6)
        b = quilt_fabric(lean);
    static const uint8_t PIECE[12] = {1, 1, 1, 1, 6, 6, 6, 6, 0, 2, 4, 5};   /* (1.8.2) two in three Celtic: a knot's
                                                  * crossing, a ringed cross; the rest patchwork */
    while (c == a && n++ < 12)
        c = quilt_fabric(lean);
    return (uint16_t)(PIECE[quilt_rand() % 12u] | (quilt_rand() & 3u) << 3 | a << 5 | b << 8 | c << 11);
}
static uint32_t quilt_lean(void)
{
    const float d = en_layer_act[0], q = en_layer_act[1];
    return d + q > 0.02f ? 15u + (uint32_t)(70.0f * d / (d + q)) : 50u;
}
static void quilt_stitch(void)
{
    int i;
    const uint32_t lean = quilt_lean();
    for (i = 0; i < 64; i++)
        quilt_b[i] = quilt_block(lean);
}
/* a pixel's fabric within its block: u, v 0..29, the block turned first */
static uint32_t quilt_px(uint16_t k, int u, int v)
{
    const int m = k & 7, r = k >> 3 & 3;
    int i, t, w = 0;
    if (m == 7)
        return gnome_px(k, u, v);
    for (i = 0; i < r; i++)
        t = u, u = 29 - v, v = t;
    switch (m) {
    case 0: w = u + v < 30; break;                                           /* half-square triangle */
    case 1: {                                                                /* (1.8.2) a knot's crossing: two bands on the
                                                                              * diagonals, one over the other in the middle,
                                                                              * under it at the corners, so blocks plait */
        const int d1 = (u + v + 1) % 30, d2 = (u - v + 30) % 30, a = d1 < 30 - d1 ? d1 : 30 - d1, b = d2 < 30 - d2 ? d2 : 30 - d2;
        if (u >= 8 && u < 22 && v >= 8 && v < 22)
            w = a <= 3 ? 1 : b <= 3 ? (a <= 5 ? 0 : 2) : 0;
        else
            w = b <= 3 ? 2 : a <= 3 ? (b <= 5 ? 0 : 1) : 0;
        break;
    }
    case 6: {                                                                /* (1.8.2) a ringed cross: the ring over the
                                                                              * upright, under the arms */
        const int x2 = 2 * u - 29, y2 = 2 * v - 29, r2 = x2 * x2 + y2 * y2, ring = r2 >= 280 && r2 <= 520,
                  up = x2 >= -5 && x2 <= 5, arm = y2 >= -5 && y2 <= 5;
        w = arm ? 2 : ring ? 1 : up ? 2 : 0;
        break;
    }
    case 3: w = v >= 10 && v < 20; break;                                    /* bars */
    case 4: w = u >= 4 && u < 26 && v >= 4 && v < 26 ? (u >= 9 && u < 21 && v >= 9 && v < 21 ? 2 : 1) : 0; break;   /* log cabin */
    default:                                                                 /* flying geese */
        t = u < 15 ? 15 - u : u - 14;
        w = v >= 10 + t * 4 / 3 ? 1 : v < 10 && v >= t * 2 / 3 ? 2 : 0;
        break;
    }
    return w == 0 ? (uint32_t)(k >> 5 & 7) : w == 1 ? (uint32_t)(k >> 8 & 7) : (uint32_t)(k >> 11 & 7);
}
static void quilt_band(int32_t oy)
{
    int32_t x, y;
    cv_begin(240, 120, C_BLACK);
    for (y = 0; y < 120; y++)
        for (x = 0; x < 240; x++) {
            const int32_t gy = y + oy, bu = x % 30, bv = gy % 30;
            uint16_t c = QUILT_FAB[quilt_px(quilt_b[(gy / 30) * 8 + x / 30], bu, bv)];
            if (bu == 29 || bv == 29)            /* (the seams) */
                c = mix(c, C_BLACK, 9);
            cv_pset(x, y, c);
        }
    cv_blit(0, (uint32_t)oy);
}
static uint32_t quilt_chord_now(void)
{
    uint32_t h = 2166136261u, i;
    for (i = 0; i < EN_NPAD; i++)
        h = hash(h, en_chord[i]);
    return h;
}
#ifdef AISLING_FX
void fx_card_boot(void)
{
    fx_card_keep = proj.card == 1;
    fx_card_wait = fx_card_keep;
    fx_card_t = plat_ms();
    plat_fx_card(fx_card_keep);
}

/* a start on Card that finds no sound card goes back to the computer, which can't see the FM-1 (or update it) until it
 * does. What is saved stays as it was: the next start looks for the card again */
static void fx_card_tick(void)
{
    struct plat_fx s;
    if (!fx_card_wait)
        return;
    plat_fx(&s);
    if (s.card == 4u)
        fx_card_wait = 0;
    else if (plat_ms() - fx_card_t >= FX_CARD_MS) {
        fx_card_wait = 0;
        plat_fx_card(0);
        say("NO SOUND CARD", "BACK TO MAC/PC");
    }
}
#endif

/* each frame: 1 while the quilt has the screen (drawn here, a third of the frames) */
static int quilt_tick(void)
{
    const uint32_t now = plat_ms();
#ifdef AISLING_FX                                /* (FX-1: only over sound coming in, so what is wrong stays in sight) */
    struct plat_fx in;
    plat_fx(&in);
    if (in.state != 3u)
        ui.act_t = now;                          /* (and 20 s from when it starts) */
#endif
#ifdef AISLING_FX                                /* (FX-1: never over a pedal: its levels stay in sight) */
    const int up = !en_pedal && quilt_ok && ui.view == V_DUB && !ui.perf && !ui.btn && !ui.keys && !grid_up() && !pflash_up() &&
#else
    const int up = quilt_ok && ui.view == V_DUB && !ui.perf && !ui.btn && !ui.keys && !grid_up() && !pflash_up() &&
#endif
                   !card_on(now) && !in_session(now) && now - later(ui.act_t, ui.turn_t) >= QUILT_IDLE;
    if (!up) {
        if (quilt_on) {                          /* gone: everything drawn again */
            quilt_on = 0;
            memset(ui.sig, 0, sizeof ui.sig);
        }
        return 0;
    }
    if (!quilt_on) {                             /* up: this piece's own quilt */
        quilt_on = 1;
        quilt_rng = hash(0x51554C54u, (uint32_t)proj.piece | (uint32_t)proj.bank << 8) | 1u;
        quilt_stitch();
        quilt_sec = en_section;
        quilt_chord = quilt_chord_now();
        quilt_t = now;
        quilt_sig = 0;
    } else if (en_section != quilt_sec) {        /* a new section: stitched again */
        quilt_sec = en_section;
        quilt_stitch();
    } else if (quilt_chord_now() != quilt_chord || now - quilt_t >= QUILT_EVERY) {   /* a new chord, or 3 s: a block
                                                                                    * pieced again */
        quilt_chord = quilt_chord_now();
        quilt_t = now;
        quilt_b[quilt_rand() % 64u] = quilt_block(quilt_lean());
    }
    echo_take(now);                              /* (what draw_main takes each frame, kept up) */
    orbits_take();
    if (!(ui.frame % 3u)) {
        uint32_t h = hash(0x51554C54u, (uint32_t)proj.light), i;
        for (i = 0; i < 64; i++)
            h = hash(h, quilt_b[i]);
        if (h != quilt_sig) {
            quilt_sig = h;
            quilt_band(0);
            quilt_band(120);
        }
    }
    return 1;
}

void ui_frame(void)
{
    pal_sync();
#ifdef AISLING_FX
    fx_card_tick();
#endif
    if (run4_frame_tick())                       /* (RUN4 CTL) RUN4 has the panel and the screen */
        return;
    if (sleep_tick()) {                          /* (1.1) asleep: only waking, saving, the reader and the link */
        sleep_input();
        autosave();
        ann_tick(plat_ms());
        link_tick(plat_ms());
        ui.frame++;
        return;
    }
    if (ui.s2_hand && !en_s2oct_shift)           /* (the engine has the hand's octave: its shifts shown again) */
        ui.s2_hand = 0;
    prog_take();
    nudge_tick();
    jr_tick();
    dy_tick();
    if (!sleep_input())
        input();
    mac_take();
    autosave();
    undo_tick();
    if (quilt_tick()) {                          /* (1.8) the idle quilt: the whole screen */
    } else if (grid_up()) {                             /* REC held: the effects, the whole screen */
        if (!(ui.frame % 3u))
            draw_grid();
        draw_main();                             /* (it says the grid to a screen reader) */
    } else if (pflash_up() || pflash_showing()) {   /* (1.3) PERFORM, an effect held: its colour and name; the
                                                  * knobs stay */
        if (!(ui.frame % 3u))
            draw_pflash();
        if (pflash_showing()) {
            echo_take(plat_ms());                /* (what draw_main takes each frame, kept up) */
            orbits_take();
        } else {
            draw_header();
            draw_main();
        }
        draw_knobs();
    } else {
        draw_header();
        draw_main();
        draw_knobs();
    }
    leds();
    speak();
    ann_tick(plat_ms());
    link_tick(plat_ms());
    ui.frame++;
}

void ui_input_only(void)
{
    if (run4_input_tick())
        return;
    if (!sleep_input())
        input();
}

/* (AISLING) the launch screen, the user's: a green triskele growing out from its three centres, then AISLING large under
 * it and "by S. CUMMINS" in orange (the flag's three colours, the name between), on black among a few stars, fading in;
 * the version small at the foot. Frame f of UI_SPLASH_N, drawn whole (two bands of 240 x 120) */
static void splash_band(int f, int32_t oy)
{
    static const uint8_t SX[14] = {18, 51, 77, 103, 139, 171, 205, 226, 33, 66, 121, 158, 190, 214},
                         SY[14] = {22, 61, 15, 190, 31, 205, 48, 120, 150, 218, 230, 92, 168, 9};
    int k;
    cv_begin(240, 120, K_BG);
    for (k = 0; k < 14; k++)
        cv_rect(SX[k], SY[k] - oy, 1, 1, mix(K_BG, K_DIM, 3 + (k & 3)));
    if (f >= 1) {                                /* (1.8.2) the harp, its strings lit one by one; the name under it */
        const uint16_t C[5] = {K_PAD, K_BELL, K_BASS, K_PULSE, K_NOISE}, T[5] = {K_PAD_T, K_BELL_T, K_BASS_T, K_PULSE_T, K_PANEL};
        const int a = f >= 8 ? 16 : 2 * f;
        const int32_t dx = 120 - HARP_X - 43, dy = 6 - HARP_Y - oy;
        harp_wood(dx, dy, a);
        for (k = 0; k < 5; k++)
            harp_string(dx, dy, k, f >= 8 + 2 * STR_SLOT[k] ? 1.0f : 0.0f, mix(K_BG, T[k], a), C[k],
                        mix(K_BG, mix(mix(K_BG, K_ACC, 10), K_TEXT, 10), a));
    }
    if (f >= 6)
        text_c(120, 120 - oy, &FONT_L,
#ifdef AISLING_FX
               "AISLING FX-1",
#else
               "AISLING",
#endif
               mix(K_BG, K_TEXT, f >= 13 ? 16 : 2 * (f - 5)));
    if (f >= 12)
        text_c(120, 156 - oy, &FONT_S, "by " AISLING_BY, mix(K_BG, K_EIRE_O, f >= 19 ? 16 : 2 * (f - 11)));
    if (f >= 16)
        text_c(120, 176 - oy, &FONT_XS, AISLING_AT, mix(K_BG, K_DIM, f >= 23 ? 16 : 2 * (f - 15)));
    if (f >= 10)
        triskele(120.0f, 212.0f - (float)oy, 9.0f, 2.0f, 2.0f, (float)(f - 9) / 12.0f, K_EIRE);
    if (f >= 20)
        cv_text(232 - text_w(&FONT_XS, EN_VERSION), 6 - oy, &FONT_XS, EN_VERSION, K_DIM);   /* (top right: the harp has the foot) */
    cv_blit(0, (uint32_t)oy);
}

void ui_splash(int f)
{
    pal_sync();                                  /* (the first frame comes before the project is read: dark) */
    splash_band(f, 0);
    splash_band(f, 120);
}
