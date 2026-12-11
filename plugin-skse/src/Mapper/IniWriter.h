#pragma once

// IniWriter.h
// Longwinter - Mapper (pure, D148)
//
// Writes one key of Longwinter.ini by editing the text, so the player's file
// keeps every comment, blank line and key in the order it had. Only the
// value of one line changes; nothing is re-serialized. The reader is
// Mapper/Ini: whatever is written here is what Ini::Parse reads next.
//
// Where the value goes, in order:
//   1. every active "key = value" of that section (the reader keeps the last
//      one, so all are rewritten) - only the value text changes, the spacing
//      and any trailing comment stay;
//   2. else the documented commented line of that section (";key = 5", the
//      form the shipped template uses) is uncommented in place - a prose
//      comment that merely starts with the key name is never taken;
//   3. else a new "key = value" right after the section's last key line (or
//      its header) - a comment block after it may belong to the next section;
//   4. else a new [Section] at the end of the file.
// Line endings are kept per line; a new line uses the file's ending (CRLF
// when the file has any, the Windows default).

#include <string>
#include <string_view>
#include <optional>

namespace Longwinter::Mapper
{
    enum class IniWrite
    {
        Replaced,        // an active line had its value changed (or already had it)
        Uncommented,     // the documented ";key = ..." line became active
        Inserted,        // the key was added at the end of its section
        AppendedSection, // the section did not exist; added at the end
        Rejected,        // a name or value the reader could not read back; text untouched
    };

    // A section or key the reader can hold: not empty, no [ ] = ; # or line break.
    bool IniNameIsWritable(std::string_view name);

    // A value the reader reads back unchanged: not empty after trimming, no
    // ; # (they open a comment) and no line break.
    bool IniValueIsWritable(std::string_view value);

    // Sets section.key = value in `text`. The value is trimmed first.
    IniWrite SetIniValue(std::string& text, std::string_view section, std::string_view key, std::string_view value);
    // Removes all active occurrences. An inline comment becomes a standalone comment.
    bool RemoveIniValue(std::string& text, std::string_view section, std::string_view key);

    // Returns the whole INI after restoring the catalog defaults. Empty defaults
    // remove overrides. Missing entries and equivalent values stay untouched.
    std::optional<std::string> WithSettingDefaults(std::string_view text);

    // How the settings bridge spells each type: the shortest text that reads
    // back as the same float, "1"/"0" for a switch.
    std::string FormatIniFloat(float value);
    std::string FormatIniInt(int value);
    std::string FormatIniBool(bool value);
}
