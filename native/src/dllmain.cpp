// Hide Field Icons: hides FINAL FANTASY VII REBIRTH's always-on field action icons (ladders, crawl spaces, chocobo
// climbs, bounce mushrooms and the rest) and shows them again at a press of O, or Right on the D-pad, as the 1997
// game showed its arrows at a press of Select. The button prompts near doors and people (Talk, Open) are not touched.
//
// A UE4SS C++ mod for UE4SS 3.0.1 on FINAL FANTASY VII REBIRTH 1.005 (Epic or Steam). markers.hpp finds the icons as the
// game makes them and switches their drawing; input.hpp reads the toggle and
// decides when a press counts.
//
// Settings: HideFieldIcons.ini in End\Mods\HideFieldIcons (where the settings page of Skyler Wallace's reLink edits it) or
// else beside this mod; read again by a background thread when the file changes. Without the file, the defaults hold.
//
// All engine work happens at a safe point on the game thread: the ProcessEvent of a Blueprint ReceiveTick or of the
// camera's BlueprintModifyCamera, checked with the async loader's per-thread slot (game_thread.hpp; a byte pattern that
// must match once, no address table). If the slot is not found, the mod does nothing and says why in HideFieldIcons.log.
// With a file named debug.txt beside the mod, the log says more and Ctrl+Shift+O writes an audit of every icon.
#include <Windows.h>
#include <Mod/CppUserModBase.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UFunction.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <Unreal/NameTypes.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "game_thread.hpp"
#include "markers.hpp"
#include "input.hpp"
#include "settings.hpp"

// Declared here as UE4SS 3.0.1 exports them: Hooks.hpp itself pulls in PolyHook's headers.
namespace RC::Unreal::Hook
{
    using ProcessEventCallback = std::function<void(UObject*, UFunction*, void*)>;
    using StaticConstructObjectPostCallback = std::function<UObject*(const FStaticConstructObjectParameters&, UObject*)>;
    RC_UE_API auto RegisterProcessEventPreCallback(ProcessEventCallback) -> void;
    RC_UE_API auto RegisterStaticConstructObjectPostCallback(StaticConstructObjectPostCallback) -> void;
}

namespace HideFieldIcons
{
    using namespace RC::Unreal;

    constexpr const char* Version = "1.0.1";
    bool debug = false;

    // ---- Log (HideFieldIcons.log beside the mod; the first 2 MB of a session). Written from any thread. ----
    std::mutex log_mutex;
    std::filesystem::path mod_dir;
    void Log(const std::string& line)
    {
        std::lock_guard guard(log_mutex);
        static size_t written = 0;
        if (written > 2u << 20) return;
        SYSTEMTIME t;
        GetSystemTime(&t);
        char stamp[32];
        std::snprintf(stamp, sizeof(stamp), "%02d:%02d:%02d.%03dZ ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
        // Opened once and kept: an open per line is file I/O on the game thread (50-100 ms tails on the owner's laptop).
        static HANDLE file = INVALID_HANDLE_VALUE;
        if (file == INVALID_HANDLE_VALUE && !mod_dir.empty())
            file = CreateFileW((mod_dir / "HideFieldIcons.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        std::string out;
        out.reserve(line.size() + 16);
        out.append(stamp).append(line).append("\n");
        DWORD put = 0;
        if (file == INVALID_HANDLE_VALUE || !WriteFile(file, out.data(), DWORD(out.size()), &put, nullptr)) {
            std::ofstream f(mod_dir / "HideFieldIcons.log", std::ios::app);
            f << out;
        }
        written += out.size();
    }
    // ---- Settings (settings.hpp). Read on the mod's own thread: file access can take 50 ms and more on the game's. ----
    std::mutex settings_mutex;
    Settings pending;                         // settings_mutex
    std::atomic<bool> settings_changed{false}, stop{false};
    std::filesystem::path ini_path;
    std::filesystem::file_time_type ini_time{};
    void LoadSettings(bool first)
    {
        std::error_code ec;
        if (ini_path.empty()) {
            wchar_t exe[MAX_PATH]{};
            GetModuleFileNameW(nullptr, exe, MAX_PATH);
            const auto end = std::filesystem::path(exe).parent_path().parent_path().parent_path();   // End\Binaries\Win64\...
            for (const auto& p : {end / "Mods" / "HideFieldIcons" / "HideFieldIcons.ini", mod_dir / "HideFieldIcons.ini"}) {
                if (!std::filesystem::exists(p, ec)) continue;
                ini_path = p;
                Log(std::string("settings file: ") + (p.parent_path() == mod_dir ? "in the mod's own folder" : "in End\\Mods\\HideFieldIcons"));
                break;
            }
        }
        const auto when = std::filesystem::last_write_time(ini_path, ec);
        if (ini_path.empty() || ec) {
            if (first) Log("settings: no HideFieldIcons.ini; using the defaults");
            return;
        }
        if (!first && when == ini_time) return;
        std::ifstream f(ini_path, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (!f.is_open() || text.empty()) return;     // being written: look again in two seconds
        ini_time = when;
        Settings s;
        std::string notes;
        ParseSettings(text, s, notes);
        Log(std::string(first ? "settings: " : "settings changed: ") + Describe(s) + notes);
        std::lock_guard g(settings_mutex);
        pending = s;
        settings_changed = true;
    }
    // What has reached us since the start, so the log can say which part is missing when nothing happens
    std::atomic<bool> saw_object{false}, saw_event{false}, saw_tick{false}, saw_safe_point{false}, has_started{false};
    void SayIfNotStarted(int seconds)
    {
        if (has_started) return;
        Log("NOT STARTED after " + std::to_string(seconds) + " s, the icons stay as the game draws them: " +
            (!saw_event ? "UE4SS passes on none of the game's events (its ProcessEvent hook; is the UE4SS 1.005 fix installed over UE4SS?)"
             : !saw_tick ? "events come, but no Blueprint tick or camera update (normal while the game is still loading)"
             : !saw_safe_point ? "ticks come, but none on the thread the game thread check expects"
                               : "the first frame was seen; see the lines above") +
            (saw_object ? "" : "; UE4SS reports no new objects either"));
    }
    void WatchSettings()
    {
        for (int n = 1; !stop; ++n) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            if (n == 240 || n == 1200) SayIfNotStarted(n / 4);
            if (n % 8 == 0 && !stop) try { LoadSettings(false); } catch (...) {}
        }
    }

    double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

    // ---- The safe point ----
    uint32_t receive_tick = 0, modify_camera = 0;
    R::Ref camera_context;   // the object whose BlueprintModifyCamera ran: a world context, and the way to the controller
    R::Ref tick_context;     // a ticking actor or component: a world context until the camera gives one
    double first_frame = -1, last_frame = -1, last_camera = -1, next_status = 0;
    bool started = false;
    bool camera_since_boundary = false;   // a camera update came, and no tick since: the next tick begins a new frame
    uint32_t ticks = 0;
    bool no_camera = false;     // the game sends no camera updates now (a talk, a scene): the frame is counted by its ticks
    double longest_gap = 0;     // between two looks at the keys, since the last status line (debug)
    uint64_t presses = 0, toggles = 0, ignored = 0;
    std::string last_status;

    // The camera manager: the camera modifier's owner (or the context itself, if it is one)
    UObject* CameraManager()
    {
        UObject* c = camera_context.Get();
        if (!c) return nullptr;
        if (UObject** owner = R::ObjectField(c, L"CameraOwner")) return *owner;
        return c;
    }
    // A world context for the game's statics: the camera manager (an actor in the player's world), else a ticking object
    UObject* World()
    {
        if (UObject* cm = CameraManager()) return cm;
        return tick_context.Get();
    }

    void OnPress(Input::Source src, UObject* world)
    {
        ++presses;
        const std::string by = src == Input::Source::Keyboard ? std::string(1, char(Input::keyboard_key))
                                                              : (Input::button == Button::Hold ? "D-pad Right held (" : "D-pad Right (") + Input::press_by + ")";
        const Input::Verdict v = Input::CanToggle(world);
        if (!v.ok) {
            if (++ignored <= 30 || (debug && ignored <= 1000)) Log(by + " pressed, not now: " + v.why);
            return;
        }
        ++toggles;
        const int n = Markers::Toggle();
        if (toggles <= 200 || debug || toggles % 50 == 0)
            Log(by + ": icons " + (Markers::hidden ? "hidden" : "shown") + " (" + std::to_string(n) + " switched); " + Markers::Counts());
    }

    void PerFrame(double now)
    {
        if (last_frame > 0 && now - last_frame > longest_gap) longest_gap = now - last_frame;
        last_frame = now;
        UObject* world = World();
        if (settings_changed.exchange(false)) {
            Settings s;
            { std::lock_guard g(settings_mutex); s = pending; }
            Input::Use(s);
        }
        Markers::Frame(now);
        UObject* pc = Input::PlayerController(CameraManager(), world, now);
        if (const Input::Source src = Input::Poll(now, pc); src != Input::Source::None) OnPress(src, world);
        if (debug && Input::AuditPressed()) Markers::Audit(Input::statics.Get(), world);
        if (now >= next_status) {
            next_status = now + (debug ? 30.0 : 300.0);
            const std::string s = Markers::Counts() + Input::Counts();
            if (s != last_status) { Log("status: " + s); last_status = s; }
            if (debug) { Log("  longest time between two looks at the keys: " + std::to_string(int(longest_gap * 1000)) + " ms"); longest_gap = 0; }
        }
    }

    void AtSafePoint(UObject* context, bool camera)
    {
        thread_local bool busy = false;   // our own ProcessEvent calls come back through the hook
        if (busy) return;
        busy = true;
        try {
            if (!started) {
                // Begin 3 s after the first frame: nothing here waits on the game's own start-up, but nothing needs to run in it
                const double now = Now();
                if (first_frame < 0) { first_frame = now; Log("start-up: first frame"); }
                if (now - first_frame >= 3.0) {
                    started = true;
                    if (Markers::CheckNames()) {
                        Input::LookUp();
                        Markers::FindEarlier();
                        has_started = true;
                        Log(std::string("started: the icons are ") + (Markers::hidden ? "hidden" : "shown") + "; the toggle switches them");
                    } else {
                        std::lock_guard g(Markers::made_mu);
                        Markers::made.clear();
                        Markers::made.shrink_to_fit();
                    }
                }
            }
            if (started && Markers::active) {
                // Our frame count, for "caught before the frame it was made in was drawn": a frame is drawn after its camera
                // update, so a new one begins at the first tick after it (an icon made between the two may be drawn once
                // before we see it, and counts as later)
                if (camera) camera_since_boundary = true;
                else if (camera_since_boundary) {
                    camera_since_boundary = false;
                    Markers::frame_count.fetch_add(1, std::memory_order_relaxed);
                }
                if (camera) camera_context.Set(context);
                // New effect components: at every safe point, so an icon made during a frame is off before it is drawn
                Markers::TakeNew();
                // The per-frame work: at the camera update (after the frame's ticks), or from the ticks when no camera update
                // has come for a while. While they come, every 8th tick looks at the clock; without them every
                // tick does, or a short press could fall between two looks (seen in a conversation, 2026-12-22)
                if (camera) {
                    const double now = Now();
                    last_camera = now;
                    no_camera = false;
                    if (now - last_frame >= 0.004) PerFrame(now);
                } else if (no_camera || (++ticks & 7) == 0) {
                    const double now = Now();
                    no_camera = now - last_camera > 0.25;
                    if (no_camera && now - last_frame >= 0.012) {
                        if (context && !tick_context.Same(context)) tick_context.Set(context);
                        Markers::frame_count.fetch_add(1, std::memory_order_relaxed);   // no camera update to count by
                        PerFrame(now);
                    }
                }
            }
        } catch (...) {
            static int said = 0;
            if (said++ < 10) Log("safe point: an error was caught");
        }
        busy = false;
    }

    class Mod : public RC::CppUserModBase
    {
    public:
        Mod()
        {
            ModName = STR("HideFieldIcons");
            ModVersion = STR("1.0.1");
            ModAuthors = STR("CaitGPT");
            ModDescription = STR("Hide Field Icons: hides the field action icons until a press shows them");
            wchar_t path[MAX_PATH]{};
            HMODULE self{};
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&Log), &self);
            GetModuleFileNameW(self, path, MAX_PATH);
            mod_dir = std::filesystem::path(path).parent_path().parent_path();   // ...\HideFieldIcons\dlls\main.dll
            std::error_code ec;
            debug = std::filesystem::exists(mod_dir / "debug.txt", ec);
            SYSTEMTIME t;
            GetSystemTime(&t);
            char day[16];
            std::snprintf(day, sizeof(day), "%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
            // Before UE4SS has found its way into the game: if this is the last line, UE4SS did not finish starting
            Log(std::string("loaded: Hide Field Icons ") + Version + ", " + day + "; waiting for UE4SS to start (its own log is UE4SS.log)");
        }
        ~Mod() override
        {
            stop = true;
            if (watcher.joinable()) watcher.join();
        }

        void on_unreal_init() override
        {
            Log(std::string("start: Hide Field Icons ") + Version + (debug ? " (debug.txt: a fuller log, Ctrl+Shift+O audits)" : ""));
            LoadSettings(true);
            GameThread::Find(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)));
            Log("game thread check: " + GameThread::how);
            if (!GameThread::slot) { Log("the icons stay as the game draws them this session"); return; }
            Input::LoadXInput();
            Markers::Names();
            // FNAME_Add: the entries the game's own functions use (added now if the game has not named them yet)
            receive_tick = FName(STR("ReceiveTick"), FNAME_Add).GetComparisonIndex();
            modify_camera = FName(STR("BlueprintModifyCamera"), FNAME_Add).GetComparisonIndex();
            Log("names: ReceiveTick " + std::to_string(receive_tick) + ", BlueprintModifyCamera " + std::to_string(modify_camera) +
                ", NiagaraComponent " + std::to_string(Markers::component_class_name.load()) + ", FieldActionMarker_01 " + std::to_string(Markers::system_index[0]));
            Hook::RegisterStaticConstructObjectPostCallback([](const FStaticConstructObjectParameters&, UObject* made) -> UObject* {
                if (!saw_object.load(std::memory_order_relaxed)) saw_object = true;
                try { Markers::OnConstructed(made); } catch (...) {}
                return made;
            });
            Hook::RegisterProcessEventPreCallback([](UObject* context, UFunction* function, void*) {
                if (!function) return;
                if (!saw_event.load(std::memory_order_relaxed)) saw_event = true;
                // UObjectBase::NamePrivate's comparison index at +0x18 (UE 4.26 layout; as Junon Colosseum and Weather read it)
                const uint32_t n = *reinterpret_cast<const uint32_t*>(reinterpret_cast<uintptr_t>(function) + 0x18);
                if (n == 0 || (n != receive_tick && n != modify_camera)) return;
                if (!saw_tick.load(std::memory_order_relaxed)) saw_tick = true;
                if (!GameThread::On()) return;
                if (!saw_safe_point.load(std::memory_order_relaxed)) saw_safe_point = true;
                AtSafePoint(context, n == modify_camera);
            });
            watcher = std::thread(WatchSettings);
            Log("hooks: effect components as they are made; safe point at ReceiveTick / BlueprintModifyCamera on the game thread");
        }

    private:
        std::thread watcher;
    };
}

#define MOD_EXPORT __declspec(dllexport)
extern "C"
{
    MOD_EXPORT RC::CppUserModBase* start_mod() { return new HideFieldIcons::Mod(); }
    MOD_EXPORT void uninstall_mod(RC::CppUserModBase* mod) { delete mod; }
}
