// Hide Field Icons: the toggle, O on the keyboard and Right on the D-pad unless the settings say otherwise, and when a
// press counts.
//
// The keyboard is read directly (GetAsyncKeyState), only while the game's window is in front, so it does not depend on
// another mod's key handling (UE4SS key binds failed beside other mods: Weather's settings key, 2026-12-12). A pad is
// read two ways and either counts: XInput (Xbox pads, and others through Steam Input) and the game's own key state for
// Gamepad_DPad_Right (PlayerController.IsInputKeyDown), which also sees a pad the game reads itself. D-pad Right is the
// one direction the game's own field prompts never use (Up sniffs with the chocobo and lifts the moogle, Down digs and
// calls the buggy, Left opens quest notes; the game's text has no prompt for Right).
//
// A press counts only while the player walks around: not paused (menus, the map, tutorials), not in a battle, and with
// the field controls on (no scene, conversation or field action under way). Those checks run only when a key goes down.
#pragma once
#include <Windows.h>
#include <Xinput.h>

#include <cstring>
#include <string>

#include "reflect.hpp"
#include "settings.hpp"

namespace HideFieldIcons
{
    void Log(const std::string& line);
    extern bool debug;
}

namespace HideFieldIcons::Input
{
    using namespace RC::Unreal;

    // O: free in the game's default keyboard layout (its Mouse & Keyboard Settings screen, Steam 1.005, 2026-12-21).
    // I was the first choice, but the game moves the camera up with I (with J, K, L for the other directions).
    // The settings can name another letter, or none (0). A letter's virtual key code is the letter.
    inline int keyboard_key = 'O';
    inline Button button = Button::Press;
    constexpr double HoldSeconds = 0.5;
    constexpr int AuditKey = 'O';
    constexpr WORD PadButton = XINPUT_GAMEPAD_DPAD_RIGHT;
    constexpr const wchar_t* PadKey = L"Gamepad_DPad_Right";

    inline bool Foreground()
    {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        return pid == GetCurrentProcessId();
    }
    inline bool Is(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

    // The key alone (Shift may be held: it is the dash). Ctrl+Shift+O is the debug audit.
    inline bool Modified() { return Is(VK_CONTROL) || Is(VK_MENU) || Is(VK_LWIN) || Is(VK_RWIN); }
    inline bool AuditChordDown() { return Is(AuditKey) && Is(VK_CONTROL) && Is(VK_SHIFT) && !Is(VK_MENU); }

    // ---- XInput ----
    using GetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    inline GetStateFn get_state = nullptr;
    // Once, while the mod starts (the game has XInput loaded already); never on the game thread.
    inline void LoadXInput()
    {
        HMODULE m = GetModuleHandleW(L"xinput1_4.dll");
        if (!m) m = LoadLibraryW(L"xinput1_4.dll");
        if (!m) m = LoadLibraryW(L"xinput9_1_0.dll");
        get_state = m ? reinterpret_cast<GetStateFn>(GetProcAddress(m, "XInputGetState")) : nullptr;
        Log(std::string("XInput: ") + (get_state ? "ready" : "not found (the game's own key state still counts)"));
    }
    inline int pad = -1;
    inline DWORD next_slot = 0;
    inline double next_look = 0;
    inline bool XInputDown(double now)
    {
        if (!get_state) return false;
        XINPUT_STATE st{};
        if (pad >= 0 && get_state(DWORD(pad), &st) != ERROR_SUCCESS) pad = -1;
        if (pad < 0) {
            // Asking an empty slot is slow (Windows looks for the device): one slot every 2 s until a pad answers.
            if (now < next_look) return false;
            next_look = now + 2.0;
            const DWORD slot = next_slot;
            next_slot = (next_slot + 1) % 4;
            if (get_state(slot, &st) != ERROR_SUCCESS) return false;
            pad = int(slot);
            Log("XInput pad in slot " + std::to_string(slot));
        }
        return (st.Gamepad.wButtons & PadButton) != 0;
    }

    // ---- The game's objects: the statics, the field API, the player's controller ----
    inline R::Ref statics, field_api, player_controller;
    inline double next_controller_look = 0;
    inline void LookUp()
    {
        statics.Set(R::Find(L"/Script/Engine.Default__GameplayStatics"));
        field_api.Set(R::Find(L"/Script/EndGame.Default__EndFieldAPI"));
        Log(std::string("checks: GameplayStatics ") + (statics.Get() ? "found" : "MISSING (no toggle)") + ", EndFieldAPI " +
            (field_api.Get() ? "found" : "MISSING (a press then counts whenever the game is not paused)"));
    }
    // From the camera manager's owner when the camera update gave us one, else asked of the game once a second
    inline UObject* PlayerController(UObject* camera_manager, UObject* world, double now)
    {
        if (camera_manager) {
            UObject** pc = R::ObjectField(camera_manager, L"PCOwner");
            if (pc && *pc && !player_controller.Same(*pc)) player_controller.Set(*pc);
        }
        if (UObject* pc = player_controller.Get()) return pc;
        if (now < next_controller_look || !world) return nullptr;
        next_controller_look = now + 1.0;
        if (UObject* gs = statics.Get()) {
            UObject* pc = R::Call(gs, L"GetPlayerController", {R::O(L"WorldContextObject", world), R::I(L"PlayerIndex", 0)}).Object();
            if (pc) player_controller.Set(pc);
        }
        return player_controller.Get();
    }
    inline bool ControllerDown(UObject* pc)
    {
        if (!pc) return false;
        uint8_t key[24]{};   // FKey (0x18 in the game's header dump): the key's FName, then an empty TSharedPtr<FKeyDetails>
        const FName n = R::CachedName(PadKey);
        std::memcpy(key, &n, sizeof(FName));
        const R::Result r = R::Call(pc, L"IsInputKeyDown", {R::Struct(L"Key", key, 24)});
        if (!r.called) {
            static bool said = false;
            if (!said) { said = true; Log("the game's key state cannot be read (IsInputKeyDown: " + r.why + "); only XInput pads count"); }
        }
        return r.Bool();
    }

    // ---- Presses ----
    enum class Source { None, Keyboard, Pad };
    inline bool key_was = true, pad_was = true;   // held when the mod starts or the window comes back: not a press
    inline bool hold_done = true;                 // this hold has counted already
    inline double pad_since = 0;
    inline bool audit_was_down = true;
    inline double last_press = -10, last_look = -10;
    // Each pad reader's own presses, so the log shows which of them sees a pad: the harness's virtual Xbox pad reaches
    // both, a pad the game reads itself (a DualSense without Steam Input) only the game's key state
    inline bool xinput_was = true, game_was = true;
    inline uint64_t pad_downs_xinput = 0, pad_downs_game = 0;
    inline std::string press_by;        // the readers that saw the last pad press
    inline Source Poll(double now, UObject* pc)
    {
        // Windows also says whether the key went down since the last look (the low bit): a quick tap that begins and ends
        // within one long frame (an area loading in) would be missed without it. Not after half a second without a look, though: that tap is an old one, from a scene
        // or a talk.
        const SHORT state = keyboard_key ? GetAsyncKeyState(keyboard_key) : SHORT(0);
        if (!Foreground()) { key_was = pad_was = hold_done = audit_was_down = xinput_was = game_was = true; return Source::None; }
        const bool alone = !Modified(), key = (state & 0x8000) != 0 && alone, tapped = (state & 1) != 0 && alone && now - last_look < 0.5;
        last_look = now;
        const bool xinput = button != Button::Off && XInputDown(now);
        const bool game = button != Button::Off && ControllerDown(pc);
        if (xinput && !xinput_was) ++pad_downs_xinput;
        if (game && !game_was) ++pad_downs_game;
        xinput_was = xinput;
        game_was = game;
        const bool pad_down = xinput || game;
        const bool key_edge = (key || tapped) && !key_was, pad_edge = pad_down && !pad_was;
        key_was = key;
        pad_was = pad_down;
        if (pad_edge) { pad_since = now; hold_done = false; }
        if (!pad_down) hold_done = true;
        bool pad_press = pad_edge && button == Button::Press;
        if (button == Button::Hold && !hold_done && now - pad_since >= HoldSeconds) { hold_done = true; pad_press = true; }
        if ((!key_edge && !pad_press) || now - last_press <= 0.15) return Source::None;
        last_press = now;
        if (key_edge) return Source::Keyboard;
        press_by = xinput && game ? "XInput and the game's key state" : xinput ? "XInput only" : "the game's key state only";
        return Source::Pad;
    }
    // A key or button named by a new setting and held down right now is not a press
    inline void Use(const Settings& s)
    {
        if (keyboard_key != s.key) { keyboard_key = s.key; key_was = true; }
        if (button != s.button) { button = s.button; pad_was = hold_done = xinput_was = game_was = true; }
    }
    inline std::string Counts()
    {
        return "; D-pad Right went down: seen by XInput " + std::to_string(pad_downs_xinput) + ", by the game's key state " + std::to_string(pad_downs_game);
    }
    inline bool AuditPressed()
    {
        const bool down = Foreground() && AuditChordDown();
        const bool pressed = down && !audit_was_down;
        audit_was_down = down;
        return pressed;
    }

    // ---- When a press counts ----
    struct Verdict
    {
        bool ok = false;
        std::string why;
    };
    inline Verdict CanToggle(UObject* world)
    {
        if (!world) return {false, "no world yet"};
        UObject* gs = statics.Get();
        if (!gs) return {false, "GameplayStatics not found"};
        if (R::Call(gs, L"IsGamePaused", {R::O(L"WorldContextObject", world)}).Bool()) return {false, "the game is paused (a menu, the map or a tutorial)"};
        if (UObject* api = field_api.Get()) {
            const R::Result battle = R::Call(api, L"IsDuringBattle", {});
            const R::Result control = R::Call(api, L"IsEnableFieldControler", {R::B(L"bEncount", false)});
            if (debug)
                Log(std::string("  checks: battle ") + (battle.called ? (battle.Bool() ? "yes" : "no") : "?") + ", field controls " +
                    (control.called ? (control.Bool() ? "on" : "off") : "?"));
            if (battle.called && battle.Bool()) return {false, "a battle"};
            if (control.called && !control.Bool()) return {false, "the field controls are off (a scene, a conversation, an action or a minigame)"};
        }
        return {true, ""};
    }
}
