#include "LibrarySearchQuery.h"

#include <cmath>
#include <vector>

namespace
{
    juce::StringArray splitWords (const juce::String& s)
    {
        juce::StringArray out;
        juce::String cur;
        bool inQuotes = false;
        for (int i = 0; i < s.length(); ++i)
        {
            const juce::juce_wchar ch = s[i];
            if (ch == '"')
            {
                inQuotes = ! inQuotes;
                cur << ch;
            }
            else if (! inQuotes && juce::CharacterFunctions::isWhitespace (ch))
            {
                if (cur.isNotEmpty()) { out.add (cur); cur.clear(); }
            }
            else
            {
                cur << ch;
            }
        }
        if (cur.isNotEmpty()) out.add (cur);
        return out;
    }

    juce::String stripQuotes (juce::String v)
    {
        v = v.trim();
        if (v.startsWithChar ('"') && v.endsWithChar ('"') && v.length() >= 2)
            v = v.substring (1, v.length() - 1);
        return v;
    }

    bool containsCI (const juce::String& hay, const juce::String& needle)
    {
        return needle.isEmpty() || hay.containsIgnoreCase (needle);
    }

    bool equalsCI (const juce::String& a, const juce::String& b)
    {
        return a.trim().equalsIgnoreCase (b.trim());
    }

    // --- numeros ---
    bool parseDouble (juce::String s, double& out)
    {
        s = s.trim().replaceCharacter (',', '.');
        if (s.isEmpty()) return false;
        int dots = 0, digits = 0;
        for (int i = 0; i < s.length(); ++i)
        {
            const auto ch = s[i];
            if (juce::CharacterFunctions::isDigit (ch)) { ++digits; continue; }
            if (ch == '.') { if (++dots > 1) return false; continue; }
            if ((ch == '-' || ch == '+') && i == 0) continue;
            return false;
        }
        if (digits == 0) return false;
        out = s.getDoubleValue();
        return true;
    }

    bool parseDuration (const juce::String& s, double& out)
    {
        const int colon = s.indexOfChar (':');
        if (colon > 0)
        {
            const double m = s.substring (0, colon).getDoubleValue();
            const double sec = s.substring (colon + 1).getDoubleValue();
            out = m * 60.0 + sec;
            return true;
        }
        return parseDouble (s, out);
    }

    // Devuelve el resultado de un termino numerico (true si cumple).
    bool numericMatch (double value, juce::String arg, bool fuzzy)
    {
        arg = arg.trim();
        if (arg.isEmpty()) return false;

        if (fuzzy)
        {
            double v = 0.0;
            if (! parseDouble (arg, v)) return false;
            const double tol = v * 0.02;
            return std::abs (value - v) <= tol || std::abs (value - v * 2.0) <= tol * 2.0
                || std::abs (value - v * 0.5) <= tol * 2.0;
        }

        // Comparadores explicitos
        for (const auto& op : { juce::String (">="), juce::String ("<="), juce::String (">"), juce::String ("<"), juce::String ("=") })
        {
            if (arg.startsWith (op))
            {
                double v = 0.0;
                if (! parseDouble (arg.substring (op.length()), v)) return false;
                if (op == ">=") return value >= v;
                if (op == "<=") return value <= v;
                if (op == ">")  return value > v;
                if (op == "<")  return value < v;
                return std::abs (value - v) <= 0.5;
            }
        }

        // 120+ (>=) y 130- (<=)
        if (arg.endsWithChar ('+'))
        {
            double v = 0.0;
            if (! parseDouble (arg.dropLastCharacters (1), v)) return false;
            return value >= v;
        }
        if (arg.endsWithChar ('-'))
        {
            double v = 0.0;
            if (! parseDouble (arg.dropLastCharacters (1), v)) return false;
            return value <= v;
        }

        // Rango a-b
        const int dash = arg.indexOfChar ('-');
        if (dash > 0)
        {
            double lo = 0.0, hi = 0.0;
            if (parseDouble (arg.substring (0, dash), lo) && parseDouble (arg.substring (dash + 1), hi))
                return value >= lo && value <= hi;
        }

        // Valor simple: tolerancia +/-0.5 (como el BPM mostrado en la biblioteca)
        double v = 0.0;
        if (! parseDouble (arg, v)) return false;
        return std::abs (value - v) <= 0.5;
    }

    // --- tonalidad: notacion musical ("Am", "F#m", "C") o Camelot ("8A") ---
    juce::String keyToCamelot (juce::String s)
    {
        s = s.trim();
        if (s.isEmpty()) return {};
        // "8A / Am": usar la parte que ya sea Camelot
        const int slash = s.indexOfChar ('/');
        juce::String a = (slash > 0 ? s.substring (0, slash) : s).trim().toUpperCase();
        juce::String b = slash > 0 ? s.substring (slash + 1).trim() : juce::String();
        auto isCamelot = [] (const juce::String& v)
        {
            if (v.length() < 2) return false;
            const auto letter = v[v.length() - 1];
            if (letter != 'A' && letter != 'B') return false;
            for (int i = 0; i < v.length() - 1; ++i)
                if (! juce::CharacterFunctions::isDigit (v[i])) return false;
            return v.getIntValue() >= 1 && v.getIntValue() <= 12;
        };
        if (isCamelot (a)) return a;
        if (isCamelot (b.toUpperCase())) return b.toUpperCase();
        // nota: Am / F#m / C / Bb ...
        juce::String s2 = b.isNotEmpty() ? b : s;
        const bool minor = s2.length() >= 2 && (s2.endsWithChar ('m') || s2.endsWithChar ('M'));
        juce::String note = minor ? s2.dropLastCharacters (1) : s2;
        note = note.trim().toUpperCase();
        if (note == "DB") note = "C#";
        else if (note == "EB") note = "D#";
        else if (note == "GB") note = "F#";
        else if (note == "AB") note = "G#";
        else if (note == "BB") note = "A#";
        if (minor)
        {
            if (note == "G#") return "1A"; if (note == "D#") return "2A";
            if (note == "A#") return "3A"; if (note == "F") return "4A";
            if (note == "C") return "5A";  if (note == "G") return "6A";
            if (note == "D") return "7A";  if (note == "A") return "8A";
            if (note == "E") return "9A";  if (note == "B") return "10A";
            if (note == "F#") return "11A"; if (note == "C#") return "12A";
        }
        else
        {
            if (note == "B") return "1B";  if (note == "F#") return "2B";
            if (note == "C#") return "3B"; if (note == "G#") return "4B";
            if (note == "D#") return "5B"; if (note == "A#") return "6B";
            if (note == "F") return "7B";  if (note == "C") return "8B";
            if (note == "G") return "9B";  if (note == "D") return "10B";
            if (note == "A") return "11B"; if (note == "E") return "12B";
        }
        return {};
    }

    bool keysCompatible (const juce::String& a, const juce::String& b)
    {
        const auto ca = keyToCamelot (a);
        const auto cb = keyToCamelot (b);
        if (ca.isEmpty() || cb.isEmpty()) return false;
        if (ca.equalsIgnoreCase (cb)) return true;
        const int na = ca.dropLastCharacters (1).getIntValue();
        const int nb = cb.dropLastCharacters (1).getIntValue();
        const bool sameLetter = ca[ca.length() - 1] == cb[cb.length() - 1];
        if (! sameLetter) return na == nb; // relativa mayor/menor
        int diff = std::abs (na - nb);
        diff = juce::jmin (diff, 12 - diff);
        return diff == 1; // vecinas en la rueda
    }
    struct Term { juce::String field; juce::String value; bool negate = false; };

    bool matchText (const LibrarySearch::TrackFields& f, const juce::String& field, juce::String value)
    {
        value = stripQuotes (value);
        const bool exact = value.startsWithChar ('=');
        if (exact) value = value.substring (1);
        value = stripQuotes (value);

        if (field == "title" || field == "t")
            return exact ? equalsCI (f.title, value) : containsCI (f.title, value);
        if (field == "artist" || field == "a")
            return exact ? equalsCI (f.artist, value) : containsCI (f.artist, value);
        if (field == "album" || field == "al")
            return exact ? equalsCI (f.album, value) : containsCI (f.album, value);
        if (field == "key" || field == "k")
            return exact ? equalsCI (f.key, value) : containsCI (f.key, value);
        if (field == "genre" || field == "g")
            return exact ? equalsCI (f.genre, value) : containsCI (f.genre, value);
        if (field == "folder" || field == "dir")
            return exact ? equalsCI (f.folder, value) : containsCI (f.folder, value);
        if (field == "path" || field == "location")
            return exact ? equalsCI (f.filePath, value) : containsCI (f.filePath, value);
        return false;
    }

    bool matchTerm (const LibrarySearch::TrackFields& f, const juce::String& raw)
    {
        juce::String token = raw.trim();
        if (token.isEmpty()) return true;

        bool negate = token.startsWithChar ('-');
        if (negate) token = token.substring (1);
        if (token.isEmpty()) return true;

        bool fuzzy = false;
        if (token.startsWithChar ('~'))
        {
            fuzzy = true;
            token = token.substring (1);
        }

        const int colon = token.indexOfChar (':');
        if (colon > 0)
        {
            const juce::String field = token.substring (0, colon).trim().toLowerCase();
            juce::String value = token.substring (colon + 1);
            bool r = false;
            if (field == "bpm" || field == "b")
                r = numericMatch (f.bpm, value, fuzzy);
            else if (field == "duration" || field == "du")
            {
                double v = 0.0;
                juce::String arg = stripQuotes (value).trim();
                if (arg.indexOfChar (':') > 0 && parseDuration (arg, v))
                    r = numericMatch (f.duration, juce::String (v), false);
                else
                    r = numericMatch (f.duration, value, false);
            }
            else if (field == "rating" || field == "r")
            {
                double v = 0.0;
                if (parseDouble (stripQuotes (value), v))
                    r = (f.rating == (int) v);
            }
            else if (field == "year" || field == "y")
                r = numericMatch ((double) f.year, stripQuotes (value), fuzzy);
            else if (field == "genre" || field == "g")
                r = matchText (f, field, value);
            else if (field == "bitrate" || field == "br")
                r = numericMatch ((double) f.bitrateKbps, stripQuotes (value), fuzzy);
            else if (field == "key" || field == "k")
            {
                if (fuzzy) r = keysCompatible (f.key, stripQuotes (value));
                else r = matchText (f, field, value);
            }
            else if (field == "type" || field == "ext")
            {
                auto ext = f.filePath.fromLastOccurrenceOf (".", false, false).toLowerCase();
                auto want = stripQuotes (value).trim().toLowerCase();
                if (want.startsWithChar ('.')) want = want.substring (1);
                r = ext == want;
            }
            else if (field == "structure")
                r = containsCI (f.structure, stripQuotes (value));
            else
                r = matchText (f, field, value);

            return negate ? ! r : r;
        }

        // Termino libre: titulo, artista o album
        const juce::String plain = stripQuotes (token);
        const bool r = containsCI (f.title, plain) || containsCI (f.artist, plain) || containsCI (f.album, plain);
        return negate ? ! r : r;
    }
} // namespace

bool LibrarySearch::matches (const TrackFields& fields, const juce::String& query)
{
    const juce::String trimmed = query.trim();
    if (trimmed.isEmpty()) return true;

    // Grupos OR separados por "|" o tambien por la palabra OR entre espacios
    auto words = splitWords (trimmed);

    std::vector<juce::StringArray> groups;
    juce::StringArray cur;
    for (const auto& w : words)
    {
        if (w == "|" || w.equalsIgnoreCase ("OR"))
        {
            if (cur.size() > 0) { groups.push_back (cur); cur.clear(); }
            continue;
        }
        cur.add (w);
    }
    if (cur.size() > 0) groups.push_back (cur);
    if (groups.empty()) return true;

    for (const auto& g : groups)
    {
        bool all = true;
        for (const auto& w : g)
        {
            if (! matchTerm (fields, w)) { all = false; break; }
        }
        if (all) return true;
    }
    return false;
}