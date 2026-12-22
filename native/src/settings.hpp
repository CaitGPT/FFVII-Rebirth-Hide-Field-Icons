// Hide Field Icons: reading HideFieldIcons.ini. Plain "Key=Value" lines; sections, case and spaces don't matter; ";" or
// "#" starts a comment. Unknown keys and bad values are ignored and named in the log. No engine types here: the tests
// build this file on its own. (The same small format as our OG Summoning Mechanics.)
#pragma once

#include <cctype>
#include <string>

namespace HideFieldIcons
{
    enum class Button { Off, Press, Hold };

    struct Settings
    {
        char key = 'O';                 // 0: no keyboard key
        Button button = Button::Press;  // Right on the D-pad
        bool operator==(const Settings&) const = default;
    };

    inline std::string Trim(const std::string& s)
    {
        size_t a = 0, b = s.size();
        while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
        while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
        return s.substr(a, b - a);
    }
    // Compared without case, spaces, "_" or "-": "D-pad Right", "dpad right" and "DPadRight" are the same
    inline std::string Word(const std::string& v)
    {
        std::string l;
        for (char ch : v)
            if (ch != ' ' && ch != '_' && ch != '-' && ch != '\t') l += char(std::tolower(static_cast<unsigned char>(ch)));
        return l;
    }

    // Applies the file's values over `s`; `notes` gets " (ignored: ...)" for anything not understood
    inline void ParseSettings(const std::string& text, Settings& s, std::string& notes)
    {
        size_t at = text.rfind("\xEF\xBB\xBF", 0) == 0 ? 3 : 0;
        while (at <= text.size()) {
            size_t end = text.find('\n', at);
            if (end == std::string::npos) end = text.size();
            std::string line = text.substr(at, end - at);
            at = end + 1;
            if (const size_t c = line.find_first_of(";#"); c != std::string::npos) line.resize(c);
            line = Trim(line);
            if (line.empty() || line[0] == '[') continue;
            const size_t eq = line.find('=');
            if (eq == std::string::npos) { notes += " (ignored: " + line + ")"; continue; }
            const std::string key = Word(Trim(line.substr(0, eq))), value = Word(Trim(line.substr(eq + 1)));
            bool ok = true;
            if (key == "keyboardkey") {
                if (value == "off") s.key = 0;
                else if (value.size() == 1 && value[0] >= 'a' && value[0] <= 'z') s.key = char(value[0] - 'a' + 'A');
                else ok = false;
            }
            else if (key == "controllerbutton") {
                if (value == "off") s.button = Button::Off;
                else if (value == "dpadright") s.button = Button::Press;
                else if (value == "holddpadright") s.button = Button::Hold;
                else ok = false;
            }
            else ok = false;
            if (!ok) notes += " (ignored: " + line + ")";
        }
    }

    inline std::string Describe(const Settings& s)
    {
        return std::string("keyboard ") + (s.key ? std::string(1, s.key) : "off") + ", controller " +
               (s.button == Button::Off ? "off" : s.button == Button::Press ? "D-pad Right" : "hold D-pad Right");
    }
}
