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