#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../extract/projector_loader.hpp"
#include "audio_mixer.hpp"
#include "lingo_value.hpp"
#include "stage.hpp"

namespace id4 {

class DirectorEngine;

// Signature for Ahead-Of-Time statically recompiled Director 4.04 Lingo handlers
using StaticHandlerFn = LVal (*)(DirectorEngine& vm, const std::vector<LVal>& params);

// Implemented by generated C++ when compiled with -DID4_STATIC_RECOMP
void registerStaticRecompiledScripts(DirectorEngine& engine,
                                     const std::string& diskSlug,
                                     const std::string& sha1Hex);

class DirectorEngine {
public:
    explicit DirectorEngine(const MovieData* movie = nullptr, bool hdAudio = false);

    void reset(const MovieData* movie);
    void setHeadless(bool headless) { headless_ = headless; }
    void setPumpCallback(std::function<void(bool presentStage)> cb) { pumpCb_ = std::move(cb); }
    void setMouseWaitCallback(std::function<void()> cb) { mouseWaitCb_ = std::move(cb); }

    void registerStaticHandler(int scriptId, int handlerIdx, StaticHandlerFn fn);
    bool isUsingStaticRecomp() const { return !staticHandlers_.empty(); }
    size_t staticHandlerCount() const { return staticHandlers_.size(); }

    // Boot movie: runs startMovie handlers and enters frame 1
    void startMovie();

    // Advance one Director frame step (enterFrame -> render -> exitFrame -> score advance)
    void stepFrame(double dtMs);
    void stepMouseWait();

    // Input injection
    void onMouseMove(int x, int y);
    void onMouseDown(int x, int y, bool doubleClick = false);
    void onMouseUp(int x, int y);
    void cancelMouse();
    void advanceInputWait();
    void setOptionDown(bool down) { optionDown_ = down; }

    // Accessors
    const MovieData* movie() const { return movie_; }
    Stage& stage() { return stage_; }
    const Stage& stage() const { return stage_; }
    AudioMixer& audio() { return audio_; }
    const AudioMixer& audio() const { return audio_; }
    DirectorRng& rng() { return rng_; }

    int currentFrame() const { return currentFrame_; }
    int effectiveTempo() const;
    double framePeriodMs() const { return 1000.0 / double(std::max(1, effectiveTempo())); }
    bool quitRequested() const { return quitRequested_; }
    bool isPaused() const { return paused_; }
    bool waitingForInput() const { return waitingForInput_; }
    int totalFramesExecuted() const { return totalFramesExecuted_; }
    int totalHandlersExecuted() const { return totalHandlersExecuted_; }
    int totalStaticCalls() const { return totalStaticCalls_; }
    size_t distinctHandlers() const { return invoked_.size(); }
    int loopLimitHits() const { return loopLimitHits_; }
    int unknownOpcodes() const { return unknownOpcodes_; }
    int unresolvedCalls() const { return unresolvedCalls_; }
    int mouseX() const { return mouseX_; }
    int mouseY() const { return mouseY_; }
    bool mouseDown() const { return mouseDown_; }
    int clickOn() const { return clickOn_; }

    // Runtime Lingo operations (called by both statically recompiled C++ and bytecode fallback)
    LVal getGlobal(const std::string& lowerName) const;
    void setGlobal(const std::string& lowerName, const LVal& val);

    LVal callHandler(int scriptId, int handlerIdx, const std::vector<LVal>& params);
    LVal callExt(const std::string& name, const std::vector<LVal>& args, bool expectRet);

    LVal getTheEntity(int entityType, int entityField, const LVal& param);
    void setTheEntity(int entityType, int entityField, const LVal& param, const LVal& val);
    LVal getTopLevelProp(const std::string& lowerName);
    LVal getTheBuiltin(const std::string& lowerName);

    std::string getFieldText(const LVal& fieldId) const;
    void putFieldText(const LVal& fieldId, const std::string& text, int putType);
    void putFieldChunk(const LVal& fieldId, const ChunkRange& r, const std::string& text, int putType);

    bool spriteIntersects(int chA, int chB) const { return stage_.intersects(chA, chB); }
    bool spriteWithin(int chA, int chB) const { return stage_.within(chA, chB); }

    bool shouldBreakLoop();
    void updateStageNow();

private:
    LVal execBytecode(const LingoScript& sc, const LingoHandler& h, std::vector<LVal> params);
    int resolveCastSlot(const LVal& id) const;
    int resolveLabelFrame(const std::string& labelName) const;
    int resolveMarkerFrame(int offset) const;
    void goToFrame(int frameNum);
    void enterCurrentScoreFrame(bool jumped);
    void triggerScoreSounds(const ScoreFrame& sf, bool jumped);
    int mouseTarget() const;
    void dispatchEvent(const std::string& lowerEvent, int clickedChannel = 0);
    void runTimeoutScript();
    void pumpWaitTick(bool presentStage);
    void renderStage(bool repeatedUpdate = false);
    void pollMouseButton();

    const MovieData* movie_ = nullptr;
    Stage stage_;
    AudioMixer audio_;
    DirectorRng rng_;

    std::unordered_map<std::string, LVal> globals_;
    std::unordered_map<int, std::string> fieldTexts_;
    std::unordered_map<uint64_t, StaticHandlerFn> staticHandlers_;

    int currentFrame_ = 1;
    int renderedFrame_ = 0;
    bool frameJumped_ = false;
    bool paused_ = false;
    bool waitingForInput_ = false;
    bool consumeMouseUp_ = false;
    bool quitRequested_ = false;
    bool headless_ = false;

    int scoreTempo_ = 12;
    int puppetTempo_ = 0;
    int prevScoreSound1_ = 0;
    int prevScoreSound2_ = 0;

    // Clocks (ms)
    double clockMs_ = 0.0;
    double timerOriginMs_ = 0.0;
    double lastActivityMs_ = 0.0;
    double timeoutOriginMs_ = 0.0;
    int timeoutLengthTicks_ = 10800; // Director default 3 minutes (180*60 ticks)
    std::string timeoutScript_;
    int floatPrecision_ = 4;

    // Input state
    int mouseX_ = 320;
    int mouseY_ = 240;
    bool mouseDown_ = false;
    bool doubleClick_ = false;
    bool optionDown_ = false;
    int clickOn_ = 0;
    int draggedChannel_ = 0;
    int dragOffX_ = 0;
    int dragOffY_ = 0;

    // Repeat loop & event-passing state
    int loopIterCount_ = 0;
    bool passCalled_ = false;
    std::function<void(bool presentStage)> pumpCb_;
    std::function<void()> mouseWaitCb_;

    // Telemetry
    int totalFramesExecuted_ = 0;
    int totalHandlersExecuted_ = 0;
    int totalStaticCalls_ = 0;
    std::unordered_set<uint64_t> invoked_;
    int loopLimitHits_ = 0;
    int unknownOpcodes_ = 0;
    int unresolvedCalls_ = 0;
};

} // namespace id4
