#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace id4 {

std::string asciiLower(std::string s);
std::string trimWhitespace(const std::string& s);

struct LVal {
    enum class Kind : uint8_t {
        Void = 0,
        Int,
        Float,
        String,
        Symbol,
        ArgList
    };

    Kind kind = Kind::Void;
    int32_t i = 0;
    double f = 0.0;
    std::string s;
    std::vector<LVal> argList;

    static LVal makeVoid() { return LVal{}; }
    static LVal makeInt(int32_t v) { LVal r; r.kind = Kind::Int; r.i = v; return r; }
    static LVal makeBool(bool v) { return makeInt(v ? 1 : 0); }
    static LVal makeFloat(double v) { LVal r; r.kind = Kind::Float; r.f = v; return r; }
    static LVal makeString(std::string v) { LVal r; r.kind = Kind::String; r.s = std::move(v); return r; }
    static LVal makeSymbol(std::string v) { LVal r; r.kind = Kind::Symbol; r.s = std::move(v); return r; }

    bool isVoid() const { return kind == Kind::Void; }
    bool isNumber() const { return kind == Kind::Int || kind == Kind::Float; }
    int32_t toInt() const;
    double toFloat() const;
    bool toBool() const;
    std::string toString() const;
};

// Director 4 Lingo operators
LVal lingoAdd(const LVal& a, const LVal& b);
LVal lingoSub(const LVal& a, const LVal& b);
LVal lingoMul(const LVal& a, const LVal& b);
LVal lingoDiv(const LVal& a, const LVal& b);
LVal lingoMod(const LVal& a, const LVal& b);
LVal lingoNeg(const LVal& a);
LVal lingoJoinStr(const LVal& a, const LVal& b);
LVal lingoJoinPadStr(const LVal& a, const LVal& b);
bool lingoEquals(const LVal& a, const LVal& b);
int lingoCompare(const LVal& a, const LVal& b);
bool lingoContainsStr(const LVal& haystack, const LVal& needle);
bool lingoStartsStr(const LVal& haystack, const LVal& prefix);

// Director 4 chunk expression helpers (1-based inclusive indices, 0 = unused)
struct ChunkRange {
    int firstChar = 0, lastChar = 0;
    int firstWord = 0, lastWord = 0;
    int firstItem = 0, lastItem = 0;
    int firstLine = 0, lastLine = 0;
};

std::string lingoGetChunk(const std::string& src, const ChunkRange& r, char itemDelim = ',');
std::string lingoPutChunk(const std::string& src, const ChunkRange& r, const std::string& rep,
                          int putType /*1=into, 2=after, 3=before*/, char itemDelim = ',');
std::string lingoDeleteChunk(const std::string& src, const ChunkRange& r, char itemDelim = ',');

// Deterministic Director RNG
class DirectorRng {
public:
    explicit DirectorRng(uint32_t seed = 0x1D401996u) : state_(seed) {}
    void setSeed(uint32_t s) { state_ = s ? s : 1u; }
    uint32_t getSeed() const { return state_; }
    // Lingo random(n) returns an integer in [1, n] (or 0 if n <= 0)
    int32_t randomInt(int32_t n);

private:
    uint32_t state_ = 0x1D401996u;
};

} // namespace id4
