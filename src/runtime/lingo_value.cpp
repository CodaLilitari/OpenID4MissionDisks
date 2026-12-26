#include "lingo_value.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace id4 {

std::string asciiLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trimWhitespace(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

int32_t LVal::toInt() const {
    switch (kind) {
        case Kind::Int: return i;
        case Kind::Float: return static_cast<int32_t>(std::llround(f));
        case Kind::String: {
            char* end = nullptr;
            long v = std::strtol(s.c_str(), &end, 10);
            return (end && end != s.c_str()) ? static_cast<int32_t>(v) : 0;
        }
        default: return 0;
    }
}

double LVal::toFloat() const {
    switch (kind) {
        case Kind::Int: return static_cast<double>(i);
        case Kind::Float: return f;
        case Kind::String: {
            char* end = nullptr;
            double v = std::strtod(s.c_str(), &end);
            return (end && end != s.c_str()) ? v : 0.0;
        }
        default: return 0.0;
    }
}

bool LVal::toBool() const {
    switch (kind) {
        case Kind::Void: return false;
        case Kind::Int: return i != 0;
        case Kind::Float: return f != 0.0;
        case Kind::String: return !s.empty() && toInt() != 0;
        case Kind::Symbol: return !s.empty();
        default: return false;
    }
}

std::string LVal::toString() const {
    switch (kind) {
        case Kind::Void: return "";
        case Kind::Int: return std::to_string(i);
        case Kind::Float: {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.4f", f);
            return buf;
        }
        case Kind::String: return s;
        case Kind::Symbol: return s;
        default: return "";
    }
}

LVal lingoAdd(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::Float || b.kind == LVal::Kind::Float) {
        return LVal::makeFloat(a.toFloat() + b.toFloat());
    }
    return LVal::makeInt(a.toInt() + b.toInt());
}

LVal lingoSub(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::Float || b.kind == LVal::Kind::Float) {
        return LVal::makeFloat(a.toFloat() - b.toFloat());
    }
    return LVal::makeInt(a.toInt() - b.toInt());
}

LVal lingoMul(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::Float || b.kind == LVal::Kind::Float) {
        return LVal::makeFloat(a.toFloat() * b.toFloat());
    }
    return LVal::makeInt(a.toInt() * b.toInt());
}

LVal lingoDiv(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::Float || b.kind == LVal::Kind::Float) {
        double denom = b.toFloat();
        return LVal::makeFloat(denom == 0.0 ? 0.0 : a.toFloat() / denom);
    }
    int32_t denom = b.toInt();
    return LVal::makeInt(denom == 0 ? 0 : a.toInt() / denom);
}

LVal lingoMod(const LVal& a, const LVal& b) {
    int32_t denom = b.toInt();
    return LVal::makeInt(denom == 0 ? 0 : a.toInt() % denom);
}

LVal lingoNeg(const LVal& a) {
    if (a.kind == LVal::Kind::Float) return LVal::makeFloat(-a.f);
    return LVal::makeInt(-a.toInt());
}

LVal lingoJoinStr(const LVal& a, const LVal& b) {
    return LVal::makeString(a.toString() + b.toString());
}

LVal lingoJoinPadStr(const LVal& a, const LVal& b) {
    return LVal::makeString(a.toString() + " " + b.toString());
}

bool lingoEquals(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::String && b.kind == LVal::Kind::String) {
        return asciiLower(a.s) == asciiLower(b.s);
    }
    if (a.kind == LVal::Kind::Symbol || b.kind == LVal::Kind::Symbol) {
        return asciiLower(a.toString()) == asciiLower(b.toString());
    }
    if (a.kind == LVal::Kind::String || b.kind == LVal::Kind::String) {
        // Director compares string-to-string case-insensitively when one side is a string
        // unless one side is Void and the other is ""
        if (a.isVoid() || b.isVoid()) return a.toString().empty() && b.toString().empty();
        return asciiLower(a.toString()) == asciiLower(b.toString());
    }
    if (a.kind == LVal::Kind::Float || b.kind == LVal::Kind::Float) {
        return a.toFloat() == b.toFloat();
    }
    return a.toInt() == b.toInt();
}

int lingoCompare(const LVal& a, const LVal& b) {
    if (a.kind == LVal::Kind::String && b.kind == LVal::Kind::String) {
        std::string la = asciiLower(a.s);
        std::string lb = asciiLower(b.s);
        return (la < lb) ? -1 : (la > lb ? 1 : 0);
    }
    double da = a.toFloat();
    double db = b.toFloat();
    return (da < db) ? -1 : (da > db ? 1 : 0);
}

bool lingoContainsStr(const LVal& haystack, const LVal& needle) {
    std::string h = asciiLower(haystack.toString());
    std::string n = asciiLower(needle.toString());
    return h.find(n) != std::string::npos;
}

bool lingoStartsStr(const LVal& haystack, const LVal& prefix) {
    std::string h = asciiLower(haystack.toString());
    std::string p = asciiLower(prefix.toString());
    return h.size() >= p.size() && h.compare(0, p.size(), p) == 0;
}

namespace {

struct Span {
    size_t start = 0;
    size_t end = 0;
};

// Narrow a [start, end) span by delimited units (lines or items)
Span narrowDelimited(const std::string& s, Span cur, int first, int last, char delim, bool crlfAware) {
    if (first <= 0) return cur;
    if (last <= 0) last = first;
    if (last < first) return {cur.end, cur.end};

    std::vector<Span> parts;
    size_t p = cur.start;
    size_t unitStart = p;
    while (p < cur.end) {
        if (crlfAware && (s[p] == '\r' || s[p] == '\n')) {
            parts.push_back({unitStart, p});
            if (s[p] == '\r' && p + 1 < cur.end && s[p + 1] == '\n') ++p;
            ++p;
            unitStart = p;
        } else if (!crlfAware && s[p] == delim) {
            parts.push_back({unitStart, p});
            ++p;
            unitStart = p;
        } else {
            ++p;
        }
    }
    parts.push_back({unitStart, cur.end});

    size_t fIdx = static_cast<size_t>(first - 1);
    size_t lIdx = static_cast<size_t>(last - 1);
    if (fIdx >= parts.size()) return {cur.end, cur.end};
    if (lIdx >= parts.size()) lIdx = parts.size() - 1;
    return {parts[fIdx].start, parts[lIdx].end};
}

Span narrowWords(const std::string& s, Span cur, int first, int last) {
    if (first <= 0) return cur;
    if (last <= 0) last = first;
    if (last < first) return {cur.end, cur.end};

    std::vector<Span> words;
    size_t p = cur.start;
    while (p < cur.end) {
        while (p < cur.end && std::isspace(static_cast<unsigned char>(s[p]))) ++p;
        if (p >= cur.end) break;
        size_t ws = p;
        while (p < cur.end && !std::isspace(static_cast<unsigned char>(s[p]))) ++p;
        words.push_back({ws, p});
    }
    size_t fIdx = static_cast<size_t>(first - 1);
    size_t lIdx = static_cast<size_t>(last - 1);
    if (fIdx >= words.size()) return {cur.end, cur.end};
    if (lIdx >= words.size()) lIdx = words.size() - 1;
    return {words[fIdx].start, words[lIdx].end};
}

Span narrowChars(Span cur, int first, int last) {
    if (first <= 0) return cur;
    if (last <= 0) last = first;
    if (last < first) return {cur.end, cur.end};
    size_t len = cur.end - cur.start;
    size_t fIdx = static_cast<size_t>(first - 1);
    if (fIdx >= len) return {cur.end, cur.end};
    size_t lIdx = std::min(len, static_cast<size_t>(last));
    return {cur.start + fIdx, cur.start + lIdx};
}

Span resolveChunk(const std::string& src, const ChunkRange& r, char itemDelim) {
    Span sp{0, src.size()};
    if (r.firstLine > 0) sp = narrowDelimited(src, sp, r.firstLine, r.lastLine, '\r', true);
    if (r.firstItem > 0) sp = narrowDelimited(src, sp, r.firstItem, r.lastItem, itemDelim, false);
    if (r.firstWord > 0) sp = narrowWords(src, sp, r.firstWord, r.lastWord);
    if (r.firstChar > 0) sp = narrowChars(sp, r.firstChar, r.lastChar);
    return sp;
}

} // namespace

std::string lingoGetChunk(const std::string& src, const ChunkRange& r, char itemDelim) {
    Span sp = resolveChunk(src, r, itemDelim);
    if (sp.start >= sp.end || sp.start > src.size()) return "";
    return src.substr(sp.start, sp.end - sp.start);
}

std::string lingoPutChunk(const std::string& src, const ChunkRange& r, const std::string& rep,
                          int putType, char itemDelim) {
    bool anyChunk = (r.firstLine > 0 || r.firstItem > 0 || r.firstWord > 0 || r.firstChar > 0);
    if (!anyChunk) {
        if (putType == 1) return rep;
        if (putType == 2) return src + rep;
        if (putType == 3) return rep + src;
        return rep;
    }
    Span sp = resolveChunk(src, r, itemDelim);
    std::string out = src;
    if (putType == 1) {
        out.replace(sp.start, sp.end - sp.start, rep);
    } else if (putType == 2) {
        out.insert(sp.end, rep);
    } else if (putType == 3) {
        out.insert(sp.start, rep);
    }
    return out;
}

std::string lingoDeleteChunk(const std::string& src, const ChunkRange& r, char itemDelim) {
    return lingoPutChunk(src, r, "", 1, itemDelim);
}

int32_t DirectorRng::randomInt(int32_t n) {
    if (n <= 0) return 0;
    // xorshift32
    uint32_t x = state_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state_ = x ? x : 0x1D401996u;
    return static_cast<int32_t>((state_ % static_cast<uint32_t>(n)) + 1u);
}

} // namespace id4
