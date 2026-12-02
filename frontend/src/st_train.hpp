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
#pragma once

#include <atomic>

namespace st::train {

inline std::atomic<bool> active{false};       // the train controls are on (set by the game thread's hook)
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

}  // namespace st::train
