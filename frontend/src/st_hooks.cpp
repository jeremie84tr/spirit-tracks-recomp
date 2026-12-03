// Spirit Tracks's hooks (frontend/config/<code>/hooks.txt): the NitroSDK routines the runtime replaces, and DS Protect.
#include "st_hooks.hpp"
#include "st_text.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ntr/nitro.h"
#include "ntr/recomp.h"
#include "st_stick.hpp"
#include "st_train.hpp"

namespace {
// BKIE (USA). The decomp (zeldaret/st) leaves the NitroSDK ones unnamed (OS_func_00nn); each was matched to Phantom
// Hourglass's (same SDK): the same sizes in the same order, and the same literals (ST-PORT.md, "Addresses").
// BKIP (Europe, Revision 0 and 1): the same symbols in the decomp's config/eur and config/eur1 (main's bss sits 0x20
// higher; overlay 0 differs between the two revisions). Mapped by name, not tested on a European ROM yet.
using st::Addresses;
constexpr Addresses kUsa = {0x027E0198, 0x01FFBDC8, 0x0204AEFC, 0x0204C38C, 0x0204AEDC, 0x02078678, 0x020764A0,
                         0x020BE554, 0x02088964, 0x020BCF60, 0x0218321C, 0x02070128, 0x01FFD43C, 0x02014230,
                         0x02043E30, 0x02102904};
constexpr Addresses kEur = {0x027E0198, 0x01FFBDC8, 0x0204AF1C, 0x0204C3AC, 0x0204AEFC, 0x02078698, 0x020764C0,
                         0x020BE574, 0x02088984, 0x020BCF80, 0x0218323C, 0x02070148, 0x01FFD43C, 0x02014230,
                         0x02043E50, 0x02102924};
constexpr Addresses kEur1 = {0x027E0198, 0x01FFBDC8, 0x0204AF1C, 0x0204C3AC, 0x0204AEFC, 0x020786CC, 0x020764F4,
                          0x020BE5B4, 0x020889D0, 0x020BCFC0, 0x0218343C, 0x0207017C, 0x01FFD43C, 0x02014230,
                          0x02043E50, 0x02102A44};
const Addresses* A = &kUsa;
}  // namespace

// Main 0x02022BCC: MTX_PerspectiveW (G3i_PerspectiveW_; r2 = the aspect ratio, 4.12, the DS's 4:3 0x1555), `before`.
// It builds a projection into the game's memory (the camera's at + 0x88), which the game also uses to turn a touch into
// a point in the world (drawing a path for Zelda, tapping things). So the game's copy stays 4:3, and the widened one
// goes to the geometry engine only (st_load_mtx44, below): a wide copy here drew right but put touches up to 1.75 times
// too far out to the sides at 21:9.
extern "C" int ffcc_wide_scene;
extern "C" int ffcc_wide_block;
namespace {
std::atomic<uint32_t> g_aspect{0x1555};
std::atomic<int> g_extra{0};  // the wide pixels each side (st_train_cannon: its targets out there too)
}
extern "C" void st_perspective_aspect(NtrCpu*) {}

// Main 0x020249EC: G3_LoadMtx44 (r0 = the matrix), `instead`: the game's command 0x16 (MTX_LOAD_4x4) and the matrix's
// 16 words, written to the geometry FIFO (0x04000400), as the function itself does. A perspective matrix (_33 = 0,
// _23 < 0, nothing off the diagonal in the first two rows) whose aspect (_11 / _00) is one of ours (4:3 to 21:9) is sent
// with the aspect chosen now instead, and its scene marked wide; the game's own copy is left at, or put back to, 4:3
// (a save state from before kept a widened one). Spirit Tracks loads its camera's projection this way every frame and
// builds it only when the field of view changes, so a widescreen change shows at once.
void st_train_tick(NtrCpu* c);  // (below)
extern "C" int st_load_mtx44(NtrCpu* c) {
    st_train_tick(c);  // (once a frame, also on the train)
    const uint32_t m = c->r[0];
    if (ntr_rd32(c, m + 0x3C) != 0) return 0;                                // _33: not a perspective projection
    if (int32_t(ntr_rd32(c, m + 0x2C)) >= 0) return 0;                       // _23
    const int32_t m00 = int32_t(ntr_rd32(c, m + 0x00)), m11 = int32_t(ntr_rd32(c, m + 0x14));
    if (m00 <= 0 || m11 <= 0) return 0;
    if (ntr_rd32(c, m + 0x04) | ntr_rd32(c, m + 0x08) | ntr_rd32(c, m + 0x10) | ntr_rd32(c, m + 0x18)) return 0;
    const int64_t now = int64_t(m11) * 4096 / m00;                           // the matrix's aspect, 4.12
    if (now < 0x1500 || now > 0x2800) return 0;                              // (not one of ours: leave it)
    if (std::llabs(now - 0x1555) > 8) ntr_wr32(c, m + 0x00, uint32_t(int64_t(m11) * 4096 / 0x1555));  // the game's: 4:3
    const uint32_t want = ffcc_wide_block == 0 ? g_aspect.load(std::memory_order_relaxed) : 0x1555u;
    if (want == 0x1555u) return 0;                                           // (4:3: the game's own load)
    ntr_wr32(c, 0x04000400u, 0x16u);                                         // MTX_LOAD_4x4
    for (uint32_t i = 0; i < 16; i++)
        ntr_wr32(c, 0x04000400u, i == 0 ? uint32_t(int64_t(m11) * 4096 / int64_t(want)) : ntr_rd32(c, m + i * 4));
    ffcc_wide_scene = 8;
    return 1;
}

// Overlay 0 0x020764A0 (func_ov000_020764c0), `before`: the camera builds its view planes, which decide which actors
// are drawn, from its field of view and the DS's shape: one pair of planes is the other scaled by 3/4 (192 / 256), a
// value the function computes once into a table, with its square (two "done" bits guard them). In widescreen NPCs,
// grass and signs then popped in and out at the sides. Here the table holds the picture's own 1 / aspect (and its
// square) and the "done" bits are set, so the planes take in the whole wide picture; back in 4:3, the DS's 3/4. The
// table and the bits are found in the function's literal pool (+0x1C8, +0x1CC; the same function in every release).
extern "C" void st_camera_planes(NtrCpu* c) {
    const uint32_t fn = A->camera_planes;
    const uint32_t guards = ntr_rd32(c, fn + 0x1C8), table = ntr_rd32(c, fn + 0x1CC);
    if (guards - 0x02000000u >= 0x400000u || table - 0x02000000u >= 0x400000u) return;  // (not the expected code)
    const uint32_t aspect = ffcc_wide_block == 0 ? g_aspect.load(std::memory_order_relaxed) : 0x1555u;
    const uint32_t inv = uint32_t((4096u * 4096u + aspect / 2) / aspect);  // 4.12: 0x0C00 at 4:3
    if (ntr_rd32(c, table + 4) != inv) {
        ntr_wr32(c, table + 4, inv);
        ntr_wr32(c, table + 0, (inv * inv + 0x800u) >> 12);
    }
    ntr_wr32(c, guards + 12, ntr_rd32(c, guards + 12) | 1u);
    ntr_wr32(c, guards + 8, ntr_rd32(c, guards + 8) | 1u);
}

// The native D-pad controls (st_pad.cpp).
extern "C" void st_pad_field(NtrCpu* c);
extern "C" int st_pad_move(NtrCpu* c);
extern "C" int st_pad_action(NtrCpu* c);
extern "C" int st_pad_a_hold(NtrCpu* c);
extern "C" int st_pad_a_tap(NtrCpu* c);
extern "C" int st_pad_roll(NtrCpu* c);
extern "C" int st_pad_by(NtrCpu* c);
extern "C" int st_train_speed(NtrCpu* c);
extern "C" void st_train_update(NtrCpu* c);  // (below)
extern "C" int st_train_look(NtrCpu* c);      // (below)
extern "C" void st_train_cannon(NtrCpu* c);   // (below)

// ITCM 0x01FFBD70: OS_IrqHandler.
extern "C" void st_os_irq_handler(NtrCpu* c) { ntr::nitro::irq_handler(c, A->os_irq_table, A->os_irq_handler_thread_switch); }

// DS Protect (overlay 1): its checks are encrypted in the ROM and decrypted only while they run, so their recompiled
// code would be noise. The game calls them through the DSProt_* wrappers, which these replace with the answers of a
// genuine cartridge. DSProt_Detect<X>(callback): nothing detected, returns 0 and never calls the callback.
extern "C" void st_dsprot_detect(NtrCpu* c) { c->r[0] = 0; }
// DSProt_DetectNot<X>(callback): "not X" holds, so the callback (if any) is called and the result is 1.
extern "C" void st_dsprot_detect_not(NtrCpu* c) {
    const uint32_t callback = c->r[0];
    if (callback) ntr_call(c, callback);
    c->r[0] = 1;
}

namespace st {

const Addresses& addresses() { return *A; }

bool select_release(const std::string& game_code, int revision) {
    if (game_code == "BKIE") A = &kUsa;
    else if (game_code == "BKIP" && revision == 0) A = &kEur;
    else if (game_code == "BKIP" && revision == 1) A = &kEur1;
    else return false;
    return true;
}

void* find_hook(const char* name) {
    static const struct {
        const char* name;
        void* fn;
    } kHooks[] = {
        {"st_os_irq_handler", reinterpret_cast<void*>(&st_os_irq_handler)},
        {"st_perspective_aspect", reinterpret_cast<void*>(&st_perspective_aspect)},
        {"st_load_mtx44", reinterpret_cast<void*>(&st_load_mtx44)},
        {"st_camera_planes", reinterpret_cast<void*>(&st_camera_planes)},
        {"st_dsprot_detect", reinterpret_cast<void*>(&st_dsprot_detect)},
        {"st_dsprot_detect_not", reinterpret_cast<void*>(&st_dsprot_detect_not)},
        {"st_stick_move", reinterpret_cast<void*>(&st_stick_move)},
        {"st_pad_field", reinterpret_cast<void*>(&st_pad_field)},
        {"st_pad_move", reinterpret_cast<void*>(&st_pad_move)},
        {"st_pad_action", reinterpret_cast<void*>(&st_pad_action)},
        {"st_pad_a_hold", reinterpret_cast<void*>(&st_pad_a_hold)},
        {"st_pad_a_tap", reinterpret_cast<void*>(&st_pad_a_tap)},
        {"st_pad_roll", reinterpret_cast<void*>(&st_pad_roll)},
        {"st_pad_by", reinterpret_cast<void*>(&st_pad_by)},
        {"st_train_speed", reinterpret_cast<void*>(&st_train_speed)},
        {"st_train_update", reinterpret_cast<void*>(&st_train_update)},
        {"st_train_look", reinterpret_cast<void*>(&st_train_look)},
        {"st_train_cannon", reinterpret_cast<void*>(&st_train_cannon)},
        {"ntr_nitro_save_context", reinterpret_cast<void*>(&ntr_nitro_save_context)},
        {"ntr_nitro_load_context", reinterpret_cast<void*>(&ntr_nitro_load_context)},
        {"ntr_nitro_init_context", reinterpret_cast<void*>(&ntr_nitro_init_context)},
        {"st_text_obj_init", reinterpret_cast<void*>(&st_text_obj_init)},
        {"st_text_obj_deinit", reinterpret_cast<void*>(&st_text_obj_deinit)},
        {"st_text_clear", reinterpret_cast<void*>(&st_text_clear)},
        {"st_text_obj_clear", reinterpret_cast<void*>(&st_text_obj_clear)},
        {"st_text_clear_area", reinterpret_cast<void*>(&st_text_clear_area)},
        {"st_text_draw_char", reinterpret_cast<void*>(&st_text_draw_char)},
        {"st_text_obj_draw", reinterpret_cast<void*>(&st_text_obj_draw)},
        {"st_text_oam_flush", reinterpret_cast<void*>(&st_text_oam_flush)},
    };
    for (const auto& h : kHooks)
        if (std::strcmp(h.name, name) == 0) return h.fn;
    return nullptr;
}

void set_wide_extra(int extra) {
    g_extra = std::max(extra, 0);
    g_aspect = extra > 0 ? uint32_t(((256 + 2 * extra) * 4096 + 96) / 192) : 0x1555u;
}

}  // namespace st

// The train's gamepad controls (st_train.hpp), from the OAM flush's hook (st_text.cpp) and G3_LoadMtx44's: at least
// once a frame. Europe revision 0 only (the object's state addresses are that release's).
namespace {
// Its first word is a pointer to the lever's state (0x02138F9C at slow speed, 0x02138F8C in neutral, 0x02138FAC then
// 0x02138F5C as the train comes to a stop: one per state, in a table).
constexpr uint32_t kTrainControlsState = 0x02138F00, kTrainControlsStateEnd = 0x02139000;
constexpr uint32_t kHeapUsed = 0x5544;  // NitroSDK's expanded heap: a used block's header ('UD'), 0x10 before it
constexpr uint32_t kNotch = 0x1FC;      // the gear lever: 3 full speed, 2 slow, 1 neutral, 0 reverse
constexpr int32_t kWhistlePull = 8;     // the whistle cord pulled all the way down (st_train_update)
// The rail switch (st_train_update): the train's switch object (the train + 0x10) and the game's own functions for it,
// as its touch screen code (overlay 26 0x020DB2A4) calls them when the handle is slid. Europe revision 0.
constexpr uint32_t kSwitch = 0x10;           // the train's switch object
constexpr uint32_t kSwitchFork = 0x1C4;      // ...the fork ahead (< 0: none, and no handle shown; 0x020FA358)
constexpr uint32_t kSwitchIsRight = 0x020FA73C;  // (switch) -> set to the right, as the screen shows it
constexpr uint32_t kSwitchFlip = 0x020EEA18;     // (switch): the other way (its + 0x3C: 1 <-> 3)
constexpr uint32_t kSwitchApply = 0x020FA920;    // (switch): the fork's points follow it (nothing without a fork)
constexpr uint32_t kPlaySound = 0x0206DB44;      // (0x020B5214, sound)
constexpr uint32_t kSoundSwitch = 0x9017;        // ...the handle's click
// The view (st_train_look): the train's camera, its state while it turns back behind the train by itself (the game asks
// for it, 0x021419C8 bit 0; not turned by a touch then) and its targets' setters (they keep them in its bounds; the
// camera eases towards them, 0x02130928). Europe revision 0.
constexpr uint32_t kCameraState = 0x0C, kCameraRecentring = 0x021419A8;
constexpr uint32_t kCameraPitch = 0x66, kCameraYaw = 0x68;  // (s16) the targets
constexpr uint32_t kCameraSetPitch = 0x02130740, kCameraSetYaw = 0x02130780;

// Calls one of the game's functions from a hook, as a call from there would (r0, r1 its arguments), and gives back its
// r0; the hook's registers are kept.
uint32_t call_game(NtrCpu* c, uint32_t fn, uint32_t r0, uint32_t r1 = 0) {
    uint32_t saved[16];
    std::memcpy(saved, c->r, sizeof saved);
    c->r[13] = (saved[13] - 64) & ~7u;
    c->r[0] = r0, c->r[1] = r1;
    ntr_call(c, fn);
    const uint32_t ret = c->r[0];
    std::memcpy(c->r, saved, sizeof saved);
    return ret;
}
std::array<uint32_t, 8> g_trains{};     // the train controls objects (live, and dead copies), while on the train
int g_train_count = 0;
int g_train_scan = 0;

// The game's own test, UnkStruct_027e09a4::IsTrain (ITCM 0x01FFD3D8), done with reads: the current course's entry
// (UnkStruct_027e09a0::GetCourseEntry: *(*(*0x027E09A0) + course * 4), course = **0x027E09A4), and its type (+ 0x10)
// in the table at 0x020B21C4 is 30 on the train. (Off the train the controls object can still be in memory: the game
// drops its heaps whole when the scene changes, so the object alone does not say the train is on.)
bool on_train(NtrCpu* c) {
    const auto ram = [](uint32_t p) { return p - 0x02000000u < 0x400000u; };
    const uint32_t self = ntr_rd32(c, 0x027E09A4), courses = ntr_rd32(c, 0x027E09A0);
    if (!ram(self) || !ram(courses)) return false;
    const uint32_t table = ntr_rd32(c, courses);
    if (!ram(table)) return false;
    const uint32_t course = ntr_rd32(c, self);
    if (course > 0x1000) return false;
    const uint32_t entry = ntr_rd32(c, table + course * 4);
    if (!ram(entry)) return false;
    const uint32_t type = ntr_rd32(c, entry + 0x10);
    return type < 0x100 && ntr_rd32(c, 0x020B21C4 + type * 4) == 0x1E;
}

bool is_train_controls(NtrCpu* c, uint32_t obj) {
    const uint32_t state = ntr_rd32(c, obj);
    return state >= kTrainControlsState && state < kTrainControlsStateEnd && ntr_rd32(c, obj - 0x10) == kHeapUsed &&
           ntr_rd32(c, obj + kNotch) <= 3;
}
}  // namespace

void st_train_tick(NtrCpu* c) {
    if (A != &kEur) return;
    if (!on_train(c)) {
        g_train_count = 0;
        g_train_scan = 60;  // (the first frame on the train looks at once)
        st::train::active = false;
        st::train::gear = 0;
        return;
    }
    // Every object that looks like the controls: dead copies from an earlier trip (or the title's demo) can still be
    // in memory, whole, and the first one found was not always the live one. A notch is written to each (a dead copy
    // is nobody's). Looked for again about once a second while on the train, as the live one can come later.
    int kept = 0;
    for (int i = 0; i < g_train_count; i++)
        if (is_train_controls(c, g_trains[size_t(i)])) g_trains[size_t(kept++)] = g_trains[size_t(i)];
    g_train_count = kept;
    if (++g_train_scan >= 60 || g_train_count == 0) {
        if (g_train_scan >= 60 || g_train_scan % 15 == 0) {
            g_train_scan = 0;
            g_train_count = 0;
            for (uint32_t a = 0x020C0010; a < 0x02400000 && g_train_count < int(g_trains.size()); a += 4)
                if (ntr_rd32(c, a) - kTrainControlsState < kTrainControlsStateEnd - kTrainControlsState &&
                    is_train_controls(c, a))
                    g_trains[size_t(g_train_count++)] = a;
        }
    }
    st::train::active = g_train_count > 0;
    if (!g_train_count) return;
    // The notches the frontend queued from the player's B / Y (Train controls "Gamepad"; taken once, however many
    // times the projection is loaded in a frame).
    const int step = st::train::gamepad.load() ? st::train::gear.exchange(0) : (st::train::gear = 0, 0);
    for (int i = 0; step && i < g_train_count; i++) {
        const uint32_t obj = g_trains[size_t(i)];
        const int notch = int(ntr_rd32(c, obj + kNotch));
        const int want = std::clamp(notch + step, 0, 3);
        if (want != notch) ntr_wr32(c, obj + kNotch, uint32_t(want));
    }
}

// Overlay 26 0x020E79F4 (r0 = the train, r1 = how far its whistle cord is pulled: 0 to 8), `before`: the game's own,
// every frame on the train (from its update, 0x020DA83C), with the cord's pull from the stylus (0: let go). It keeps
// the pull (+ 0x33C) and counts the frames it is held (+ 0x338: from 150 on, -1, the cord given up until it is let
// go), and the train whistles while it is pulled, the louder the farther (a stylus: 3, 6, then 8 from y 45 down).
// The train's gamepad controls (st_train.hpp, Train controls "Gamepad") that are the game's own functions, done here,
// in the train's update, with the live train in r0 (not a dead copy in the heap):
// - the whistle button held: the cord pulled all the way, for as long;
// - the rail switch asked to the left or right: with a fork ahead and the switch set the other way, it is flipped
//   and the fork's points follow, with the handle's click, as the game does when the handle is slid that way.
// Europe revision 0 only (with the rest of the train's controls).
extern "C" void st_train_update(NtrCpu* c) {
    const int rail = st::train::rail_switch.exchange(0);
    if (A != &kEur || !st::train::active.load()) return;
    if (st::train::whistle.load() && int32_t(c->r[1]) < kWhistlePull) c->r[1] = uint32_t(kWhistlePull);
    const uint32_t sw = c->r[0] + kSwitch;
    if (rail == 0 || c->r[0] - 0x02000000u >= 0x400000u || int32_t(ntr_rd32(c, sw + kSwitchFork)) < 0) return;
    const bool right = call_game(c, kSwitchIsRight, sw) != 0;
    if (right == (rail > 0)) return;
    call_game(c, kSwitchFlip, sw);
    call_game(c, kSwitchApply, sw);
    call_game(c, kPlaySound, 0x020B5214, kSoundSwitch);
}

// Overlay 26 0x02130690 (r0 = the train's camera, r1 = the touch: + 12 down, + 14 x, + 16 y), `instead`: the camera's
// touch handler, called by the train's touch screen code (0x020DE1C0) at each of its updates. While the picture is
// touched (and the camera is not turning back by itself) it turns the view's targets by the touch's distance from the
// screen's middle: the yaw by -5 * (x - 128), the pitch by 5 * (y - 96). Let go, the view stays where it was turned.
// The right stick (st_train.hpp, view_x / view_y) does it here as a touch that far out would, through the same setters:
// up to 100 across and 65 up and down, as far as the stick's touch reached before (to the left of the lever and the
// cord, below the timer, above the bar).
extern "C" int st_train_look(NtrCpu* c) {
    st::train::controls_frame = st::pad_frame();
    const int x = st::train::view_x.load(), y = st::train::view_y.load();
    if (A != &kEur || (x == 0 && y == 0) || !st::train::active.load()) return 0;
    const uint32_t cam = c->r[0], touch = c->r[1];
    if (cam - 0x02000000u >= 0x400000u || ntr_rd32(c, cam + kCameraState) == kCameraRecentring) return 0;
    if (touch - 0x02000000u < 0x400000u && ntr_rd8(c, touch + 12) != 0) return 0;  // (a finger first)
    const int dx = x * 100 / 1000, dy = y * 65 / 1000;
    const int pitch = int16_t(ntr_rd16(c, cam + kCameraPitch)), yaw = int16_t(ntr_rd16(c, cam + kCameraYaw));
    call_game(c, kCameraSetPitch, cam, uint32_t(pitch + dy * 5));
    call_game(c, kCameraSetYaw, cam, uint32_t(yaw + ((dx * -0x5000) >> 12)));
    return 1;
}

// The train's cannon (st_train.hpp). Europe revision 0.
namespace {
constexpr uint32_t kCannonAim = 0x020E0224;   // (out: the target's handle, the touch screen object, the touch: a Vec2s,
                                              // out: the point aimed at): a tap on the picture made into a shot
constexpr uint32_t kCannonFire = 0x020E6F78;  // (the train, the point: a VecFx32, the target's handle): each car's weapon
constexpr uint32_t kTrainKind = 0x02106564;   // (0): 1 or 6 -> the cannon's range is 10 units, else 15 (as the aim)
constexpr uint32_t kActorManager = 0x027E0CE4;      // its actors: a vector of Actor*, + 0 to + 8
constexpr uint32_t kMapObjectManager = 0x027E0CE8;  // its map objects: an array of MapObject*, + 0 to + 4
constexpr uint32_t kCameraOwner = 0x027E09BC;       // *(+ 0x0C): the camera (its eye at + 0x34)
constexpr uint32_t kTouchTrain = 0x58;              // the touch screen object's train
// The train's models (*0x027E0D00 + 0xE4: four, the engine's, the cannon's, the passenger car's, the freight car's):
// each names its kind (+ 0x04, "Train/cann" for the cannon) and its train's part set (+ 0x98, 0..7: lord, wood, iron,
// bone, euro, fest, cute, gold, the table at 0x020D8484), which the cannon's sight is drawn after (st_train.hpp).
constexpr uint32_t kTrainModels = 0x027E0D00, kTrainModelList = 0xE4, kModelKind = 0x04, kModelSet = 0x98;
constexpr uint32_t kKindCannon = 0x020D845C;        // "Train/cann"

bool ram(uint32_t p) { return p - 0x02000000u < 0x400000u; }

// A call of the game's from a hook with up to four arguments, its stack at `sp` (below the hook's scratch).
uint32_t call_game_at(NtrCpu* c, uint32_t sp, uint32_t fn, uint32_t r0, uint32_t r1, uint32_t r2 = 0, uint32_t r3 = 0) {
    uint32_t saved[16];
    std::memcpy(saved, c->r, sizeof saved);
    c->r[13] = sp & ~7u;
    c->r[0] = r0, c->r[1] = r1, c->r[2] = r2, c->r[3] = r3;
    ntr_call(c, fn);
    const uint32_t ret = c->r[0];
    std::memcpy(c->r, saved, sizeof saved);
    return ret;
}

bool cannon_debug() {
    static const bool on = [] {
        const char* e = std::getenv("ST_CANNON_DEBUG");
        return e && *e && *e != '0';
    }();
    return on;
}
}  // namespace

// Overlay 26 0x020E01C0 (r0 = the train's touch screen object), `before`: the game's own, each frame on the train while
// a car carries a weapon (0x020E7E34, the cannon), where it looks for a tap on the picture: a tap is made into a shot
// by its aim (0x020E0224: the actors with + 0x58 bit 0, + 0x4A and a hit sphere at + 0x34, and the map objects with
// + 0x1C bits 0 and 9 and a collision at + 0x10, within its range of the camera, under the touch; the nearest) and its
// fire (0x020E6F78). Here (Train controls "Gamepad") the same things, in range and on the picture, are looked at
// through the game's world-to-screen, and the one nearest the middle of the picture, within the aim's zone
// (st::train::kAimRadius), is the target, shown by the frontend; RT fires at its middle, as the aim would have it. With
// none, RT fires as a tap on the middle does.
extern "C" void st_train_cannon(NtrCpu* c) {
    if (A != &kEur || !st::train::gamepad.load()) {
        st::train::target_on = false;
        return;
    }
    const uint32_t touch = c->r[0], train = ntr_rd32(c, touch + kTouchTrain);
    const uint32_t owner = ntr_rd32(c, kCameraOwner);
    const uint32_t cam = ram(owner) ? ntr_rd32(c, owner + 0x0C) : 0;
    if (!ram(train) || !ram(cam)) return;
    st::train::cannon_frame = st::pad_frame();
    {
        int kind = -1;
        if (const uint32_t models = ntr_rd32(c, kTrainModels); ram(models))
            for (uint32_t k = 0; k < 4; k++) {
                const uint32_t m = ntr_rd32(c, models + kTrainModelList + k * 4);
                if (ram(m) && ntr_rd32(c, m + kModelKind) == kKindCannon && ntr_rd32(c, m + kModelSet) < 8)
                    kind = int(ntr_rd32(c, m + kModelSet));
            }
        // (debugging: ST_CANNON_KIND=0..7 shows that part set's sight whatever the train)
        static const int forced = [] {
            const char* e = std::getenv("ST_CANNON_KIND");
            return e && *e ? std::atoi(e) : -1;
        }();
        st::train::cannon_kind = forced >= 0 && forced < 8 ? forced : kind;
    }
    // (scratch below the hook's stack: the world-to-screen's out and point, a collision's offset, the aim's out)
    const uint32_t base = (c->r[13] - 0x100u) & ~7u;
    const uint32_t screen = base, point = base + 0x10, offset = base + 0x20, handle_out = base + 0x40,
                   tap = base + 0x48, aimed = base + 0x50;
    const double range = [&] {
        const uint32_t kind = call_game_at(c, base, kTrainKind, 0, 0);
        return (kind == 1 || kind == 6) ? 10.0 : 15.0;
    }();
    const double eye[3] = {double(int32_t(ntr_rd32(c, cam + 0x34))) / 4096.0,
                           double(int32_t(ntr_rd32(c, cam + 0x38))) / 4096.0,
                           double(int32_t(ntr_rd32(c, cam + 0x3C))) / 4096.0};
    const int extra = g_extra.load();
    struct Best {
        uint32_t handle = 0;
        int32_t p[3] = {};
        int x = 0, y = 0;
        double score = 1e30;
    } best;
    static uint64_t log_frame = 0;
    const bool log = cannon_debug() && st::pad_frame() >= log_frame + 30;
    if (log) log_frame = st::pad_frame();
    // One candidate: its middle (world, fx32) in range and on the picture.
    auto consider = [&](const char* kind, uint32_t obj, uint32_t handle, const int32_t p[3]) {
        const double dx = p[0] / 4096.0 - eye[0], dy = p[1] / 4096.0 - eye[1], dz = p[2] / 4096.0 - eye[2];
        const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (dist > range) return;
        for (int k = 0; k < 3; k++) ntr_wr32(c, point + uint32_t(k) * 4, uint32_t(p[k]));
        ntr_wr32(c, screen, 0);
        const bool front = call_game_at(c, base, A->pad_world_to_screen, cam, screen, point, 1) != 0;
        const int x = int16_t(ntr_rd16(c, screen)), y = int16_t(ntr_rd16(c, screen + 2));
        const bool shown = front && x >= -extra && x < 256 + extra && y >= 0 && y < 192;
        if (log)
            std::fprintf(stderr, "cannon: %s %08X (vtable %08X) at %.2f %.2f %.2f, %.2f units, screen %d,%d%s\n", kind,
                         obj, ntr_rd32(c, obj), p[0] / 4096.0, p[1] / 4096.0, p[2] / 4096.0, dist, x, y,
                         shown ? "" : " (off the picture)");
        if (!shown) return;
        const double score = double(x - 128) * (x - 128) + double(y - 96) * (y - 96);
        if (score > double(st::train::kAimRadius) * st::train::kAimRadius || score >= best.score) return;
        best.handle = handle, best.x = x, best.y = y, best.score = score;
        std::memcpy(best.p, p, sizeof best.p);
    };
    if (const uint32_t mgr = ntr_rd32(c, kActorManager); ram(mgr)) {
        const uint32_t begin = ntr_rd32(c, mgr), end = ntr_rd32(c, mgr + 8);
        for (uint32_t s = begin; ram(s) && s < end && s < begin + 4 * 1024; s += 4) {
            const uint32_t a = ntr_rd32(c, s);
            if (!ram(a) || !(ntr_rd32(c, a + 0x58) & 1) || !ntr_rd8(c, a + 0x4A)) continue;
            const uint32_t sphere = ntr_rd32(c, a + 0x34);
            if (!ram(sphere)) continue;
            int32_t p[3];
            for (int k = 0; k < 3; k++)
                p[k] = int32_t(ntr_rd32(c, a + 4 + uint32_t(k) * 4)) + int32_t(ntr_rd32(c, sphere + uint32_t(k) * 4));
            consider("actor", a, ntr_rd32(c, a + 0x8C), p);
        }
    }
    if (const uint32_t mgr = ntr_rd32(c, kMapObjectManager); ram(mgr)) {
        const uint32_t begin = ntr_rd32(c, mgr), end = ntr_rd32(c, mgr + 4);
        for (uint32_t s = begin; ram(s) && s < end && s < begin + 4 * 1024; s += 4) {
            const uint32_t o = ntr_rd32(c, s);
            if (!ram(o)) continue;
            const uint32_t flags = ntr_rd16(c, o + 0x1C), collision = ntr_rd32(c, o + 0x10);
            if (!(flags & 1) || !(flags & 0x200) || !ram(collision)) continue;
            const uint32_t vtable = ntr_rd32(c, collision);
            if (!ram(vtable)) continue;
            for (uint32_t k = 0; k < 16; k += 4) ntr_wr32(c, offset + k, 0);
            call_game_at(c, base, ntr_rd32(c, vtable + 0x10), collision, offset);  // (its middle, from its place)
            int32_t p[3];
            for (int k = 0; k < 3; k++)
                p[k] = int32_t(ntr_rd32(c, o + 4 + uint32_t(k) * 4)) + int32_t(ntr_rd32(c, offset + uint32_t(k) * 4));
            consider("map object", o, ntr_rd32(c, o + 0x38), p);
        }
    }
    st::train::target_x = best.x, st::train::target_y = best.y;
    st::train::target_on = best.score < 1e30;
    if (!st::train::fire.exchange(false)) return;
    if (best.score < 1e30) {
        for (int k = 0; k < 3; k++) ntr_wr32(c, point + uint32_t(k) * 4, uint32_t(best.p[k]));
        if (cannon_debug()) std::fprintf(stderr, "cannon: fire at %d,%d (handle %08X)\n", best.x, best.y, best.handle);
        call_game_at(c, base, kCannonFire, train, point, best.handle);
        return;
    }
    // (nothing to aim at: as a tap on the middle of the picture)
    ntr_wr32(c, handle_out, 0);
    ntr_wr16(c, tap, 128);
    ntr_wr16(c, tap + 2, 96);
    call_game_at(c, base, kCannonAim, handle_out, touch, tap, aimed);
    if (cannon_debug()) std::fprintf(stderr, "cannon: fire ahead (handle %08X)\n", ntr_rd32(c, handle_out));
    call_game_at(c, base, kCannonFire, train, aimed, ntr_rd32(c, handle_out));
}
