/*
  Simple DirectMedia Layer
  Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.
*/
#include "SDL_internal.h"

#ifdef SDL_JOYSTICK_SWITCH

// libnx (Nintendo Switch) joystick driver, using the HID pad API.
//
// OpenLF2 changes: every connected controller is its own joystick (players 1-8, with the
// handheld console as player 1), single Joy-Cons are held sideways with their buttons
// turned to match, and SL/SR are reported as the shoulder buttons L/R.

#include <switch.h>

#include "../SDL_sysjoystick.h"

// Button indices; their order defines the gamepad mapping below.
enum
{
    BUTTON_A, BUTTON_B, BUTTON_X, BUTTON_Y, BUTTON_L, BUTTON_R, BUTTON_ZL, BUTTON_ZR,
    BUTTON_MINUS, BUTTON_PLUS, BUTTON_STICKL, BUTTON_STICKR,
    BUTTON_UP, BUTTON_DOWN, BUTTON_LEFT, BUTTON_RIGHT,
    NB_BUTTONS
};

// A full controller (Pro Controller, handheld, Joy-Con pair): button index -> libnx flags.
static const u64 button_map[NB_BUTTONS] = {
    HidNpadButton_A,
    HidNpadButton_B,
    HidNpadButton_X,
    HidNpadButton_Y,
    HidNpadButton_L | HidNpadButton_AnySL,
    HidNpadButton_R | HidNpadButton_AnySR,
    HidNpadButton_ZL,
    HidNpadButton_ZR,
    HidNpadButton_Minus,
    HidNpadButton_Plus,
    HidNpadButton_StickL,
    HidNpadButton_StickR,
    HidNpadButton_Up,
    HidNpadButton_Down,
    HidNpadButton_Left,
    HidNpadButton_Right,
};

// A single Joy-Con held sideways (SL/SR on top). The four face buttons are reported by where
// they sit when held so: the right one is A, the bottom one B, the top one X and the left one
// Y, as on a full controller.
static const u64 left_joycon_map[NB_BUTTONS] = {
    HidNpadButton_Down,    // right when sideways
    HidNpadButton_Left,    // bottom
    HidNpadButton_Right,   // top
    HidNpadButton_Up,      // left
    HidNpadButton_LeftSL,
    HidNpadButton_LeftSR,
    0, 0,
    0,
    HidNpadButton_Minus,   // the only menu button: start
    HidNpadButton_StickL,
    0,
    0, 0, 0, 0,
};
static const u64 right_joycon_map[NB_BUTTONS] = {
    HidNpadButton_X,       // right when sideways
    HidNpadButton_A,       // bottom
    HidNpadButton_Y,       // top
    HidNpadButton_B,       // left
    HidNpadButton_RightSL,
    HidNpadButton_RightSR,
    0, 0,
    0,
    HidNpadButton_Plus,
    HidNpadButton_StickR,
    0,
    0, 0, 0, 0,
};

#define MAX_PADS 8

typedef struct SwitchPad
{
    PadState pad;
    bool connected;
    SDL_JoystickID instance_id;
    Uint32 previous;
} SwitchPad;

static SwitchPad pads[MAX_PADS];

struct joystick_hwdata
{
    int slot;
};

static bool single_style(u32 style, u32 tag)
{
    const u32 other = HidNpadStyleTag_NpadFullKey | HidNpadStyleTag_NpadHandheld |
                      HidNpadStyleTag_NpadJoyDual | HidNpadStyleTag_NpadJoyLeft |
                      HidNpadStyleTag_NpadJoyRight;
    return (style & tag) != 0 && (style & (other & ~tag)) == 0;
}

// The slot (0-7) of the connected controller at `device_index`, in player order; -1 if none.
static int slot_of(int device_index)
{
    for (int slot = 0; slot < MAX_PADS; slot++) {
        if (pads[slot].connected && device_index-- == 0) {
            return slot;
        }
    }
    return -1;
}

static void SWITCH_JoystickDetect(void);

static bool SWITCH_JoystickInit(void)
{
    padConfigureInput(MAX_PADS, HidNpadStyleSet_NpadStandard);
    // A single Joy-Con is a sideways controller of its own.
    hidSetNpadJoyHoldType(HidNpadJoyHoldType_Horizontal);
    SDL_zeroa(pads);
    for (int slot = 0; slot < MAX_PADS; slot++) {
        u64 mask = 1ULL << (HidNpadIdType_No1 + slot);
        if (slot == 0) {
            mask |= 1ULL << HidNpadIdType_Handheld; // the console's attached Joy-Cons are player 1
        }
        padInitializeWithMask(&pads[slot].pad, mask);
    }
    SWITCH_JoystickDetect();
    return true;
}

static int SWITCH_JoystickGetCount(void)
{
    int count = 0;
    for (int slot = 0; slot < MAX_PADS; slot++) {
        if (pads[slot].connected) {
            count++;
        }
    }
    return count;
}

static void SWITCH_JoystickDetect(void)
{
    for (int slot = 0; slot < MAX_PADS; slot++) {
        SwitchPad *entry = &pads[slot];
        padUpdate(&entry->pad);
        const bool connected = padIsConnected(&entry->pad);
        if (connected && !entry->connected) {
            entry->connected = true;
            entry->previous = 0;
            entry->instance_id = SDL_GetNextObjectID();
            SDL_PrivateJoystickAdded(entry->instance_id);
        } else if (!connected && entry->connected) {
            entry->connected = false;
            SDL_PrivateJoystickRemoved(entry->instance_id);
            entry->instance_id = 0;
        }
    }
}

static bool SWITCH_JoystickIsDevicePresent(Uint16 vendor_id, Uint16 product_id, Uint16 version, const char *name)
{
    return false;
}

static const char *SWITCH_JoystickGetDeviceName(int device_index)
{
    return "Nintendo Switch Controller";
}

static const char *SWITCH_JoystickGetDevicePath(int device_index)
{
    return NULL;
}

static int SWITCH_JoystickGetDeviceSteamVirtualGamepadSlot(int device_index)
{
    return -1;
}

static int SWITCH_JoystickGetDevicePlayerIndex(int device_index)
{
    return slot_of(device_index);
}

static void SWITCH_JoystickSetDevicePlayerIndex(int device_index, int player_index)
{
}

static SDL_GUID SWITCH_JoystickGetDeviceGUID(int device_index)
{
    return SDL_CreateJoystickGUIDForName("Nintendo Switch Controller");
}

static SDL_JoystickID SWITCH_JoystickGetDeviceInstanceID(int device_index)
{
    const int slot = slot_of(device_index);
    return slot < 0 ? 0 : pads[slot].instance_id;
}

static bool SWITCH_JoystickOpen(SDL_Joystick *joystick, int device_index)
{
    const int slot = slot_of(device_index);
    if (slot < 0) {
        return SDL_SetError("No such controller");
    }
    joystick->hwdata = (struct joystick_hwdata *)SDL_calloc(1, sizeof(*joystick->hwdata));
    if (!joystick->hwdata) {
        return false;
    }
    joystick->hwdata->slot = slot;
    pads[slot].previous = 0;
    joystick->nbuttons = NB_BUTTONS;
    joystick->naxes = 4; // left stick X/Y, right stick X/Y
    joystick->nhats = 0;
    return true;
}

static bool SWITCH_JoystickRumble(SDL_Joystick *joystick, Uint16 low_frequency_rumble, Uint16 high_frequency_rumble)
{
    return SDL_Unsupported();
}

static bool SWITCH_JoystickRumbleTriggers(SDL_Joystick *joystick, Uint16 left_rumble, Uint16 right_rumble)
{
    return SDL_Unsupported();
}

static bool SWITCH_JoystickSetLED(SDL_Joystick *joystick, Uint8 red, Uint8 green, Uint8 blue)
{
    return SDL_Unsupported();
}

static bool SWITCH_JoystickSendEffect(SDL_Joystick *joystick, const void *data, int size)
{
    return SDL_Unsupported();
}

static bool SWITCH_JoystickSetSensorsEnabled(SDL_Joystick *joystick, bool enabled)
{
    return SDL_Unsupported();
}

static Sint16 clamp_axis(int v)
{
    if (v > SDL_JOYSTICK_AXIS_MAX) {
        v = SDL_JOYSTICK_AXIS_MAX;
    } else if (v < SDL_JOYSTICK_AXIS_MIN) {
        v = SDL_JOYSTICK_AXIS_MIN;
    }
    return (Sint16)v;
}

static void SWITCH_JoystickUpdate(SDL_Joystick *joystick)
{
    if (!joystick->hwdata) {
        return;
    }
    SwitchPad *entry = &pads[joystick->hwdata->slot];
    if (!entry->connected) {
        return;
    }
    const Uint64 timestamp = SDL_GetTicksNS();

    padUpdate(&entry->pad);
    const u32 style = padGetStyleSet(&entry->pad);
    const bool left_joycon = single_style(style, HidNpadStyleTag_NpadJoyLeft);
    const bool right_joycon = single_style(style, HidNpadStyleTag_NpadJoyRight);
    const u64 *map = left_joycon ? left_joycon_map : right_joycon ? right_joycon_map : button_map;

    const u64 raw = padGetButtons(&entry->pad);
    Uint32 held = 0;
    for (int i = 0; i < NB_BUTTONS; i++) {
        if (raw & map[i]) {
            held |= 1u << i;
        }
    }
    const Uint32 changed = held ^ entry->previous;
    for (int i = 0; changed && i < NB_BUTTONS; i++) {
        if (changed & (1u << i)) {
            SDL_SendJoystickButton(timestamp, joystick, (Uint8)i, (held & (1u << i)) ? true : false);
        }
    }
    entry->previous = held;

    // Sticks: libnx reports roughly +/-32767, Y up-positive. SDL wants Y down-positive, so
    // negate. A single right Joy-Con's only stick is its "right" stick: report it as the left one.
    HidAnalogStickState l = padGetStickPos(&entry->pad, right_joycon ? 1 : 0);
    HidAnalogStickState r = { 0 };
    if (!left_joycon && !right_joycon) {
        r = padGetStickPos(&entry->pad, 1);
    }
    // A single Joy-Con reports its stick as if held upright, so turn it to match the sideways
    // hold (SL/SR on top), the same turn as its buttons above. Sideways, a left Joy-Con's
    // bottom points right and its rail side points up; a right Joy-Con's top points right and
    // its rail side (its left) points up. Re-checked every frame, so it follows the controller
    // as it is detached, attached or paired.
    if (left_joycon) {
        const HidAnalogStickState upright = l;
        l.x = -upright.y;
        l.y = upright.x;
    } else if (right_joycon) {
        const HidAnalogStickState upright = l;
        l.x = upright.y;
        l.y = -upright.x;
    }
    SDL_SendJoystickAxis(timestamp, joystick, 0, clamp_axis(l.x));
    SDL_SendJoystickAxis(timestamp, joystick, 1, clamp_axis(-l.y));
    SDL_SendJoystickAxis(timestamp, joystick, 2, clamp_axis(r.x));
    SDL_SendJoystickAxis(timestamp, joystick, 3, clamp_axis(-r.y));
}

static void SWITCH_JoystickClose(SDL_Joystick *joystick)
{
    SDL_free(joystick->hwdata);
    joystick->hwdata = NULL;
}

static void SWITCH_JoystickQuit(void)
{
    for (int slot = 0; slot < MAX_PADS; slot++) {
        pads[slot].connected = false;
    }
}

static bool SWITCH_JoystickGetGamepadMapping(int device_index, SDL_GamepadMapping *out)
{
    out->a = (SDL_InputMapping){ EMappingKind_Button, 0 };
    out->b = (SDL_InputMapping){ EMappingKind_Button, 1 };
    out->x = (SDL_InputMapping){ EMappingKind_Button, 2 };
    out->y = (SDL_InputMapping){ EMappingKind_Button, 3 };
    out->leftshoulder = (SDL_InputMapping){ EMappingKind_Button, 4 };
    out->rightshoulder = (SDL_InputMapping){ EMappingKind_Button, 5 };
    out->lefttrigger = (SDL_InputMapping){ EMappingKind_Button, 6 };
    out->righttrigger = (SDL_InputMapping){ EMappingKind_Button, 7 };
    out->back = (SDL_InputMapping){ EMappingKind_Button, 8 };
    out->start = (SDL_InputMapping){ EMappingKind_Button, 9 };
    out->leftstick = (SDL_InputMapping){ EMappingKind_Button, 10 };
    out->rightstick = (SDL_InputMapping){ EMappingKind_Button, 11 };
    out->dpup = (SDL_InputMapping){ EMappingKind_Button, 12 };
    out->dpdown = (SDL_InputMapping){ EMappingKind_Button, 13 };
    out->dpleft = (SDL_InputMapping){ EMappingKind_Button, 14 };
    out->dpright = (SDL_InputMapping){ EMappingKind_Button, 15 };
    out->leftx = (SDL_InputMapping){ EMappingKind_Axis, 0 };
    out->lefty = (SDL_InputMapping){ EMappingKind_Axis, 1 };
    out->rightx = (SDL_InputMapping){ EMappingKind_Axis, 2 };
    out->righty = (SDL_InputMapping){ EMappingKind_Axis, 3 };
    return true;
}

SDL_JoystickDriver SDL_SWITCH_JoystickDriver = {
    SWITCH_JoystickInit,
    SWITCH_JoystickGetCount,
    SWITCH_JoystickDetect,
    SWITCH_JoystickIsDevicePresent,
    SWITCH_JoystickGetDeviceName,
    SWITCH_JoystickGetDevicePath,
    SWITCH_JoystickGetDeviceSteamVirtualGamepadSlot,
    SWITCH_JoystickGetDevicePlayerIndex,
    SWITCH_JoystickSetDevicePlayerIndex,
    SWITCH_JoystickGetDeviceGUID,
    SWITCH_JoystickGetDeviceInstanceID,
    SWITCH_JoystickOpen,
    SWITCH_JoystickRumble,
    SWITCH_JoystickRumbleTriggers,
    SWITCH_JoystickSetLED,
    SWITCH_JoystickSendEffect,
    SWITCH_JoystickSetSensorsEnabled,
    SWITCH_JoystickUpdate,
    SWITCH_JoystickClose,
    SWITCH_JoystickQuit,
    SWITCH_JoystickGetGamepadMapping
};

#endif // SDL_JOYSTICK_SWITCH
