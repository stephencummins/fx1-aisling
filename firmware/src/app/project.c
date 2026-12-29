/* SPDX-License-Identifier: GPL-3.0-only */
/* BERLIN project: one flash object (OBJ_PROJ); (packs) and the installed pack's bank's, OBJ_PROJ_B. Only BERLIN's own magic and format are read; anything else in the
 * flash (DUB-1's, AMB-1's, an older format, none) gives the recipes. Part of the unity build, after app.h.
 *
 * The pieces (their recipes are the engine's, en_piece): each keeps its own settings as you leave it;
 * Tune and MIDI out are global. */
#include "pack.h"
#include <stddef.h>                            /* (size_t, offsetof: the device build has them from nowhere else) */
project_t proj;
uint8_t bank;
static project_t proj_off;                       /* (packs) the other bank's project, as it was left */
static uint8_t off_dirty;                        /* (it has changed since it was saved) */
static uint8_t pack_b[PK_MAX];                   /* the pack installed (pack_n 0: none) */
static uint16_t pack_n;

int pack_have(void) { return pack_n != 0; }
const char *pack_title(void) { return pack_n ? pk_name(pack_b) : ""; }
const uint8_t *pack_bytes(int *len)
{
    *len = pack_n;
    return pack_b;
}
uint32_t proj_obj(void) { return bank ? OBJ_PROJ_B : OBJ_PROJ; }
static int pack_piece(int b, int i, pk_piece_t *p) { return b && pack_n && !pk_piece(pack_b, pack_n, i, p); }

const char *piece_name(int i)
{
    pk_piece_t p;
    return pack_piece(bank, i, &p) ? (const char *)p.name : en_piece_name(i);
}
int piece_light(int i)
{
    pk_piece_t p;                                /* (1.8) AISLING's own eight: dark (1.6 to 1.7: light) */
    return pack_piece(bank, i, &p) && (p.flags & PK_LIGHT);
}
int piece_empty(int b, int i)                    /* (1.6) piece i of bank b is a place the pack left empty */
{
    pk_piece_t p;
    return pack_piece(b, i, &p) && pk_empty(&p);
}
int screen_light(void) { return proj.light == 2 ? piece_light(proj.piece) : proj.light != 0; }

static int global_par(int p) { return p == P_TUNE || p == P_MIDI; }

static void recipe_of(int b, int i, slot_t *s)
{
    pk_piece_t p;
    if (pack_piece(b, i, &p))
        pk_recipe(&p, s->par, &s->pool);
    else
        en_piece(i, s->par, &s->pool);
    s->pings_ok = 0;
    s->screen = 0;
}
static void recipe(int i, slot_t *s) { recipe_of(bank, i, s); }
void piece_recipe(int i, int16_t *par, uint16_t *pool)
{
    slot_t s;
    recipe(i, &s);
    memcpy(par, s.par, sizeof s.par);
    *pool = s.pool;
}

#ifdef AISLING_FX
#define PED_KEPT 2
_Static_assert(EN_NPED - 1 <= NPIECES, "a slot a pedal");
#endif
_Static_assert(sizeof(project_t) <= 3840u, "the project must fit one storage sector's payload");

static void take(const slot_t *s)                /* a piece's settings into play, the globals kept */
{
    int p;
    for (p = 0; p < P_NPARAMS; p++)
        if (!global_par(p))
            proj.par[p] = s->par[p];
    proj.pool = s->pool;
    proj.screen = (uint8_t)(s->screen % 3u);      /* (each piece its own view) */
}

static uint8_t bank_stale;                       /* (packs) the bank just changed: the engine still has the other's
                                                  * piece, so nothing is kept from it till this one's is applied */
static void keep(void)                           /* the piece playing, into its slot (with its ping loops) */
{
    int p;
    if (bank_stale)
        return;
    for (p = 0; p < P_NPARAMS; p++)
        proj.slot[proj.piece].par[p] = proj.par[p];
    proj.slot[proj.piece].pool = proj.pool;
    proj.slot[proj.piece].screen = proj.screen;
#ifndef AISLING_FX                                /* (FX-1: no patterns; a pedal's knobs are there, project_pedal) */
    en_seq_get(proj.slot[proj.piece].pings);
    proj.slot[proj.piece].pings_ok = 1;
#endif
}

static void defaults_of(int b, project_t *x)     /* bank b's recipes, its first piece playing */
{
    int i;
    memset(x, 0, sizeof *x);
    x->magic = PROJ_MAGIC;
    x->format = PROJ_FORMAT;
    for (i = 0; i < NPIECES; i++)
        recipe_of(b, i, &x->slot[i]);
    for (i = 0; i < P_NPARAMS; i++)
        x->par[i] = global_par(i) ? en_param_info(i)->def : x->slot[0].par[i];
    x->pool = x->slot[0].pool;
    x->leds = 1;
#ifdef AISLING_FX
    x->light = 0;                                /* (FX-1: no pieces to follow: dark, till Screen says light) */
#else
    x->light = 2;                                /* (1.6) the screen as the piece is (the eight: dark, 1.8) */
#endif
}
void project_defaults(void) { defaults_of(bank, &proj); }

static int pool_ok(uint32_t p)                   /* the root and at least two more notes */
{
    int n = 0, i;
    for (i = 0; i < 12; i++)
        n += (int)(p >> i & 1u);
    return (p & 1u) && !(p >> 12) && n >= 3;
}

static int pars_ok(const int16_t *par)
{
    int i;
    for (i = 0; i < P_NPARAMS; i++) {
        const en_param_t *p = en_param_info(i);
        if (par[i] < p->lo || par[i] > p->hi)
            return 0;
    }
    return 1;
}

static void pars_clamp(int16_t *par)            /* a value out of its (now narrower) range: to its end, not the whole
                                                  * project thrown away (1.3.0's one-sided knobs) */
{
    int i;
    for (i = 0; i < P_NPARAMS; i++) {
        const en_param_t *p = en_param_info(i);
        if (par[i] < p->lo)
            par[i] = p->lo;
        if (par[i] > p->hi)
            par[i] = p->hi;
    }
}
static int project_check(const project_t *x)    /* (not: the recipes again) */
{
    int i;
    if (x->magic != PROJ_MAGIC || !pool_ok(x->pool) || !pars_ok(x->par))
        return 0;
    if (x->format != PROJ_FORMAT || x->piece >= NPIECES)
        return 0;
    for (i = 0; i < NPIECES; i++)
        if (!pool_ok(x->slot[i].pool) || !pars_ok(x->slot[i].par))
            return 0;
    return 1;
}
/* a save in an older format, its parameters fewer (format 3, 1.6 to 1.10: no Bar, no Just; format 4, the 1.11 and
 * 1.12 test builds: no Just), brought forward where it lies: each part moved up to its new place, the last first
 * (nothing read after it is written over), every parameter it hadn't at its default (the Bar sixteen, Just off) */
#define OLD_PROJECT(F, N)                                                                                            \
    typedef struct {                                                                                                 \
        int16_t par[N];                                                                                              \
        uint16_t pool;                                                                                               \
        uint8_t pings[EN_SEQ_N], pings_ok, screen;                                                                   \
    } slot##F##_t;                                                                                                   \
    typedef struct {                                                                                                 \
        uint32_t magic, format;                                                                                      \
        int16_t par[N];                                                                                              \
        uint16_t pool;                                                                                               \
        uint8_t leds, piece, screen, evbars;                                                                         \
        slot##F##_t slot[NPIECES];                                                                                   \
        uint8_t light, bank, rsv[14];                                                                                \
    } project##F##_t;
OLD_PROJECT(3, P_BAR)
OLD_PROJECT(4, P_JUST)
_Static_assert(P_BAR + 2 == P_NPARAMS && P_JUST + 1 == P_NPARAMS, "format 3 lacks the Bar and Just, format 4 Just");
_Static_assert(sizeof(project3_t) == 3112u && sizeof(slot3_t) == 352u, "format 3's own sizes, as 1.10 saved them");
_Static_assert(sizeof(project3_t) != sizeof(project4_t), "the two old formats told apart by their size too");
_Static_assert(sizeof(project4_t) <= sizeof(project_t), "an old save is brought forward where it lies");
static void bring_forward(project_t *x, int n, size_t s_pool, size_t s_size, size_t p_pool, size_t p_slot,
                          size_t p_light, size_t p_size)
{
    uint8_t *b = (uint8_t *)x;
    const size_t stail = s_size - s_pool;
    int i, p;
    (void)p_size;                                /* (the tail: light, bank and the spare bytes; not the old
                                                  * struct's own padding after them, format 4's two) */
    memmove(b + offsetof(project_t, light), b + p_light, sizeof(project_t) - offsetof(project_t, light));
    for (i = NPIECES - 1; i >= 0; i--) {
        uint8_t *to = b + offsetof(project_t, slot) + (size_t)i * sizeof(slot_t);
        const uint8_t *from = b + p_slot + (size_t)i * s_size;
        memmove(to + offsetof(slot_t, pool), from + s_pool, stail);
        memmove(to, from, sizeof(int16_t) * (size_t)n);
        for (p = n; p < P_NPARAMS; p++)
            x->slot[i].par[p] = en_param_info(p)->def;
    }
    memmove(b + offsetof(project_t, pool), b + p_pool, p_slot - p_pool);
    for (p = n; p < P_NPARAMS; p++)
        x->par[p] = en_param_info(p)->def;
    x->format = PROJ_FORMAT;
}
#define FORWARD(x, F, N)                                                                                             \
    bring_forward(x, N, offsetof(slot##F##_t, pool), sizeof(slot##F##_t), offsetof(project##F##_t, pool),           \
                  offsetof(project##F##_t, slot), offsetof(project##F##_t, light), sizeof(project##F##_t))

static int load_of(uint32_t obj, int b, project_t *x)   /* bank b's project from flash: 0, or its recipes: -1 */
{
    static project_t buf;
    int n, i;
    memset(&buf, 0, sizeof buf);
    n = plat_store_load(obj, &buf, sizeof buf);
    if (n == (int)sizeof(project3_t) && buf.magic == PROJ_MAGIC && buf.format == 3u)
        FORWARD(&buf, 3, P_BAR), n = (int)sizeof buf;
    if (n == (int)sizeof(project4_t) && buf.magic == PROJ_MAGIC && buf.format == 4u)
        FORWARD(&buf, 4, P_JUST), n = (int)sizeof buf;
    if (n == (int)sizeof buf && buf.magic == PROJ_MAGIC && buf.format == PROJ_FORMAT) {
        *x = buf;
        pars_clamp(x->par);                      /* (the ranges as they are now) */
        for (i = 0; i < NPIECES; i++)
            pars_clamp(x->slot[i].par);
        x->light = (uint8_t)(x->light > 2u ? 1u : x->light);   /* (1.4.1; packs: 2, as the piece is) */
        x->bank = (uint8_t)(x->bank != 0);
        if (x->evbars > 4u)                      /* (1.2) */
            x->evbars = 0;
        if (project_check(x))
            return 0;
    }
    defaults_of(b, x);
    return -1;
}

static void globals_to(project_t *to, const project_t *from)   /* what is the player's, not a piece's nor a bank's */
{
    to->leds = from->leds, to->evbars = from->evbars, to->light = from->light, to->bank = from->bank;
    to->par[P_TUNE] = from->par[P_TUNE], to->par[P_MIDI] = from->par[P_MIDI];
}
static void bank_swap(void)                      /* (a byte at a time: no third project's room) */
{
    uint8_t *a = (uint8_t *)&proj, *b = (uint8_t *)&proj_off;
    uint32_t i;
    for (i = 0; i < sizeof proj; i++) {
        const uint8_t t = a[i];
        a[i] = b[i], b[i] = t;
    }
}

int project_load(void)                           /* (packs) the pack, the eight's project, the pack's bank's */
{
    const int n = plat_store_load(OBJ_PACK, pack_b, sizeof pack_b);
    int r;
    pack_n = (uint16_t)(n > 0 && !pk_check(pack_b, n) ? n : 0);
    bank = 0, off_dirty = 0;
    r = load_of(OBJ_PROJ, 0, &proj);
#ifdef AISLING_FX
    proj.bank = 0;                               /* (FX-1: every pedal stands in one room, the eighth's: Undertoad was made there) */
    if (proj.piece != NPIECES - 1)
        project_piece(NPIECES - 1);
#endif
    if (!pack_n) {
        proj.bank = 0;
        return r;
    }
    load_of(OBJ_PROJ_B, 1, &proj_off);
    globals_to(&proj_off, &proj);
    if (proj.bank) {
        bank_swap();
        bank = 1;
    }
    return r;
}

int project_save(void)
{
    int r;
    keep();
#ifdef AISLING_FX
    proj.card = fx_card_keep;
#endif
    r = plat_store_save(proj_obj(), &proj, sizeof proj);
    if (off_dirty && (pack_n || bank)) {
        globals_to(&proj_off, &proj);
        if (plat_store_save(bank ? OBJ_PROJ : OBJ_PROJ_B, &proj_off, sizeof proj_off) == 0)
            off_dirty = 0;
        else
            r = -1;
    }
    return r;
}

int project_bank(int b)
{
    b = b && pack_n;
    if (b == bank)
        return 0;
    keep();
    proj.bank = (uint8_t)b;
    globals_to(&proj_off, &proj);
    bank_swap();
    bank = (uint8_t)b;
    off_dirty = 1;
    bank_stale = 1;
    return 1;
}

int pack_install(const uint8_t *b, int len)
{
    static const uint8_t none[4] = {0, 0, 0, 0};
    const int why = len ? pk_check(b, len) : 0;
    if (why)
        return why;
    project_bank(0);                             /* (the eight play: the pack's bank is about to change under it) */
    if (len)
        memmove(pack_b, b, (unsigned)len);
    pack_n = (uint16_t)len;
    if (plat_store_save(OBJ_PACK, len ? pack_b : none, len ? (uint32_t)len : sizeof none))
        return 4;
    if (len) {
        defaults_of(1, &proj_off);
        if (!proj.light)                         /* (dark: now as the pieces are; the eight are dark too) */
            proj.light = 2;
        globals_to(&proj_off, &proj);
        off_dirty = 1;
    } else
        off_dirty = 0;
    return 0;
}

void project_piece(int i)
{
    keep();
    proj.piece = (uint8_t)((i % NPIECES + NPIECES) % NPIECES);
    take(&proj.slot[proj.piece]);
}

void project_piece_reset(void)
{
    slot_t s;
    recipe(proj.piece, &s);
    s.screen = proj.screen;                      /* (the view stays as it is) */
    take(&s);
    proj.slot[proj.piece].pings_ok = 0;          /* (its loops grown afresh too) */
}

void pack_patch_own(int l)                       /* (1.6) layer l's Patch as the piece playing has it */
{
    pk_piece_t pk;
    const uint8_t *q = 0;
    int i;
    if (pack_piece(bank, proj.piece, &pk) && (pk.pmask >> l & 1))
        for (q = pk.patches, i = 0; i < l; i++)
            if (pk.pmask >> i & 1)
                q += EN_PATCH_N;
    en_patch(l, q);
}

void project_apply(void)                         /* (then en_regrow keeps the piece's loops, if it has them) */
{
    int i;
#ifndef AISLING_FX
    const slot_t *s = &proj.slot[proj.piece];
#endif
    pk_piece_t pk;
    bank_stale = 0;
    if (pack_piece(bank, proj.piece, &pk)) {     /* (packs) its air, before the parameters ask for it; its patches */
        pk_air(&pk);
        pk_patch(&pk);
    } else
        pk_patch(0);
    for (i = 0; i < P_NPARAMS; i++)
        en_set(i, proj.par[i]);
    en_pool(proj.pool);
#ifdef AISLING_FX
    en_seq(0);
#else
    en_seq(s->pings_ok ? s->pings : 0);
#endif
#ifdef AISLING_FX
    en_pedal = proj.pedal >= 2 && proj.pedal - 1 < EN_NPED ? proj.pedal - 1 : 1;   /* (always a pedal: the pieces' rooms are gone) */
    {
        int p;                                   /* each pedal's knobs: its slot's first four pattern bytes, marked by
                                                  * PED_KEPT (from before Snail: Undertoad's alone, in proj.ped). A value
                                                  * out of its range: to its end */
        for (p = 1; p < EN_NPED; p++)
            for (i = 0; i < 4; i++) {
                const slot_t *q = &proj.slot[p - 1];
                const int lo = EN_PED_LO(p, i), hi = EN_PED_HI(p, i);
                const int v = q->pings_ok == PED_KEPT ? (int8_t)q->pings[i] : p == 1 && proj.pedal ? proj.ped[i] : EN_PED_DEF[p][i];
                en_ped_k[p][i] = v < lo ? lo : v > hi ? hi : v;
            }
        en_chain = (uint16_t)(1u << en_pedal);   /* the chain: two bytes past the first pedal's knobs, the second a check
                                                  * (a save from before chains has a pattern there): one a slot */
        if (proj.slot[0].pings_ok == PED_KEPT && proj.slot[0].pings[5] == (proj.slot[0].pings[4] ^ 0xA5u)) {
            uint32_t slots = 1u << en_ped_slot(en_pedal);
            for (p = 1; p < EN_NPED; p++)
                if ((proj.slot[0].pings[4] >> (p - 1) & 1u) && !(slots >> en_ped_slot(p) & 1u))
                    slots |= 1u << en_ped_slot(p), en_chain |= (uint16_t)(1u << p);
        }
    }
#endif
}
#ifdef AISLING_FX
/* a preset kept: in slot i's pattern bytes from PRE_AT: a mark, the pedals (bit p - 1), their knobs in the order they
 * play, a check (a save from before has a pattern there, or nothing: none kept) */
#define PRE_AT 16
#define PRE_MARK 0xC7u
#define PRE_GONE 0xC8u                           /* (taken off the shelf: neither one kept nor the one it came with) */
#define PRE_NAME 20                              /* its name, from here: 15 letters, a 0, and a check */
#define PRE_LEN (PRE_NAME + EN_PRE_NAME + 1)
_Static_assert(PRE_AT + PRE_LEN <= EN_SEQ_N && EN_NPRE <= NPIECES, "room for the presets");
static uint8_t pre_sum(const uint8_t *q)
{
    uint8_t s = 0x5A;
    int i;
    for (i = 0; i < 18; i++)
        s = (uint8_t)((s << 1 | s >> 7) ^ q[i]);
    return s;
}
uint32_t project_pre_get(int i, int8_t k[4][4])
{
    const uint8_t *q = &proj.slot[i].pings[PRE_AT];
    uint32_t slots = 0;
    int p;
    if (q[0] != PRE_MARK || q[18] != pre_sum(q) || !q[1])
        return 0;
    for (p = 1; p < EN_NPED; p++)
        if (q[1] >> (p - 1) & 1u) {
            if (slots >> en_ped_slot(p) & 1u)    /* (one a slot) */
                return 0;
            slots |= 1u << en_ped_slot(p);
        }
    memcpy(k, q + 2, 16);
    return (uint32_t)q[1] << 1;
}
void project_pre_set(int i, uint32_t on, int8_t k[4][4])   /* on 0: none kept */
{
    uint8_t *q = &proj.slot[i].pings[PRE_AT];
    memset(q, 0, PRE_LEN);                       /* (its name too: another chain, another name) */
    if (!on)
        return;
    q[0] = PRE_MARK, q[1] = (uint8_t)(on >> 1);
    memcpy(q + 2, k, 16);
    q[18] = pre_sum(q);
}
int project_pre_gone(int i)
{
    const uint8_t *q = &proj.slot[i].pings[PRE_AT];
    return q[0] == PRE_GONE && q[1] == 0 && q[18] == pre_sum(q);
}
void project_pre_remove(int i)
{
    uint8_t *q = &proj.slot[i].pings[PRE_AT];
    memset(q, 0, PRE_LEN);
    q[0] = PRE_GONE;
    q[18] = pre_sum(q);
}
static uint8_t pre_name_sum(const uint8_t *q)
{
    uint8_t s = 0x3C;
    int i;
    for (i = 0; i < EN_PRE_NAME; i++)
        s = (uint8_t)((s << 1 | s >> 7) ^ q[i]);
    return s;
}
void project_pre_name(int i, char *t)
{
    const uint8_t *q = &proj.slot[i].pings[PRE_AT + PRE_NAME];
    int j;
    t[0] = 0;
    if (q[EN_PRE_NAME] != pre_name_sum(q) || q[EN_PRE_NAME - 1])
        return;
    for (j = 0; j < EN_PRE_NAME; j++)
        if (q[j] && (q[j] < 32u || q[j] > 126u))
            return;
    memcpy(t, q, EN_PRE_NAME);
}
void project_pre_name_set(int i, const char *t)
{
    uint8_t *q = &proj.slot[i].pings[PRE_AT + PRE_NAME];
    int j;
    memset(q, 0, EN_PRE_NAME + 1);
    for (j = 0; j < EN_PRE_NAME - 1 && t[j]; j++)
        q[j] = (uint8_t)t[j];
    if (j)
        q[EN_PRE_NAME] = pre_name_sum(q);
}
/* the shelf: the pedals taken off it (bit p - 1), after the chain's two bytes, and a check: a save from before has all */
#define SHELF_ALL ((uint8_t)((1u << (EN_NPED - 1)) - 1u))
uint32_t project_shelf(void)
{
    const uint8_t off = proj.slot[0].pings[6];
    if (proj.slot[0].pings_ok != PED_KEPT || proj.slot[0].pings[7] != (off ^ 0x5Au) || !(SHELF_ALL & ~off))
        return (uint32_t)SHELF_ALL << 1;
    return (uint32_t)(SHELF_ALL & ~off) << 1;
}
void project_shelf_set(uint32_t on)
{
    project_pedal();                             /* (the slots marked as the pedals') */
    proj.slot[0].pings[6] = (uint8_t)(SHELF_ALL & ~(on >> 1));
    proj.slot[0].pings[7] = proj.slot[0].pings[6] ^ 0x5Au;
}
void project_pedal(void)                         /* the pedal and its knobs as they are now, to be saved */
{
    int i, p;
    proj.pedal = (uint8_t)(en_pedal + 1);
    for (i = 0; i < 4; i++)
        proj.ped[i] = (int8_t)en_ped_k[1][i];
    for (p = 1; p < EN_NPED; p++) {
        for (i = 0; i < 4; i++)
            proj.slot[p - 1].pings[i] = (uint8_t)(int8_t)en_ped_k[p][i];
        proj.slot[p - 1].pings_ok = PED_KEPT;
    }
    proj.slot[0].pings[4] = (uint8_t)(en_chain >> 1);
    proj.slot[0].pings[5] = proj.slot[0].pings[4] ^ 0xA5u;
}
#endif
