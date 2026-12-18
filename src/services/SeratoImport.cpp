#include "SeratoImport.h"

#include <cstring>
#include <vector>

namespace
{
    unsigned syncsafe (const unsigned char* p)
    {
        return ((unsigned) p[0] << 21) | ((unsigned) p[1] << 14) | ((unsigned) p[2] << 7) | (unsigned) p[3];
    }

    unsigned be32 (const unsigned char* p)
    {
        return ((unsigned) p[0] << 24) | ((unsigned) p[1] << 16) | ((unsigned) p[2] << 8) | (unsigned) p[3];
    }

    // Avanza una cadena terminada en NUL segun la codificacion del texto ID3
    // (0/3 = 1 byte de fin; 1/2 = 2 bytes de fin) y devuelve su contenido.
    juce::String readId3Text (const unsigned char* d, int n, int& pos, int encoding)
    {
        const int start = pos;
        if (encoding == 1 || encoding == 2)
        {
            for (; pos + 1 < n; pos += 2)
            {
                if (d[pos] == 0 && d[pos + 1] == 0)
                {
                    const int len = pos - start;
                    pos += 2;
                    return juce::String (juce::String::createStringFromData (
                        (const char*) d + start, len));
                }
            }
            pos = n;
            return {};
        }
        for (; pos < n; ++pos)
        {
            if (d[pos] == 0)
            {
                const int len = pos - start;
                ++pos;
                return juce::String (juce::String::createStringFromData (
                    (const char*) d + start, len));
            }
        }
        pos = n;
        return {};
    }

    bool parseMarkers2 (const unsigned char* d, int n, SeratoImport::MarkerData& out)
    {
        if (n < 2 || d[0] != 0x01 || d[1] != 0x01)
            return false;

        juce::String b64;
        for (int i = 2; i < n; ++i)
        {
            const auto c = (char) d[i];
            if (c == '\n' || c == '\r' || c == ' ' || c == '\t') continue;
            b64 << c;
        }

        juce::MemoryOutputStream mos;
        if (! juce::Base64::convertFromBase64 (mos, b64))
            return false;
        const auto* data = (const unsigned char*) mos.getData();
        const int size = (int) mos.getDataSize();
        if (size < 2 || data[0] != 0x01 || data[1] != 0x01)
            return false;

        bool any = false;
        int off = 2;
        while (off < size)
        {
            int nul = off;
            while (nul < size && data[nul] != 0) ++nul;
            if (nul >= size) break;
            const int nameLen = nul - off;
            if (nameLen == 0) break; // fin de las entradas
            const juce::String name ((const char*) data + off, (size_t) nameLen);
            off = nul + 1;
            if (off + 4 > size) break;
            const unsigned entrySize = be32 (data + off);
            off += 4;
            if ((int) entrySize > size - off) break;
            const unsigned char* e = data + off;
            const int en = (int) entrySize;

            if (name == "CUE" && en >= 13 && e[0] == 0 && e[6] == 0 && e[10] == 0 && e[11] == 0)
            {
                const int index = (int) e[1];
                const unsigned posMs = be32 (e + 2);
                int labelLen = 0;
                while (12 + labelLen < en && e[12 + labelLen] != 0) ++labelLen;
                if (index >= 0 && index < 8)
                {
                    out.cueSeconds[(size_t) index] = (double) posMs / 1000.0;
                    out.cueLabels[(size_t) index] = juce::String::createStringFromData (
                        (const char*) e + 12, labelLen);
                    out.cueColors[(size_t) index] = ((int) e[7] << 16) | ((int) e[8] << 8) | (int) e[9];
                    any = true;
                }
            }
            else if (name == "LOOP" && en >= 21 && e[0] == 0
                     && be32 (e + 10) == 0xFFFFFFFFu && e[14] == 0 && e[18] == 0)
            {
                const int index = (int) e[1];
                const unsigned startMs = be32 (e + 2);
                const unsigned endMs = be32 (e + 6);
                int labelLen = 0;
                while (20 + labelLen < en && e[20 + labelLen] != 0) ++labelLen;
                if (endMs > startMs)
                {
                    SeratoImport::MarkerData::Loop lp;
                    lp.index = index;
                    lp.startSecs = (double) startMs / 1000.0;
                    lp.endSecs = (double) endMs / 1000.0;
                    lp.label = juce::String::createStringFromData ((const char*) e + 20, labelLen);
                    out.loops.push_back (lp);
                    any = true;
                }
            }
            off += en;
        }
        return any;
    }
    bool parseGeob (const unsigned char* d, int n, SeratoImport::MarkerData& out)
    {
        if (n < 4) return false;
        const int encoding = (int) d[0];
        int pos = 1;

        // MIME (siempre Latin-1, terminador de 1 byte)
        while (pos < n && d[pos] != 0) ++pos;
        if (pos >= n) return false;
        ++pos;

        // Filename y description con la codificacion del frame
        juce::String filename = readId3Text (d, n, pos, encoding);
        juce::ignoreUnused (filename);
        juce::String description = readId3Text (d, n, pos, encoding);
        juce::ignoreUnused (description);
        if (description != "Serato Markers2") return false;
        if (pos >= n) return false;
        return parseMarkers2 (d + pos, n - pos, out);
    }
} // namespace

bool SeratoImport::readMarkers (const juce::File& file, MarkerData& out)
{
    out = MarkerData {};
    if (! file.existsAsFile()) return false;
    std::unique_ptr<juce::FileInputStream> fis (file.createInputStream());
    if (fis == nullptr) return false;
    char hdr[10];
    if (fis->read (hdr, 10) != 10) return false;
    if (hdr[0] != 'I' || hdr[1] != 'D' || hdr[2] != '3') return false;
    const int ver = (unsigned char) hdr[3];
    if (ver < 3) return false;
    const bool v4 = ver >= 4;
    int total = (int) syncsafe ((const unsigned char*) hdr + 6);
    total = juce::jmin (total, 2 * 1024 * 1024);
    if (total <= 0) return false;
    std::vector<char> buf ((size_t) total);
    const int got = fis->read (buf.data(), total);
    if (got <= 0) return false;
    int pos = 0;
    if ((hdr[5] & 0x40) != 0)
    {
        if (got < 4) return false;
        const unsigned extSize = v4 ? syncsafe ((const unsigned char*) buf.data())
                                    : be32 ((const unsigned char*) buf.data());
        pos = v4 ? (int) extSize : (int) extSize + 4;
        if (pos < 0 || pos > got) return false;
    }

    const auto* data = (const unsigned char*) buf.data();
    while (pos + 10 <= got)
    {
        const char* id = buf.data() + pos;
        if (id[0] == 0) break;
        const unsigned size = v4 ? syncsafe (data + pos + 4) : be32 (data + pos + 4);
        const unsigned avail = (unsigned) (got - pos - 10);
        if (size == 0 || size > avail) break;
        if (std::memcmp (id, "GEOB", 4) == 0)
        {
            if (parseGeob (data + pos + 10, (int) size, out))
                return true;
        }
        pos += 10 + (int) size;
    }
    return false;
}

bool SeratoImport::readHotCues (const juce::File& file, std::array<double, 8>& cueSeconds)
{
    cueSeconds.fill (0.0);
    MarkerData md;
    if (! readMarkers (file, md))
        return false;
    cueSeconds = md.cueSeconds;
    for (double c : cueSeconds)
        if (c > 0.0) return true;
    return false;
}

namespace
{
    float readF32BE (const unsigned char* p)
    {
        const unsigned u = be32 (p);
        float fv = 0.0f;
        std::memcpy (&fv, &u, sizeof (fv));
        return fv;
    }

    bool parseBeatGridPayload (const unsigned char* d, int n, double& bpm, double& firstBeatSecs)
    {
        if (n < 6) return false;
        const unsigned version = ((unsigned) d[0] << 8) | d[1];
        if (version != 0x0100) return false;
        const unsigned numMarkers = be32 (d + 2);
        if (numMarkers == 0) return false;
        if ((double) 6 + (double) numMarkers * 8.0 > (double) n) return false;

        firstBeatSecs = (double) readF32BE (d + 6);
        if (! (firstBeatSecs >= 0.0)) return false;

        const unsigned char* term = d + 6 + (numMarkers - 1) * 8;
        const double termPos = (double) readF32BE (term);
        const double b = (double) readF32BE (term + 4);
        if (! (termPos >= 0.0) || ! (b > 0.0))
            return false;
        bpm = b;
        return true;
    }
}

bool SeratoImport::readBeatGrid (const juce::File& file, double& bpm, double& firstBeatSecs)
{
    bpm = 0.0;
    firstBeatSecs = 0.0;
    if (! file.existsAsFile()) return false;
    std::unique_ptr<juce::FileInputStream> fis (file.createInputStream());
    if (fis == nullptr) return false;
    char hdr[10];
    if (fis->read (hdr, 10) != 10) return false;
    if (hdr[0] != 'I' || hdr[1] != 'D' || hdr[2] != '3') return false;
    const int ver = (unsigned char) hdr[3];
    if (ver < 3) return false;
    const bool v4 = ver >= 4;
    int total = (int) syncsafe ((const unsigned char*) hdr + 6);
    total = juce::jmin (total, 2 * 1024 * 1024);
    if (total <= 0) return false;
    std::vector<char> buf ((size_t) total);
    const int got = fis->read (buf.data(), total);
    if (got <= 0) return false;
    int pos = 0;
    if ((hdr[5] & 0x40) != 0)
    {
        if (got < 4) return false;
        const unsigned extSize = v4 ? syncsafe ((const unsigned char*) buf.data())
                                    : be32 ((const unsigned char*) buf.data());
        pos = v4 ? (int) extSize : (int) extSize + 4;
        if (pos < 0 || pos > got) return false;
    }
    const auto* data = (const unsigned char*) buf.data();
    while (pos + 10 <= got)
    {
        const char* id = buf.data() + pos;
        if (id[0] == 0) break;
        const unsigned size = v4 ? syncsafe (data + pos + 4) : be32 (data + pos + 4);
        const unsigned avail = (unsigned) (got - pos - 10);
        if (size == 0 || size > avail) break;
        if (std::memcmp (id, "GEOB", 4) == 0)
        {
            const unsigned char* d = data + pos + 10;
            const int n = (int) size;
            if (n >= 4)
            {
                const int encoding = (int) d[0];
                int p2 = 1;
                while (p2 < n && d[p2] != 0) ++p2;
                if (p2 < n)
                {
                    ++p2;
                    juce::String fn = readId3Text (d, n, p2, encoding);
                    juce::String description = readId3Text (d, n, p2, encoding);
                    juce::ignoreUnused (fn);
                    if (description == "Serato BeatGrid" && p2 < n)
                    {
                        double b = 0.0, fb = 0.0;
                        if (parseBeatGridPayload (d + p2, n - p2, b, fb))
                        {
                            bpm = b;
                            firstBeatSecs = fb;
                            return true;
                        }
                    }
                }
            }
        }
        pos += 10 + (int) size;
    }
    return false;
}