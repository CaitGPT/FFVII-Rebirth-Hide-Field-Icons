// Hide Field Icons: the game's field action icons, found as their effect components are made, and switched off or on.
//
// The icons are ten Niagara systems in the game's resident effect pack (/Game/Effect/Resident/Particle/Menu), which the
// game's native field-action code spawns by name (the names are strings in the game's code; no Blueprint is involved).
// UE4SS calls us for every object the game constructs, on whatever thread made it. There we keep only the
// NiagaraComponents (one compare of the class's name, nothing else). On the game thread, at the next safe point, a kept
// component whose Asset is one of the ten is tracked, and SetHiddenInGame hides it. The game's own visibility and
// activation are never touched, so it still spawns, moves and removes its icons as it always does.
//
// Why hidden-in-game and not the component's rendering switch (SetRenderingEnabled), which this mod used first: on the
// Steam copy (2026-12-21, a ladder at Junon) that switch hid nothing, though the flag read off (the chevron blinks, which
// at first looked like a part being hidden); SetHiddenInGame and SetVisibility both hid the icon. Visibility may be the game's own
// switch for its effects; hidden-in-game is a separate flag.
//
// Shown, the mod is hands-off: it gives back only what it turned off and then follows whatever the game sets. Hidden, it
// keeps every tracked icon hidden, each frame, and notes when the game showed one again. Both are counted per
// icon kind, because they tell whether the game uses this switch itself: if it does, the game may also turn an icon off
// while it is hidden, which we cannot see, and showing would then give back an icon the game no longer wants.
//
// Nothing here searches the game's objects: the components come to us as they are made. Per frame we look only at our
// own short lists (the tracked icons, components made in the last two seconds that had no Asset yet, and a slice of the
// older ones that still have none).
#pragma once
#include <Windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "reflect.hpp"

namespace HideFieldIcons
{
    void Log(const std::string& line);
    double Now();
    extern bool debug;
}

namespace HideFieldIcons::Markers
{
    using namespace RC::Unreal;

    // The ten systems, by asset name (FX_Menu_FieldActionMarker_03 is named in the game's code but has no asset).
    inline constexpr const wchar_t* SystemNames[] = {
        L"FX_R_Menu_FieldActionMarker_01",          // octagon and up chevron: ladders, crawl spaces, climbing walls
        L"FX_R_Menu_FieldActionMarker_02",          // crossed octagon: not now
        L"FX_R_Menu_FieldActionMarker_04",          // door
        L"FX_R_Menu_FieldActionMarkerChocobo_01",   // chocobo, flat on the wall of a chocobo climb
        L"FX_R_Menu_FieldActionMarkerChocobo_02",   // chocobo, facing the camera (bounce mushrooms, jumps)
        L"FX_R_Menu_FieldActionMarkerChocobo_03",   // chocobo, facing the camera
        L"FX_R_Menu_FieldActionMarkerChocobo_04",   // crossed chocobo: not now
        L"FX_R_Menu_FieldActionMarkerParkour_01",   // arc
        L"FX_R_Menu_FieldActionMarkerRoll_01",      // turning arrows
        L"FX_R_Menu_FieldActionMarkerRoll_02",
    };
    constexpr int SystemCount = int(sizeof(SystemNames) / sizeof(SystemNames[0]));

    // The names' comparison indices in the game's name table (FNAME_Add: the same entry the assets get when they load).
    // Asset names ending in _01.._04 keep the digits in the name (a leading zero is never split off as a number).
    inline uint32_t system_index[SystemCount]{};
    inline std::atomic<uint32_t> component_class_name{0};   // "NiagaraComponent" (read by OnConstructed on any thread)
    inline bool active = false;                             // CheckNames passed: icons are matched and switched

    inline void Names()
    {
        for (int k = 0; k < SystemCount; ++k) system_index[k] = FName(SystemNames[k], FNAME_Add).GetComparisonIndex();
        component_class_name = FName(STR("NiagaraComponent"), FNAME_Add).GetComparisonIndex();
    }

    // An object's name, read where UE 4.26 keeps it: UObjectBase::NamePrivate at +0x18 (comparison index, then number;
    // Junon Colosseum and Weather read UFunction names there). The installed UE4SS exports its own GetNamePrivate under
    // another type spelling than the headers we build with, so it does not link. Checked once at start (CheckNames).
    inline uint32_t NameIndex(const UObject* o) { return *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(o) + 0x18); }
    inline uint32_t NameNumber(const UObject* o) { return *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(o) + 0x1C); }
    inline bool Layout(UClass* cls);
    // The NiagaraComponent class must carry its name there and have the fields we use; if not, nothing is matched this session
    inline bool CheckNames()
    {
        UObject* cls = R::Find(L"/Script/Niagara.NiagaraComponent");
        const bool ok = cls && NameIndex(cls) == component_class_name.load() && NameNumber(cls) == 0;
        Log(std::string("name check: ") + (!cls ? "the NiagaraComponent class was not found" : ok ? "ok" : "the NiagaraComponent class's name is not where expected") +
            (ok ? "" : "; the icons stay as the game draws them"));
        active = ok && Layout(static_cast<UClass*>(cls));
        if (!active) component_class_name = 0;   // OnConstructed keeps nothing from now on
        return active;
    }

    inline std::string Short(int system)
    {
        if (system < 0 || system >= SystemCount) return "?";
        const std::wstring w(SystemNames[system]);
        return R::Narrow(w.substr(w.find(L"FieldActionMarker") + 17));   // "_01", "Chocobo_02", ...
    }

    // ---- From the construct hook (any thread) ----
    struct Made
    {
        R::Ref ref;
        double t = 0;          // when it was made
        uint64_t frame = 0;    // our frame count then
    };
    inline std::mutex made_mu;
    inline std::vector<Made> made;                 // made_mu
    inline std::atomic<bool> made_any{false};
    inline std::atomic<uint64_t> components_made{0}, made_dropped{0}, frame_count{0};

    inline double Clock() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

    // Called by UE4SS for every object the game constructs, on any thread: a compare, and a lock only for our class.
    inline void OnConstructed(UObject* obj)
    {
        const uint32_t want = component_class_name.load(std::memory_order_relaxed);
        if (!obj || !want) return;
        UClass* cls = obj->GetClassPrivate();
        if (!cls || NameIndex(cls) != want || NameNumber(cls) != 0) return;
        components_made.fetch_add(1, std::memory_order_relaxed);
        Made m{R::Ref(obj), Clock(), frame_count.load(std::memory_order_relaxed)};
        std::lock_guard g(made_mu);
        if (made.size() >= 50000) { made_dropped.fetch_add(1, std::memory_order_relaxed); return; }   // never grow without end
        made.push_back(m);
        made_any.store(true, std::memory_order_release);
    }

    // ---- Game thread from here on ----
    inline bool hidden = true;   // hidden when the game starts (the owner's plan, 2026-12-20)

    struct Mark
    {
        R::Ref ref;
        int system = -1;
        bool game_on = true;     // the drawing the game wants: what we give back when the icons are shown
    };
    inline std::vector<Mark> marks;   // the icons' components

    struct Wait
    {
        R::Ref ref;
        double since = 0;
    };
    inline std::vector<Made> inbox;        // taken from `made`, not looked at yet
    inline std::vector<Wait> waiting;      // made with no Asset yet: looked at each frame for two seconds
    inline std::vector<Wait> dormant;      // still none after that: a slice a frame while they live
    inline size_t dormant_at = 0;
    constexpr size_t DormantCap = 20000;

    // UNiagaraComponent's layout, from reflection, once
    inline UClass* component_class = nullptr;
    inline int asset_off = -1, hidden_container = -1;
    inline FBoolProperty* hidden_flag = nullptr;   // USceneComponent::bHiddenInGame
    inline uint64_t found_total = 0, fixes = 0, reused = 0, same_frame = 0, later_frame = 0, from_dormant = 0, dormant_dropped = 0;
    inline uint64_t slot_reused = 0, game_on_shown = 0, game_off_shown = 0;
    inline uint64_t found_by_system[SystemCount]{}, fixes_by_system[SystemCount]{}, switched_by_system[SystemCount]{};
    inline bool set_failed = false;

    // A line for the log: the first `always` of a kind, up to `in_debug` with debug.txt (the log stops at 2 MB), then
    // only the counts in the status line
    inline bool Say(uint64_t n, uint64_t always = 20, uint64_t in_debug = 300) { return n <= always || (debug && n <= in_debug); }

    // Read from the class itself. 1.0.0 took the class of the first component made since the start; if the game had freed
    // that one and put an object of another class in its memory and object slot, the mod gave up for the session.
    inline bool Layout(UClass* cls)
    {
        const R::Field asset = R::ResolveSlow(cls, L"Asset");
        const R::Field flag = R::ResolveSlow(cls, L"bHiddenInGame");
        UFunction* set = nullptr;
        for (UFunction* f : cls->ForEachFunctionInChain())
            if (f && f->GetName() == L"SetHiddenInGame") { set = f; break; }
        if (!asset.ok() || !asset.prop->IsA<FObjectProperty>() || !flag.ok() || !flag.prop->IsA<FBoolProperty>() || !set) {
            Log(std::string("NiagaraComponent is not as expected (Asset ") + (asset.ok() ? "found" : "missing") + ", bHiddenInGame " +
                (flag.ok() ? "found" : "missing") + ", SetHiddenInGame " + (set ? "found" : "missing") + "): the icons stay as the game draws them");
            return false;
        }
        asset_off = asset.container + asset.prop->GetOffset_Internal();
        hidden_flag = static_cast<FBoolProperty*>(flag.prop);
        hidden_container = flag.container;
        component_class = cls;
        char buf[128];
        std::snprintf(buf, sizeof(buf), "NiagaraComponent: Asset at +0x%x, bHiddenInGame at +0x%x, SetHiddenInGame found", asset_off,
                      flag.container + flag.prop->GetOffset_Internal());
        Log(buf);
        return true;
    }

    // Which of the ten an asset is, or -1. A component's Asset is a property, so it stays loaded while the component names it.
    inline int SystemOf(UObject* asset)
    {
        if (!asset || NameNumber(asset) != 0) return -1;
        const uint32_t i = NameIndex(asset);
        for (int k = 0; k < SystemCount; ++k)
            if (system_index[k] == i) return k;
        return -1;
    }
    inline UObject* AssetOf(UObject* c) { return *reinterpret_cast<UObject**>(reinterpret_cast<uint8_t*>(c) + asset_off); }
    // "Drawn": not hidden in game (the icon may still be out of view, or switched off some other way by the game)
    inline bool Drawn(UObject* c) { return !hidden_flag->GetPropertyValueInContainer(reinterpret_cast<uint8_t*>(c) + hidden_container); }
    // Hides or shows an icon, and says once if the switch did not take (a wrong parameter, a changed function)
    inline void SetDrawn(UObject* c, bool on)
    {
        const R::Result r = R::Call(c, L"SetHiddenInGame", {R::B(L"NewHidden", !on), R::B(L"bPropagateToChildren", false)});
        if ((!r.called || Drawn(c) != on) && !set_failed) {
            set_failed = true;
            Log(std::string("SetHiddenInGame did not hide or show an icon (") + (r.called ? "the flag kept its value" : r.why) + ")");
        }
    }

    // A live component of our class, or null (gone, a newer object in its memory and slot, a template)
    inline UObject* Live(const R::Ref& ref)
    {
        UObject* c = ref.Get();
        if (!c || c->GetClassPrivate() != component_class) return nullptr;
        if (!ref.SameObject(c)) { ++slot_reused; return nullptr; }   // the newer one came through OnConstructed itself
        if (c->HasAnyFlags(static_cast<EObjectFlags>(RF_ClassDefaultObject | RF_ArchetypeObject))) return nullptr;
        return c;
    }
    inline bool Loading(UObject* c) { return c->HasAnyFlags(static_cast<EObjectFlags>(RF_NeedLoad | RF_NeedPostLoad)); }

    inline void Track(UObject* c, const R::Ref& ref, int system)
    {
        for (const Mark& m : marks)
            if (m.ref.SameObject(c)) return;
        const bool on = Drawn(c);
        marks.push_back(Mark{ref, system, on});
        ++found_total;
        ++found_by_system[system];
        if (hidden && on) SetDrawn(c, false);
        if (Say(found_total, 20, 2000) || found_total % 500 == 0)
            Log("icon " + std::to_string(found_total) + ": " + Short(system) + (hidden ? ", hidden" : ", shown") +
                (on ? "" : " (the game had it hidden)") + (debug ? " in " + R::NameOf(c->GetOuterPrivate()) : ""));
    }

    enum class Look { Gone, NotYet, Other, Icon };
    inline Look LookAt(const R::Ref& ref)
    {
        UObject* c = Live(ref);
        if (!c) return Look::Gone;
        if (Loading(c)) return Look::NotYet;
        const int s = SystemOf(AssetOf(c));
        if (s >= 0) { Track(c, ref, s); return Look::Icon; }
        return AssetOf(c) ? Look::Other : Look::NotYet;
    }

    // Components made since the last call. Called at every safe point (each Blueprint tick, and the camera update after
    // them), so an icon made during a frame is switched off within that frame. A few thousand at most per call (the
    // first call after start-up has every component made while the game started).
    inline void TakeNew()
    {
        if (made_any.load(std::memory_order_acquire)) {
            std::lock_guard g(made_mu);
            if (inbox.empty()) inbox.swap(made);
            else { inbox.insert(inbox.end(), made.begin(), made.end()); made.clear(); }
            made_any.store(false, std::memory_order_relaxed);
        }
        if (inbox.empty()) return;
        if (!active) { inbox.clear(); return; }
        const double now = Clock();
        const uint64_t frame = frame_count.load(std::memory_order_relaxed);
        size_t done = 0;
        for (; done < inbox.size() && done < 4000; ++done) {
            const Made& m = inbox[done];
            const Look l = LookAt(m.ref);
            if (l == Look::NotYet) waiting.push_back(Wait{m.ref, now});
            else if (l == Look::Icon) {
                ++(m.frame == frame ? same_frame : later_frame);
                if (debug && same_frame + later_frame <= 2000) {
                    char buf[96];
                    std::snprintf(buf, sizeof(buf), "  caught %.1f ms after it was made, %llu frame(s) later", (now - m.t) * 1000.0,
                                  static_cast<unsigned long long>(frame - m.frame));
                    Log(buf);
                }
            }
        }
        inbox.erase(inbox.begin(), inbox.begin() + std::ptrdiff_t(done));
    }

    // Once, when the mod starts: effect components made before UE4SS called us (it can take a while to start, and the
    // game may be in the field by then). One pass over the game's objects, comparing each one's class.
    inline void FindEarlier()
    {
        const double t = Clock();
        size_t looked = 0, kept = 0;
        const uint64_t frame = frame_count.load(std::memory_order_relaxed);
        UObjectGlobals::ForEachUObject([&](UObject* o, int32, int32) {
            ++looked;
            if (o && o->GetClassPrivate() == component_class &&
                !o->HasAnyFlags(static_cast<EObjectFlags>(RF_ClassDefaultObject | RF_ArchetypeObject | RF_BeginDestroyed | RF_FinishDestroyed))) {
                inbox.push_back(Made{R::Ref(o), t, frame});   // one that also came through the hook is tracked once (Track)
                ++kept;
            }
            return RC::LoopAction::Continue;
        });
        char buf[128];
        std::snprintf(buf, sizeof(buf), "earlier effect components: %zu, of %zu objects, in %.1f ms", kept, looked, (Clock() - t) * 1000.0);
        Log(buf);
    }

    // Once a frame: components still waiting for an Asset, and the tracked icons kept as we want them.
    inline void Frame(double now)
    {
        if (!active || !component_class) return;
        for (size_t i = 0; i < waiting.size();) {
            bool drop = LookAt(waiting[i].ref) != Look::NotYet;
            if (!drop && now - waiting[i].since > 2.0) {
                if (dormant.size() < DormantCap) dormant.push_back(waiting[i]);
                else if (dormant_dropped++ == 0) Log("more than 20000 effect components without an effect: the newest are not watched");
                drop = true;
            }
            if (drop) { waiting[i] = waiting.back(); waiting.pop_back(); continue; }
            ++i;
        }
        // Older components with no effect yet (given one later, if the game does that): 64 a frame
        for (int k = 0; k < 64 && !dormant.empty(); ++k) {
            if (dormant_at >= dormant.size()) dormant_at = 0;
            const Wait& w = dormant[dormant_at];
            const Look l = LookAt(w.ref);
            if (l == Look::NotYet) { ++dormant_at; continue; }
            if (l == Look::Icon) {
                ++from_dormant;
                if (Say(from_dormant, 10)) {
                    char buf[128];
                    std::snprintf(buf, sizeof(buf), "  an icon was given its effect %.1f s after its component was made", now - w.since + 2.0);
                    Log(buf);
                }
            }
            dormant[dormant_at] = dormant.back();
            dormant.pop_back();
        }
        // The tracked icons: gone ones dropped; one given another effect gets back what we took and is dropped; one with
        // no effect for now is left as it is. Hidden, the rest stay off; shown, we only note what the game sets.
        for (size_t i = 0; i < marks.size();) {
            Mark& m = marks[i];
            UObject* c = Live(m.ref);
            bool drop = !c;
            if (c && AssetOf(c)) {
                const int s = SystemOf(AssetOf(c));
                if (s < 0) {
                    if (hidden && m.game_on && !Drawn(c)) SetDrawn(c, true);
                    ++reused;
                    if (Say(reused, 10)) Log("a tracked icon's component now draws another effect: given back");
                    drop = true;
                } else {
                    m.system = s;
                    const bool on = Drawn(c);
                    if (!hidden) {
                        // Shown, we only follow: a change here is the game hiding or showing the icon itself
                        if (on != m.game_on) {
                            ++(on ? game_on_shown : game_off_shown);
                            ++switched_by_system[s];
                            if (Say(game_on_shown + game_off_shown))
                                Log("icon " + Short(s) + (on ? " shown" : " hidden") + " by the game (icons shown)");
                        }
                        m.game_on = on;
                    } else if (on) {
                        m.game_on = true;
                        SetDrawn(c, false);
                        ++fixes_by_system[s];
                        if (Say(++fixes)) Log("icon " + Short(s) + " was shown again by the game; hidden again");
                    }
                }
            }
            if (drop) { marks[i] = marks.back(); marks.pop_back(); continue; }
            ++i;
        }
    }

    // Hides or shows every tracked icon; returns how many it switched.
    inline int Toggle()
    {
        hidden = !hidden;
        int n = 0;
        for (Mark& m : marks) {
            UObject* c = Live(m.ref);
            if (!c) continue;
            const bool on = Drawn(c);
            if (hidden) {
                m.game_on = on;
                if (on) { SetDrawn(c, false); ++n; }
            } else if (m.game_on && !on) {
                SetDrawn(c, true);
                ++n;
            }
        }
        return n;
    }

    inline std::string PerSystem(const uint64_t* counts)
    {
        std::string s;
        for (int k = 0; k < SystemCount; ++k)
            if (counts[k]) s += (s.empty() ? " (" : ", ") + Short(k) + " " + std::to_string(counts[k]);
        return s.empty() ? s : s + ")";
    }

    inline std::string Counts()
    {
        std::string s = std::to_string(marks.size()) + " tracked, " + std::to_string(found_total) + " found since start (";
        bool first = true;
        for (int k = 0; k < SystemCount; ++k) {
            if (!found_by_system[k]) continue;
            s += (first ? "" : ", ") + Short(k) + " " + std::to_string(found_by_system[k]);
            first = false;
        }
        s += first ? "none)" : ")";
        s += "; " + std::to_string(components_made.load()) + " effect components made; icons caught before the frame they were made in was drawn " +
             std::to_string(same_frame) + ", later " + std::to_string(later_frame) + ", given their effect later " + std::to_string(from_dormant);
        s += "; waiting " + std::to_string(waiting.size()) + ", without an effect " + std::to_string(dormant.size());
        if (fixes) s += "; turned back on by the game while hidden " + std::to_string(fixes) + PerSystem(fixes_by_system);
        if (game_on_shown || game_off_shown)
            s += "; switched by the game while shown: on " + std::to_string(game_on_shown) + ", off " + std::to_string(game_off_shown) +
                 PerSystem(switched_by_system);
        if (reused) s += "; reused for other effects " + std::to_string(reused);
        if (slot_reused) s += "; newer objects in tracked ones' slots " + std::to_string(slot_reused);
        if (set_failed) s += "; SetHiddenInGame FAILED at least once";
        if (made_dropped.load()) s += "; NOT looked at (queue full) " + std::to_string(made_dropped.load());
        return s;
    }

    // A 12-byte FVector returned by a UFunction (K2_GetComponentLocation, K2_GetActorLocation); false if not called
    inline bool VectorOf(const R::Result& r, float out[3])
    {
        if (!r.called || !r.ret || r.ret->GetElementSize() != 12) return false;
        std::memcpy(out, r.params.data() + r.ret->GetOffset_Internal(), 12);
        return true;
    }

    // Debug only (debug.txt beside the mod, then Ctrl+Shift+O): every NiagaraComponent in the game (subclasses too), to
    // check that no icon escapes us, then the effects nearest the player with their distance, so an icon seen on screen
    // can be named. A search of all objects and a call per effect: a hitch of a few hundred ms, so never outside debug.
    inline void Audit(UObject* statics, UObject* world)
    {
        if (!component_class) { Log("audit: no effect component seen yet"); return; }
        std::vector<UObject*> all;
        UObjectGlobals::FindAllOf(STR("NiagaraComponent"), all);   // walks each object's class chain: subclasses too
        float me[3]{};
        bool have_me = false;
        if (statics && world)
            if (UObject* pawn = R::Call(statics, L"GetPlayerPawn", {R::O(L"WorldContextObject", world), R::I(L"PlayerIndex", 0)}).Object())
                have_me = VectorOf(R::Call(pawn, L"K2_GetActorLocation", {}), me);
        struct Near { float d; std::string text; };
        std::vector<std::array<float, 3>> icon_at;   // where each icon stands
        struct Kind { int count = 0, drawing = 0; float nearest = 1e30f; };
        std::map<std::string, Kind> kinds;            // every effect asset in the game: how many, how many drawing
        std::vector<Near> nearby;
        int icons = 0, ours = 0, drawn = 0, untracked = 0, subclass = 0;
        for (UObject* c : all) {
            if (!c || c->HasAnyFlags(static_cast<EObjectFlags>(RF_ClassDefaultObject | RF_ArchetypeObject))) continue;
            const bool base = c->GetClassPrivate() == component_class;
            if (!base) ++subclass;
            UObject* asset = AssetOf(c);   // a subclass keeps its base's layout
            const int s = SystemOf(asset);
            if (s >= 0) {
                ++icons;
                bool tracked = false;
                for (const Mark& m : marks)
                    if (m.ref.SameObject(c)) { tracked = true; break; }
                if (tracked) ++ours;
                if (Drawn(c)) ++drawn;
                if (!tracked && ++untracked <= 10)
                    Log("  audit: NOT tracked: " + Short(s) + (base ? " " : " (subclass " + R::NameOf(c->GetClassPrivate()) + ") ") + R::NameOf(c));
            }
            Kind& kind = kinds[asset ? R::Narrow(asset->GetName()) : std::string("(no effect)")];
            ++kind.count;
            if (Drawn(c) && R::Call(c, L"IsVisible", {}).Bool()) ++kind.drawing;
            float at[3]{};
            if (have_me && !c->HasAnyFlags(static_cast<EObjectFlags>(RF_BeginDestroyed | RF_FinishDestroyed)) &&
                VectorOf(R::Call(c, L"K2_GetComponentLocation", {}), at)) {
                const float dx = at[0] - me[0], dy = at[1] - me[1], dz = at[2] - me[2];
                const float d = std::sqrt(dx * dx + dy * dy + dz * dz) / 100.f;
                kind.nearest = std::min(kind.nearest, d);
                if (s >= 0) icon_at.push_back({at[0], at[1], at[2]});
                if (d <= 30.f) {
                    char where[96];
                    std::snprintf(where, sizeof(where), "%.1f m (%.0f, %.0f, %.0f)", d, at[0], at[1], at[2]);
                    nearby.push_back({d, std::string(where) + " " + (asset ? R::Narrow(asset->GetName()) : std::string("(no effect)")) +
                                            (Drawn(c) ? ", drawing" : ", not drawing") + (s >= 0 ? " [icon]" : "") +
                                            (base ? "" : " [subclass]") + " in " + R::NameOf(c->GetOuterPrivate())});
                }
            }
        }
        Log("audit: " + std::to_string(all.size()) + " effect components (" + std::to_string(subclass) + " of subclasses), " +
            std::to_string(icons) + " icons, " + std::to_string(ours) + " tracked, " + std::to_string(drawn) + " drawing; icons are " +
            (hidden ? "hidden" : "shown"));
        {
            std::string line;
            int n = 0;
            for (const auto& [name, k] : kinds) {
                if (!k.drawing) continue;
                char tail[64];
                std::snprintf(tail, sizeof(tail), " %d/%d", k.drawing, k.count);
                std::string item = name + tail + (k.nearest < 1e29f ? " " + std::to_string(int(k.nearest)) + "m" : std::string());
                line += (line.empty() ? "" : ", ") + item;
                if (++n % 8 == 0) { Log("  audit: drawing (asset drawing/all nearest): " + line); line.clear(); }
            }
            if (!line.empty()) Log("  audit: drawing (asset drawing/all nearest): " + line);
            Log("  audit: " + std::to_string(kinds.size()) + " effect assets in use, " + std::to_string(n) + " of them drawing");
        }
        if (!have_me) { Log("  audit: player position not read; no nearby list"); return; }
        std::sort(nearby.begin(), nearby.end(), [](const Near& a, const Near& b) { return a.d < b.d; });
        char me_text[80];
        std::snprintf(me_text, sizeof(me_text), "(%.0f, %.0f, %.0f)", me[0], me[1], me[2]);
        Log("  audit: " + std::to_string(nearby.size()) + " effects within 30 m of the player at " + me_text + (nearby.size() > 40 ? "; nearest 40:" : ":"));
        for (size_t i = 0; i < nearby.size() && i < 40; ++i) Log("    " + nearby[i].text);

        // Where the game's field actions stand (ladders, crawl spaces, doors, chocobo climb points, mushrooms, branches),
        // the nearest four of each class, so a test can go straight to the next kind of icon. All of them derive from
        // EndFieldActionStateManagedActor (the header dump), so one more search of all objects covers them.
        {
            std::vector<UObject*> actors;
            UObjectGlobals::FindAllOf(STR("EndFieldActionStateManagedActor"), actors);
            struct Spot { float d; float at[3]; };
            std::map<std::string, std::vector<Spot>> by_class;
            int live = 0;
            for (UObject* a : actors) {
                if (!a || a->HasAnyFlags(static_cast<EObjectFlags>(RF_ClassDefaultObject | RF_ArchetypeObject | RF_BeginDestroyed | RF_FinishDestroyed)))
                    continue;
                Spot s{};
                if (!VectorOf(R::Call(a, L"K2_GetActorLocation", {}), s.at)) continue;
                ++live;
                const float dx = s.at[0] - me[0], dy = s.at[1] - me[1], dz = s.at[2] - me[2];
                s.d = std::sqrt(dx * dx + dy * dy + dz * dz) / 100.f;
                by_class[R::Narrow(a->GetClassPrivate()->GetName())].push_back(s);
            }
            Log("  audit: " + std::to_string(live) + " field action actors in " + std::to_string(by_class.size()) +
                " classes; the nearest four of each:");
            for (auto& [name, spots] : by_class) {
                std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.d < b.d; });
                std::string line = "    " + name + " x" + std::to_string(spots.size()) + ":";
                for (size_t i = 0; i < spots.size() && i < 4; ++i) {
                    char item[80];
                    std::snprintf(item, sizeof(item), " %.0f m (%.0f, %.0f, %.0f)", spots[i].d, spots[i].at[0], spots[i].at[1], spots[i].at[2]);
                    line += item;
                }
                Log(line);
            }
        }

        // What else is drawn where an icon stands: every other primitive or decal component within 1.5 m of one
        int listed = 0, looked = 0;
        for (const wchar_t* cls : {STR("PrimitiveComponent"), STR("DecalComponent")}) {
            std::vector<UObject*> comps;
            UObjectGlobals::FindAllOf(cls, comps);
            const bool decal = std::wstring_view(cls) == STR("DecalComponent");
            for (UObject* p : comps) {
                if (!p || p->HasAnyFlags(static_cast<EObjectFlags>(RF_ClassDefaultObject | RF_ArchetypeObject | RF_BeginDestroyed | RF_FinishDestroyed)))
                    continue;
                if (p->GetClassPrivate() == component_class) continue;   // the effects are listed above
                ++looked;
                float at[3]{};
                if (!VectorOf(R::Call(p, L"K2_GetComponentLocation", {}), at)) continue;
                float best = 1e30f;
                for (const auto& ia : icon_at) {
                    const float dx = at[0] - ia[0], dy = at[1] - ia[1], dz = at[2] - ia[2];
                    best = std::min(best, std::sqrt(dx * dx + dy * dy + dz * dz));
                }
                if (best > 150.f) continue;
                UObject* mat = decal ? R::Call(p, L"GetDecalMaterial", {}).Object() : R::Call(p, L"GetMaterial", {R::I(L"ElementIndex", 0)}).Object();
                UObject* owner = R::Call(p, L"GetOwner", {}).Object();
                char where[96];
                std::snprintf(where, sizeof(where), "%.2f m from an icon (%.0f, %.0f, %.0f) ", best / 100.f, at[0], at[1], at[2]);
                Log("    near an icon: " + std::string(where) + R::Narrow(p->GetClassPrivate()->GetName()) + " " + R::Narrow(p->GetName()) +
                    (R::Call(p, L"IsVisible", {}).Bool() ? ", visible" : ", not visible") + ", material " + (mat ? R::NameOf(mat) : std::string("-")) +
                    ", owner " + (owner ? R::NameOf(owner) : std::string("-")));
                if (++listed >= 60) break;
            }
            if (listed >= 60) break;
        }
        Log("  audit: " + std::to_string(looked) + " other components looked at, " + std::to_string(listed) + " within 1.5 m of the " +
            std::to_string(icon_at.size()) + " icons");
    }
}
