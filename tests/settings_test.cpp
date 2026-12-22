// The settings file's reader (native/src/settings.hpp), without the game.
#include <cstdio>

#include "../native/src/settings.hpp"

using namespace HideFieldIcons;
static int failed = 0, run = 0;
static void Check(bool ok, const char* what) { ++run; if (!ok) { ++failed; std::printf("   FAIL %s\n", what); } }
static Settings Read(const char* text, std::string* notes = nullptr)
{
    Settings s;
    std::string n;
    ParseSettings(text, s, n);
    if (notes) *notes = n;
    return s;
}

int main()
{
    std::string n;
    Check(Read("") == Settings{}, "an empty file gives the defaults");
    Check(Read("[Toggle]\r\nKeyboardKey=N\r\nControllerButton=Hold D-pad Right\r\n", &n) ==
              Settings{'N', Button::Hold} && n.empty(), "reLink's words, CRLF");
    Check(Read("\xEF\xBB\xBFKeyboardKey = m ; note\nControllerButton = dpad_right", &n) ==
              Settings{'M', Button::Press} && n.empty(), "BOM, spaces, case, a comment, no last line end");
    Check(Read("KeyboardKey=Off\nControllerButton=off", &n) == Settings{0, Button::Off} && n.empty(), "both off");
    Check(Read("KeyboardKey=F5\nControllerButton=Start\nNoSuchKey=1\nnonsense", &n) == Settings{} &&
              n.find("F5") != n.npos && n.find("Start") != n.npos && n.find("NoSuchKey") != n.npos &&
              n.find("nonsense") != n.npos, "bad values are ignored and named");
    Check(Read("KeyboardKey=") == Settings{}, "an empty value");
    std::printf("settings test: %d checks, %d failed\n", run, failed);
    return failed ? 1 : 0;
}
