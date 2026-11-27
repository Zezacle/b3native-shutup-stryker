/* Shutup Stryker 1.0: Crash FM's DJ stops interrupting songs, and optionally stops talking between them too.
 *
 * How the game decides (gen/native/units/func_003F8C30.cpp, the race radio's DJ state machine, radio mode 5,
 * called every frame by func_003FACC0):
 *   - radio +0x174 is the machine's state. State 2 = a song is on and the DJ is waiting; 3..8 = a DJ break;
 *     9 -> 0 -> 1 = after a break, (re)starting the music.
 *   - The DJ stays quiet whatever the state when the game's "stop" conditions hold (dj_must_stay_quiet below).
 *   - In state 2 while the song plays, a countdown (radio +0x190, 60..70 s) runs down. At 0 the game asks
 *     func_003FC210 how far into the song it is: under 20000 ms it draws a new 60..70 s and waits again; otherwise it
 *     suspends the song for a DJ break. func_003FC210 is called from nowhere else in the game.
 *   - In state 2 once the song has ended (func_003FBBE0 false, radio +0x1AF clear), the game goes to a DJ break,
 *     then starts the next song.
 *
 * What this mod does:
 *   - "No DJ in the middle of songs" (default On): func_003FC210 is wrapped. When the DJ machine asks it at the
 *     moment of a mid-song break, it answers 0 ms, so the game takes its own "too early" path and draws a new
 *     60..70 s. The break is stopped at the exact frame the game decided to make it, and logged there.
 *   - "No DJ between songs" (default Off): func_003F8C30 is wrapped. On the frame a song that was playing has ended,
 *     the machine is moved to state 9 (where the game itself goes when the DJ must stay quiet), skipping 3..8; the
 *     next song starts as after a break (the short Crash FM jingle can still play). Logged only when the game would
 *     really have started a break that frame, never when it would have stayed quiet anyway.
 *   - "Debug Mode" (default Off): one log line per break actually stopped. Nothing else is logged.
 *
 * Where it acts: only inside func_003F8C30, the DJ machine the radio runs during a race (radio mode 5). The menus and
 * the lines before a race are played by the radio's other modes (func_003F99F0, func_003F9F70), which the mod never
 * touches; when a race starts, the break already under way (states 3..8) is left to finish as well. An end-of-song
 * break is skipped only after the mod has seen a song playing in this stretch of racing: when the DJ machine has not
 * run for a moment (menus, loading), what it saw before is forgotten, so a race that starts with no music playing
 * can never look like the end of a song.
 *
 * Determinism: guest memory reads and writes and calls to the game's own functions, from hooks on the game's thread,
 * so pad recordings and replays made with this mod play back exactly. */
#include "b3mod_api.h"

#include <stdint.h>
#include <string.h>

#define DJ_RADIO_UPDATE   0x003F8C30u /* func_003F8C30(radio): the race radio's DJ state machine, once per frame */
#define SONG_POSITION_MS  0x003FC210u /* func_003FC210(radio) -> ms into the song; asked only for a mid-song break */
#define MUSIC_IS_ON       0x003FBBE0u /* func_003FBBE0(radio) -> bool: the current song is playing */
#define GAME_MODE_QUIET   0x00131E40u /* func_00131E40(&D_004EE040) -> nonzero: a game mode with no radio DJ */
#define D_004EE040        0x004EE040u

#define G_PLAYERS         0x0064D3A0u /* int: player count (over 1: split screen, no DJ machine) */
#define G_QUIET_A         0x01E65499u /* byte: nonzero keeps the DJ quiet */
#define G_QUIET_B         0x01E900B4u /* int: nonzero keeps the DJ quiet */
#define G_MODE_HASH_PTR   0x00516E44u /* u32: pointer to the current mode's 64-bit hash, or 0 */
#define MODE_HASH_DEFAULT 0x6D6123044330FCCFULL
#define MODE_HASH_QUIET_1 0xBA38E82B9CC11F7FULL
#define MODE_HASH_QUIET_2 0xBA38E7C8878337FFULL
#define G_PLAYER_BASE     0x00522660u /* per player, stride 0x27D0: +0x12C63A nonzero = that player has finished */
#define PLAYER_STRIDE     0x27D0u
#define PLAYER_FINISHED   0x12C63Au

#define OFF_STATE         0x174u      /* int: the DJ state machine's state */
#define OFF_FLAGS         0x198u      /* int: bit 0 cleared by the game when it leaves state 2 */
#define OFF_QUIET         0x1ACu      /* byte: nonzero keeps the DJ quiet */
#define OFF_REBUILT       0x1AFu      /* byte: the playlist was rebuilt this frame (the game then keeps waiting) */
#define STATE_SONG_ON     2
#define STATE_AFTER_BREAK 9

static const B3ModApi* api;
static B3ModSelf* self;

static uint32_t updating_radio;       /* nonzero while the game's DJ update runs for this radio in state 2 */
static uint32_t seen_radio;           /* the radio whose song was seen playing in state 2 ... */
static int song_seen_playing;         /* ... so an end is a real end, not a race start */
static uint64_t last_update_vblank;   /* the VBlank of the DJ machine's last update (0: never) */
#define GAP_VBLANKS 30                /* half a second without an update: out of the race, start afresh */

static int read_i32(uint32_t addr, int32_t* out) { return api->read(self, addr, out, 4); }
static int read_u32(uint32_t addr, uint32_t* out) { return api->read(self, addr, out, 4); }
static int read_u8(uint32_t addr, uint8_t* out) { return api->read(self, addr, out, 1); }
static int write_i32(uint32_t addr, int32_t v) { return api->write(self, addr, &v, 4); }

static void log_blocked(const char* text) {
    if (api->get_setting(self, "debug") == 1) api->log(self, B3MOD_LOG_INFO, text);
}

static uint64_t call1(uint32_t fn, uint32_t a0, int* ok) {
    B3ModRegs regs;
    B3ModResult res;
    memset(&regs, 0, sizeof regs);
    memset(&res, 0, sizeof res);
    regs.gpr[0] = a0;
    *ok = api->call(self, fn, &regs, &res);
    return res.v0;
}

/* The game's own reasons for the DJ to stay quiet this frame (func_003F8C30's early return, its "stop" flag and its
 * "every player has finished" branch). 1: no break would start; also 1 when something cannot be read. */
static int dj_must_stay_quiet(uint32_t radio) {
    int32_t players, quiet_b, i;
    uint8_t quiet_a, quiet_radio, finished;
    uint32_t hash_ptr;
    uint64_t hash = MODE_HASH_DEFAULT;
    int ok, all_finished = 1;

    if (!read_i32(G_PLAYERS, &players) || players > 1) return 1;
    if ((uint32_t)call1(GAME_MODE_QUIET, D_004EE040, &ok) != 0 || !ok) return 1;
    if (!read_u8(G_QUIET_A, &quiet_a) || quiet_a != 0) return 1;
    if (!read_u8(radio + OFF_QUIET, &quiet_radio) || quiet_radio != 0) return 1;
    if (!read_i32(G_QUIET_B, &quiet_b) || quiet_b != 0) return 1;
    if (!read_u32(G_MODE_HASH_PTR, &hash_ptr)) return 1;
    if (hash_ptr != 0 && !api->read(self, hash_ptr, &hash, 8)) return 1;
    if (hash == MODE_HASH_QUIET_1 || hash == MODE_HASH_QUIET_2) return 1;
    for (i = 0; i < players; ++i) {
        if (!read_u8(G_PLAYER_BASE + (uint32_t)i * PLAYER_STRIDE + PLAYER_FINISHED, &finished)) return 1;
        if (finished == 0) all_finished = 0;
    }
    return all_finished;
}

/* func_003FC210: asked by the DJ machine only on the frame it has decided on a mid-song break. */
static void song_position(B3ModHookCtx* ctx, const B3ModRegs* regs, B3ModResult* result, void* user) {
    (void)user;
    api->next(ctx, regs, result);
    if (updating_radio != 0 && (uint32_t)regs->gpr[0] == updating_radio &&
        api->get_setting(self, "no_mid_song") == 1 && (int32_t)result->v0 >= 20000) {
        result->v0 = 0;                       /* "too early": the game draws a new 60..70 s itself */
        log_blocked("blocked a mid-song DJ break");
    }
}

/* func_003F8C30: the DJ machine's update. */
static void dj_update(B3ModHookCtx* ctx, const B3ModRegs* regs, B3ModResult* result, void* user) {
    uint32_t radio = (uint32_t)regs->gpr[0];   /* a0: the radio object */
    int32_t state = -1, players = 0;
    int ok;
    uint64_t now = api->vblank();
    (void)user;

    if (last_update_vblank == 0 || now - last_update_vblank > GAP_VBLANKS) { seen_radio = 0; song_seen_playing = 0; }
    last_update_vblank = now;

    if (read_i32(radio + OFF_STATE, &state) && state == STATE_SONG_ON &&
        read_i32(G_PLAYERS, &players) && players <= 1) {
        uint8_t rebuilt = 1;
        int on = (call1(MUSIC_IS_ON, radio, &ok) & 0xFF) != 0 || !ok;
        read_u8(radio + OFF_REBUILT, &rebuilt);
        if (seen_radio != radio) { seen_radio = radio; song_seen_playing = 0; }
        if (on) song_seen_playing = 1;

        if (!on && !rebuilt && song_seen_playing) {
            song_seen_playing = 0;
            if (api->get_setting(self, "no_song_end") == 1) {
                int would_talk = !dj_must_stay_quiet(radio);
                int32_t flags;
                if (read_i32(radio + OFF_FLAGS, &flags)) write_i32(radio + OFF_FLAGS, flags & ~1);
                write_i32(radio + OFF_STATE, STATE_AFTER_BREAK);   /* what the game does itself when quiet */
                if (would_talk) log_blocked("blocked an end-of-song DJ break");
            }
        }
        updating_radio = radio;
        api->next(ctx, regs, result);
        updating_radio = 0;
        return;
    }
    if (state != STATE_SONG_ON) song_seen_playing = 0;
    api->next(ctx, regs, result);
}

B3MOD_DECLARE_VERSION()

B3MOD_EXPORT int b3mod_main(const B3ModApi* a, B3ModSelf* s) {
    B3ModSetting mid = {sizeof(B3ModSetting), B3MOD_SETTING_TOGGLE, "no_mid_song", "No DJ in the middle of songs",
                        "Stryker never cuts into a song that is playing.", 0, 0, 1};
    B3ModSetting end = {sizeof(B3ModSetting), B3MOD_SETTING_TOGGLE, "no_song_end", "No DJ between songs",
                        "Stryker stays quiet when a song ends; the next song starts right away.", 0, 0, 0};
    B3ModSetting log = {sizeof(B3ModSetting), B3MOD_SETTING_TOGGLE, "debug", "Debug Mode",
                        "Writes a line to the game's log each time the mod stops a DJ break.", 0, 0, 0};
    api = a;
    self = s;
    if (!api->has_function(self, DJ_RADIO_UPDATE) || !api->has_function(self, SONG_POSITION_MS) ||
        !api->has_function(self, MUSIC_IS_ON) || !api->has_function(self, GAME_MODE_QUIET)) {
        api->log(self, B3MOD_LOG_ERROR, "the DJ functions are not native in this port version");
        return 1;
    }
    if (!api->add_setting(self, &mid)) return 2;
    if (!api->add_setting(self, &end)) return 3;
    if (!api->add_setting(self, &log)) return 4;
    if (!api->wrap(self, DJ_RADIO_UPDATE, dj_update, 0)) return 5;
    if (!api->wrap(self, SONG_POSITION_MS, song_position, 0)) return 6;
    return 0;
}
