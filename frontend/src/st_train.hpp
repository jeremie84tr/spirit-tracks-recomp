// Gamepad controls on the train (Europe, revision 0): the game's own are on the touch screen only. B / Y (the DS's
// buttons, as the pad editor maps them) move the gear lever a notch up / down, A held pulls the whistle cord, the left
// stick pushed left or right sets the rail switch at a fork, and the right stick turns the view. The Train controls
// setting chooses them ("Gamepad") or Button actions' pointer on the train ("Pointer", st_actions.hpp). The frontend
// reads the player's buttons (Button actions take the face buttons from the game) and queues the lever's notches (gear)
// for the hook.
//
// The lever is the touch screen's train controls object (found in the heap by its first word, a pointer to the lever's
// state, 0x02138F00..0x02138FFF; the notch at + 0x1FC: 3 full speed, 2 slow, 1 neutral, 0 reverse), and writing the
// notch is all the game needs: the lever is drawn there, its state follows and the train goes. The rest are the game's
// own functions, called from its code (st_hooks.cpp): the whistle and the rail switch in the train's update
// (st_train_update: the cord's pull, which the game hands each frame to 0x020E79F4, made "pulled down" while the button
// is held; the switch flipped as a slide of its handle does), the view in the camera's touch handler (st_train_look:
// the view's yaw and pitch turned as a touch on the picture would turn them, the stick standing for the touch).
//
// The cannon (once the train has it): the game asks each frame whether a car carries a weapon (0x020E7E34) and only
// then looks for a tap on the picture (0x020E01C0, st_train_cannon). There the hook picks what the cannon can hit -
// the actors and map objects the game's own aim (0x020E0224) takes, in its range and within kAimRadius of the middle of
// the picture (the aim's zone, always drawn by the frontend: the player still aims, by turning the view) - nearest the
// middle, shows it to the frontend (target_*: a sight drawn on it), and RT fires at it through the game's own fire
// (0x020E6F78, the cannonball made by the cars), as a tap on it would; with nothing in the zone, RT fires as a tap on
// the middle.
#pragma once

#include <atomic>

namespace st::train {

inline std::atomic<bool> active{false};       // the train controls are on (set by the game thread's hook)
// The frame (st::pad_frame) the train's touch screen controls last ran (st_train_look, called at each of their
// updates): they stop while a text box (a passenger, Zelda) or the game over screen holds the touch screen, and the
// pointer comes back for it (main.cpp).
inline std::atomic<uint64_t> controls_frame{0};
inline std::atomic<bool> gamepad{true};       // the Train controls setting is "Gamepad" (set by the frontend)
inline std::atomic<int> gear{0};              // notches to move the lever, + up / - down (frontend -> the hook)
inline std::atomic<bool> whistle{false};      // A held: the cord pulled (st_train_update)
inline std::atomic<int> rail_switch{0};       // the rail switch asked to the left (-1) or right (+1) (st_train_update)
inline std::atomic<int> look_x{0}, look_y{0};  // the gamepad's right stick, -1000..1000 (y down; main thread)
// The right stick as the view gets it, 0 in its dead zone or with a finger on the screen (frontend -> st_train_look).
inline std::atomic<int> view_x{0}, view_y{0};
// The gamepad's left stick across, -1000..1000 (main thread): pushed left or right, it sets the rail switch that way at
// a fork (rail_switch; the game's "Slide the handle left or right"). L / R are the overdrive's boost (st_pad.cpp), so
// the stick it is.
inline std::atomic<int> steer_x{0};
// The cannon (st_train_cannon): the frame (st::pad_frame) it could last fire, RT held (main thread), a shot asked for
// (RT pressed: frontend -> the hook), and its target as last picked: on the touch screen, DS pixels (x can be out of
// 0..255 in widescreen, by the wide pixels each side).
inline std::atomic<uint64_t> cannon_frame{0};
inline std::atomic<bool> fire_held{false};
inline std::atomic<bool> fire{false};
inline std::atomic<bool> target_on{false};
inline std::atomic<int> target_x{0}, target_y{0};
// The aim's zone: a target is taken only this far from the middle of the picture (128, 96), DS pixels.
inline constexpr int kAimRadius = 40;
// The cannon's part set (the train's look, which its sight follows): 0 lord (the Spirit Train), 1 wood, 2 iron, 3 bone,
// 4 euro, 5 fest, 6 cute, 7 gold (the game's own names, Train/cann/<name>); -1 not known.
inline std::atomic<int> cannon_kind{-1};

}  // namespace st::train
