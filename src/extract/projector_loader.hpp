#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "../launcher/disk_catalog.hpp"

namespace id4 {

inline uint16_t beU16(const uint8_t* d, size_t o) {
    return static_cast<uint16_t>((uint16_t(d[o]) << 8) | d[o + 1]);
}
inline int16_t beI16(const uint8_t* d, size_t o) {
    return static_cast<int16_t>(beU16(d, o));
}
inline uint32_t beU32(const uint8_t* d, size_t o) {
    return (uint32_t(d[o]) << 24) | (uint32_t(d[o + 1]) << 16) |
           (uint32_t(d[o + 2]) << 8) | uint32_t(d[o + 3]);
}
inline int32_t beI32(const uint8_t* d, size_t o) {
    return static_cast<int32_t>(beU32(d, o));
}
inline uint16_t leU16(const uint8_t* d, size_t o) {
    return static_cast<uint16_t>(d[o] | (uint16_t(d[o + 1]) << 8));
}
inline uint32_t leU32(const uint8_t* d, size_t o) {
    return uint32_t(d[o]) | (uint32_t(d[o + 1]) << 8) |
           (uint32_t(d[o + 2]) << 16) | (uint32_t(d[o + 3]) << 24);
}

enum class CastType : uint8_t {
    Null = 0,
    Bitmap = 1,
    FilmLoop = 2,
    Text = 3,
    Palette = 4,
    Picture = 5,
    Sound = 6,
    Button = 7,
    Shape = 8,
    Movie = 9,
    DigitalVideo = 10,
    Script = 11
};

struct BitmapData {
    int width = 0;
    int height = 0;
    int rowBytes = 0;
    int bitDepth = 8;      // 1 or 8
    int regX = 0;          // relative to top-left of bitmap (regPointX - initialLeft)
    int regY = 0;          // relative to top-left of bitmap (regPointY - initialTop)
    int initialLeft = 0;
    int initialTop = 0;
    int paletteId = 0;     // 0 or -1 -> System Mac
    std::vector<uint8_t> pixels;     // width * height palette indices (for 1-bit: 0=bg, 1=fg)
    std::vector<uint32_t> hdPixels;  // optional 2x RGB, never used for matte or hit tests
    std::vector<uint8_t> matteMask;  // width * height: 1=opaque, 0=exterior white matte transparent
};

struct SoundData {
    int sampleRate = 11025;
    int channels = 1;
    bool looping = false;
    std::vector<int16_t> samples; // normalized mono 16-bit signed PCM
    std::vector<int16_t> hdSamples; // optional 48 kHz mono
};

struct ShapeData {
    uint16_t shapeType = 1; // 1=rect, 2=roundRect, 3=oval, 4=line
    int16_t top = 0, left = 0, bottom = 0, right = 0;
    uint16_t pattern = 1;
    uint8_t foreColor = 255;
    uint8_t backColor = 0;
    bool fill = true;
    uint8_t lineSize = 1;
    uint8_t lineDirection = 0;
};

struct TextData {
    std::string text;
    int16_t width = 0;
    int16_t height = 0;
    uint16_t fontSize = 12;
    uint8_t foreColor = 255;
    uint8_t backColor = 0;
    uint8_t align = 0; // 0=left, 1=center, 2=right
    bool boxBorder = false;
};

struct ScoreSprite {
    uint8_t spriteType = 0; // 0=empty, 1=bitmap, 7=shape, 16=cast
    uint8_t foreColor = 255;
    uint8_t backColor = 0;
    uint8_t lineSize = 0;
    bool moveable = false;
    bool editable = false;
    uint8_t ink = 0;        // 0..63
    bool trails = false;
    bool stretch = false;
    uint16_t castId = 0;
    int16_t locV = 0;
    int16_t locH = 0;
    int16_t height = 0;
    int16_t width = 0;
    uint16_t scriptId = 0;  // cast slot of score sprite script (type 11)
    uint8_t blend = 0;      // 0=opaque, 255=transparent
};

struct ScoreFrame {
    uint8_t tempo = 0;      // 1..120 = FPS, 128 = wait for a fresh press
    uint8_t transType = 0;
    uint16_t transDurationMs = 0;
    uint8_t transChunkSize = 0;
    uint16_t sound1 = 0;
    uint8_t soundType1 = 0;
    uint16_t sound2 = 0;
    uint8_t soundType2 = 0;
    uint16_t frameScriptCastId = 0;
    int16_t paletteId = 0;
    ScoreSprite channels[48]; // channels 0..47 -> Lingo sprite 1..48
};

struct FilmLoopData {
    int16_t top = 0, left = 0, bottom = 0, right = 0;
    bool looping = true;
    bool soundEnabled = false;
    std::vector<ScoreFrame> frames;
};

struct CastMember {
    int slot = 0;                // 1-based Director cast number
    uint32_t chunkId = 0;
    CastType type = CastType::Null;
    std::string name;
    int scriptId = 0;            // 1-based Lctx script index (for both Script cast members & attached cast scripts!)
    uint16_t scriptSubtype = 0;  // for CastType::Script: 1=score, 3=movie, 7=parent

    BitmapData bitmap;
    SoundData sound;
    ShapeData shape;
    TextData text;
    FilmLoopData filmLoop;
};

struct LingoLiteral {
    enum class Kind : uint8_t { Void = 0, String, Int, Float };
    Kind kind = Kind::Void;
    std::string s;
    int32_t i = 0;
    double f = 0.0;
};

struct LingoHandler {
    std::string name;
    std::string lowerName;
    int nameId = -1;
    std::vector<std::string> argNames;
    std::vector<std::string> localNames;
    std::vector<uint8_t> bytecode;
};

struct LingoScript {
    int scriptId = 0;            // 1-based index in Lctx
    int castSlot = 0;            // 1-based cast slot owning this script (if known)
    uint16_t scriptSubtype = 0;  // 1=score, 3=movie, 0=cast-attached
    std::string name;
    std::vector<std::string> names; // Lnam symbol table
    std::vector<LingoLiteral> literals;
    std::vector<LingoHandler> handlers;

    int findHandler(const std::string& lowerName) const;
};

struct MovieData {
    std::string sourcePath;
    std::string diskSlug;        // "supreme", "science", ..., or filename stem
    std::string diskTitle;
    int diskNumber = 0;          // 1..11 (0 if custom)
    std::string sha1Hex;
    std::string md5Tail5k;

    bool hdTextures = false;
    int stageWidth = 640;
    int stageHeight = 480;
    int defaultTempo = 12;
    uint8_t stageColor = 255;
    int16_t defaultPalette = -1;
    uint16_t directorVersion = 0x045d;

    std::map<int, CastMember> cast; // 1-based castSlot -> CastMember
    std::unordered_map<std::string, int> castByLowerName;
    std::map<int, LingoScript> scripts; // 1-based scriptId -> LingoScript
    std::vector<int> movieScriptIds;    // scriptIds with subtype == 3

    std::vector<ScoreFrame> scoreFrames; // 0-based index -> Director frame (idx + 1)
    std::vector<std::pair<int, std::string>> labels; // (1-based frame, label)

    const CastMember* findCast(int slot) const;
    const CastMember* findCastByName(const std::string& name) const;
    const LingoScript* findScriptById(int scriptId) const;
    const LingoScript* findScriptByCastSlot(int castSlot) const;
};

bool loadDirector4Projector(const std::string& filePath, MovieData& out, std::string& error);
bool loadDirector4ProjectorBytes(const std::vector<uint8_t>& data, const std::string& pathHint,
                                 MovieData& out, std::string& error);

// Built-in Director 4 256-color palettes (0x00RRGGBB)
const std::vector<uint32_t>& getDirector4Palette(int paletteId);

} // namespace id4
