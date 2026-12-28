#include "director_engine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>

namespace id4 {

#ifndef ID4_STATIC_RECOMP
void registerStaticRecompiledScripts(DirectorEngine& /*engine*/,
                                     const std::string& /*diskSlug*/,
                                     const std::string& /*sha1Hex*/) {
    // No statically-recompiled scripts linked in dynamic BYOA build.
}
#endif

DirectorEngine::DirectorEngine(const MovieData* movie, bool hdAudio) : audio_(hdAudio) {
    if (movie) reset(movie);
}

void DirectorEngine::reset(const MovieData* movie) {
    movie_ = movie;
    stage_.reset(movie);
    audio_.reset();
    rng_.setSeed(0x1D401996u);

    globals_.clear();
    fieldTexts_.clear();
    staticHandlers_.clear();

    currentFrame_ = 1;
    renderedFrame_ = 0;
    frameJumped_ = false;
    paused_ = false;
    waitingForInput_ = false;
    consumeMouseUp_ = false;
    quitRequested_ = false;
    scoreTempo_ = movie ? std::max(1, movie->defaultTempo) : 12;
    puppetTempo_ = 0;
    prevScoreSound1_ = 0;
    prevScoreSound2_ = 0;

    clockMs_ = 0.0;
    timerOriginMs_ = 0.0;
    lastActivityMs_ = 0.0;
    timeoutOriginMs_ = 0.0;
    timeoutLengthTicks_ = 10800;
    timeoutScript_.clear();
    floatPrecision_ = 4;

    mouseX_ = 320;
    mouseY_ = 240;
    mouseDown_ = false;
    doubleClick_ = false;
    optionDown_ = false;
    clickOn_ = 0;
    draggedChannel_ = 0;
    loopIterCount_ = 0;
    passCalled_ = false;

    totalFramesExecuted_ = 0;
    totalHandlersExecuted_ = 0;
    totalStaticCalls_ = 0;
    invoked_.clear();
    loopLimitHits_ = unknownOpcodes_ = unresolvedCalls_ = 0;

    if (movie_) {
        for (const auto& [slot, cm] : movie_->cast) {
            if (cm.type == CastType::Text) {
                fieldTexts_[slot] = cm.text.text;
            }
        }
        registerStaticRecompiledScripts(*this, movie_->diskSlug, movie_->sha1Hex);
    }
}

void DirectorEngine::registerStaticHandler(int scriptId, int handlerIdx, StaticHandlerFn fn) {
    uint64_t key = (uint64_t(uint32_t(scriptId)) << 32) | uint32_t(handlerIdx);
    staticHandlers_[key] = fn;
}

int DirectorEngine::effectiveTempo() const {
    if (puppetTempo_ > 0) return std::clamp(puppetTempo_, 1, 120);
    return std::clamp(scoreTempo_, 1, 120);
}

void DirectorEngine::startMovie() {
    if (!movie_ || movie_->scoreFrames.empty()) return;
    currentFrame_ = 1;
    enterCurrentScoreFrame(true);

    // Run startMovie on movie scripts
    for (int sid : movie_->movieScriptIds) {
        if (const LingoScript* sc = movie_->findScriptById(sid)) {
            int hi = sc->findHandler("startmovie");
            if (hi >= 0) callHandler(sid, hi, {});
        }
    }
    renderStage();
}

void DirectorEngine::enterCurrentScoreFrame(bool jumped) {
    if (!movie_ || movie_->scoreFrames.empty()) return;
    currentFrame_ = std::clamp(currentFrame_, 1, static_cast<int>(movie_->scoreFrames.size()));
    const ScoreFrame& sf = movie_->scoreFrames[size_t(currentFrame_ - 1)];
    if (sf.tempo >= 1 && sf.tempo <= 120) {
        scoreTempo_ = sf.tempo;
    }
    stage_.applyScoreFrame(sf, true);
    triggerScoreSounds(sf, jumped);
    // A Director 4 input wait holds this card until a fresh press. The score
    // retains its previous frame rate. Do not conflate this with Lingo pause.
    waitingForInput_ = sf.tempo == 128;
    if (waitingForInput_) renderStage();
}

void DirectorEngine::triggerScoreSounds(const ScoreFrame& sf, bool jumped) {
    if (!movie_) return;
    auto handleCh = [&](int ch, int sCast, int& prevCast) {
        if (sCast != prevCast || (jumped && sCast != 0 && !audio_.isBusy(ch))) {
            if (sCast == 0) {
                // Score sound cell cleared: let short SFX finish or stop if previously playing score sound
                if (prevCast != 0 && audio_.activeCastId(ch) == prevCast) {
                    audio_.stop(ch);
                }
            } else {
                if (const CastMember* cm = movie_->findCast(sCast)) {
                    if (cm->type == CastType::Sound) {
                        audio_.play(ch, sCast, cm->sound, cm->sound.looping);
                    }
                }
            }
            prevCast = sCast;
        }
    };
    handleCh(1, sf.sound1, prevScoreSound1_);
    handleCh(2, sf.sound2, prevScoreSound2_);
}

void DirectorEngine::stepFrame(double dtMs) {
    if (!movie_ || movie_->scoreFrames.empty() || quitRequested_) return;
    // A held input can yield to the controller inside enterFrame or
    // exitFrame. That observation belongs to the step we just entered.
    ++totalFramesExecuted_;
    clockMs_ += dtMs;
    if (headless_) audio_.advanceHeadless(dtMs);

    // The movie can start a countdown with timeOutLapsed. Ordinary clicks
    // during that countdown update lastClick without rearming the timeout.
    if (!timeoutScript_.empty() && timeoutLengthTicks_ > 0) {
        const double lapsedTicks = (clockMs_ - timeoutOriginMs_) * 60.0 / 1000.0;
        if (lapsedTicks >= timeoutLengthTicks_) {
            timeoutOriginMs_ = clockMs_;
            runTimeoutScript();
        }
    }

    if (waitingForInput_) {
        // Time, sound and timeouts continue. Do not re-enter the card or its scripts.
        return;
    }

    frameJumped_ = false;
    dispatchEvent("enterframe");
    renderStage();
    dispatchEvent("exitframe");

    if (quitRequested_) return;

    if (!frameJumped_) {
        if (!paused_) {
            int nextF = currentFrame_ + 1;
            if (nextF > int(movie_->scoreFrames.size())) nextF = 1;
            currentFrame_ = nextF;
            enterCurrentScoreFrame(false);
        } else {
            stage_.advanceFilmLoops();
        }
    }
}

void DirectorEngine::onMouseMove(int x, int y) {
    mouseX_ = std::clamp(x, 0, stage_.width() - 1);
    mouseY_ = std::clamp(y, 0, stage_.height() - 1);
    if (mouseDown_ && draggedChannel_ >= 1 && draggedChannel_ <= 48) {
        stage_.setSpriteLocation(draggedChannel_, mouseX_ + dragOffX_, mouseY_ + dragOffY_);
    }
}

// Losing pointer capture (for example an Android ACTION_CANCEL) ends a
// drag or a synchronous hold without activating a release-only control.
void DirectorEngine::cancelMouse() {
    mouseDown_ = doubleClick_ = consumeMouseUp_ = false;
    draggedChannel_ = clickOn_ = 0;
}

void DirectorEngine::advanceInputWait() {
    if (!waitingForInput_) return;
    waitingForInput_ = false;
    lastActivityMs_ = clockMs_;
}

int DirectorEngine::mouseTarget() const {
    // The top visible channel can be decoration. For a press or release,
    // prefer the frontmost button (including release-only buttons) or
    // draggable sprite under it. Geometric rollOver tests stay independent.
    const auto acceptsMouse = [this](int slot) {
        const auto* sc = movie_ && slot ? movie_->findScriptByCastSlot(slot) : nullptr;
        return sc && (sc->findHandler("mousedown") >= 0 || sc->findHandler("mouseup") >= 0);
    };
    int front = 0;
    for (int ch = 48; ch >= 1; --ch) {
        const auto& sp = stage_.sprite(ch);
        if (!sp.visible) continue;
        if (stage_.pointInSprite(ch, mouseX_, mouseY_)) {
            if (!front) front = ch;
        } else if (sp.ink != 36 || !stage_.spriteRect(ch).contains(mouseX_, mouseY_)) {
            continue;
        }
        // On Disk 2 an empty egg (background transparent) takes presses
        // in the corners of its box. Once filled (matte), those same
        // corners let the egg beneath take the press. Keep pixel coverage
        // for rollOver, collisions and the fallback to visible scenery.
        if (sp.moveable || acceptsMouse(sp.scriptId) || acceptsMouse(sp.castId)) return ch;
    }
    return front;
}

void DirectorEngine::onMouseDown(int x, int y, bool doubleClick) {
    mouseX_ = std::clamp(x, 0, stage_.width() - 1);
    mouseY_ = std::clamp(y, 0, stage_.height() - 1);
    mouseDown_ = true;
    doubleClick_ = doubleClick;
    lastActivityMs_ = clockMs_;
    consumeMouseUp_ = waitingForInput_;
    if (waitingForInput_) {
        clickOn_ = draggedChannel_ = 0;
        advanceInputWait();
        return;
    }

    int hit = mouseTarget();
    clickOn_ = hit;
    if (hit >= 1 && hit <= 48 && stage_.sprite(hit).moveable) {
        draggedChannel_ = hit;
        dragOffX_ = stage_.sprite(hit).locH - mouseX_;
        dragOffY_ = stage_.sprite(hit).locV - mouseY_;
    }
    dispatchEvent("mousedown", hit);
    renderStage();
}

void DirectorEngine::onMouseUp(int x, int y) {
    mouseX_ = std::clamp(x, 0, stage_.width() - 1);
    mouseY_ = std::clamp(y, 0, stage_.height() - 1);
    mouseDown_ = false;
    draggedChannel_ = 0;
    lastActivityMs_ = clockMs_;
    // A release may arrive on a different card, even over another control.
    if (consumeMouseUp_ || waitingForInput_) {
        consumeMouseUp_ = false;
        return;
    }

    int hit = mouseTarget();
    if (hit == 0) hit = clickOn_;
    dispatchEvent("mouseup", hit);
    renderStage();
}

void DirectorEngine::dispatchEvent(const std::string& lowerEvent, int clickedChannel) {
    if (!movie_ || movie_->scoreFrames.empty()) return;
    const ScoreFrame& sf = movie_->scoreFrames[size_t(currentFrame_ - 1)];

    auto tryScript = [&](const LingoScript* sc) -> bool {
        if (!sc) return false;
        int hi = sc->findHandler(lowerEvent);
        if (hi < 0) return false;
        passCalled_ = false;
        callHandler(sc->scriptId, hi, {});
        return !passCalled_;
    };

    // 1. Sprite script -> Cast member script (for mouseDown / mouseUp)
    if (clickedChannel >= 1 && clickedChannel <= 48) {
        const RuntimeSprite& sp = stage_.sprite(clickedChannel);
        if (sp.scriptId > 0) {
            if (tryScript(movie_->findScriptByCastSlot(sp.scriptId))) return;
        }
        if (sp.castId > 0) {
            if (tryScript(movie_->findScriptByCastSlot(sp.castId))) return;
        }
    }

    // 2. Frame script
    if (sf.frameScriptCastId > 0) {
        if (tryScript(movie_->findScriptByCastSlot(sf.frameScriptCastId))) return;
    }

    // 3. Movie scripts
    for (int sid : movie_->movieScriptIds) {
        if (tryScript(movie_->findScriptById(sid))) return;
    }
}

void DirectorEngine::runTimeoutScript() {
    std::string s = trimWhitespace(timeoutScript_);
    if (s.empty()) return;
    std::string ls = asciiLower(s);
    if (ls == "nothing") return;
    // Handle simple "go to \"label\"" or handler name
    if (ls.rfind("go ", 0) == 0) {
        size_t q1 = s.find('"');
        size_t q2 = (q1 != std::string::npos) ? s.find('"', q1 + 1) : std::string::npos;
        if (q1 != std::string::npos && q2 != std::string::npos) {
            int f = resolveLabelFrame(s.substr(q1 + 1, q2 - q1 - 1));
            if (f > 0) goToFrame(f);
        }
        return;
    }
    callExt(s, {}, false);
}

void DirectorEngine::stepMouseWait() {
    // A headless step during a synchronous mouse handler advances time without
    // recursively dispatching enterFrame or replacing the script's stage.
    const double dt = framePeriodMs();
    clockMs_ += dt;
    audio_.advanceHeadless(dt);
    ++totalFramesExecuted_;
}

void DirectorEngine::renderStage(bool repeatedUpdate) {
    stage_.render(fieldTexts_, repeatedUpdate);
    renderedFrame_ = currentFrame_;
}

// A frame script can poll the button and jump through several score frames
// before it returns. Show each jump while the button is still down. Do not
// dispatch enterFrame recursively or throttle explicit updateStage redraws.
void DirectorEngine::pollMouseButton() {
    const bool redraw = mouseDown_ && frameJumped_ && renderedFrame_ != currentFrame_;
    if (redraw) renderStage();
    if (headless_ && mouseDown_) {
        if (mouseWaitCb_) {
            mouseWaitCb_();
            loopIterCount_ = 0;  // the client supplied another event or tick
        } else {
            mouseDown_ = false;  // atomic clicks have no subsequent input
        }
    } else if (redraw && pumpCb_) {
        // The outer platform loop cannot pace the animation until this
        // handler returns. Its idle pump services releases and cancellation.
        const auto period = std::chrono::duration<double, std::milli>(framePeriodMs());
        const auto due = std::chrono::steady_clock::now() + period;
        pumpCb_(true);
        while (mouseDown_ && !quitRequested_ && std::chrono::steady_clock::now() < due)
            pumpCb_(false);
        clockMs_ += period.count();
    } else {
        pumpWaitTick(false);
    }
}

void DirectorEngine::pumpWaitTick(bool presentStage) {
    if (headless_) {
        clockMs_ += 1000.0 / 60.0;
        audio_.advanceHeadless(1000.0 / 60.0);
    } else if (pumpCb_) {
        pumpCb_(presentStage);
        clockMs_ += 1000.0 / 60.0;
    } else {
        clockMs_ += 1000.0 / 60.0;
    }
}

bool DirectorEngine::shouldBreakLoop() {
    ++loopIterCount_;
    if (quitRequested_) return true;
    int maxIters = headless_ ? 4000 : 200000;
    if (loopIterCount_ > maxIters) {
        ++loopLimitHits_;
        return true;
    }
    if ((loopIterCount_ & 31) == 0) {
        pumpWaitTick(false);
    }
    return false;
}

void DirectorEngine::updateStageNow() {
    renderStage(true);
    pumpWaitTick(true);
}

LVal DirectorEngine::getGlobal(const std::string& lowerName) const {
    auto it = globals_.find(lowerName);
    return (it != globals_.end()) ? it->second : LVal::makeVoid();
}

void DirectorEngine::setGlobal(const std::string& lowerName, const LVal& val) {
    globals_[lowerName] = val;
}

int DirectorEngine::resolveCastSlot(const LVal& id) const {
    if (!movie_) return 0;
    if (id.isNumber()) return id.toInt();
    if (const CastMember* cm = movie_->findCastByName(id.toString())) return cm->slot;
    // Also tolerate numeric string like "159"
    int n = id.toInt();
    if (n > 0 && movie_->findCast(n)) return n;
    return 0;
}

int DirectorEngine::resolveLabelFrame(const std::string& labelName) const {
    if (!movie_) return 0;
    std::string target = asciiLower(trimWhitespace(labelName));
    for (const auto& [fr, lbl] : movie_->labels) {
        if (asciiLower(trimWhitespace(lbl)) == target) return fr;
    }
    return 0;
}

int DirectorEngine::resolveMarkerFrame(int offset) const {
    if (!movie_ || movie_->labels.empty()) return currentFrame_;
    // Director marker(n): find marker at or before currentFrame, then step by offset
    int idx = -1;
    for (int i = 0; i < int(movie_->labels.size()); ++i) {
        if (movie_->labels[size_t(i)].first <= currentFrame_) idx = i;
        else break;
    }
    if (offset == 0) {
        return (idx >= 0) ? movie_->labels[size_t(idx)].first : 1;
    }
    // The active label owns the whole section. On a page held a few
    // frames past its label, #previous must leave that section.
    const int64_t target = int64_t(idx) + offset;
    if (target < 0) return movie_->labels.front().first;
    if (size_t(target) >= movie_->labels.size()) return int(movie_->scoreFrames.size());
    return movie_->labels[size_t(target)].first;
}

void DirectorEngine::goToFrame(int frameNum) {
    if (!movie_ || movie_->scoreFrames.empty()) return;
    int clamped = std::clamp(frameNum, 1, int(movie_->scoreFrames.size()));
    bool same = (clamped == currentFrame_);
    currentFrame_ = clamped;
    frameJumped_ = true;
    paused_ = false;
    if (!same) {
        enterCurrentScoreFrame(true);
    } else {
        stage_.advanceFilmLoops();
    }
}

std::string DirectorEngine::getFieldText(const LVal& fieldId) const {
    int slot = resolveCastSlot(fieldId);
    auto it = fieldTexts_.find(slot);
    if (it != fieldTexts_.end()) return it->second;
    if (movie_) {
        if (const CastMember* cm = movie_->findCast(slot)) return cm->text.text;
    }
    return "";
}

void DirectorEngine::putFieldText(const LVal& fieldId, const std::string& text, int putType) {
    int slot = resolveCastSlot(fieldId);
    if (slot <= 0) return;
    std::string& cur = fieldTexts_[slot];
    if (putType == 1) cur = text;
    else if (putType == 2) cur += text;
    else if (putType == 3) cur = text + cur;
}

void DirectorEngine::putFieldChunk(const LVal& fieldId, const ChunkRange& r,
                                   const std::string& text, int putType) {
    int slot = resolveCastSlot(fieldId);
    if (slot <= 0) return;
    std::string& cur = fieldTexts_[slot];
    cur = lingoPutChunk(cur, r, text, putType);
}

LVal DirectorEngine::getTopLevelProp(const std::string& lowerName) {
    if (lowerName == "framelabel") {
        if (movie_) {
            for (const auto& [fr, lbl] : movie_->labels) {
                if (fr == currentFrame_) return LVal::makeString(lbl);
            }
        }
        return LVal::makeString("");
    }
    return getTheBuiltin(lowerName);
}

LVal DirectorEngine::getTheBuiltin(const std::string& lowerName) {
    if (lowerName == "frame") return LVal::makeInt(currentFrame_);
    if (lowerName == "clickon") return LVal::makeInt(clickOn_);
    if (lowerName == "mouseh") return LVal::makeInt(mouseX_);
    if (lowerName == "mousev") return LVal::makeInt(mouseY_);
    if (lowerName == "mousedown" || lowerName == "stilldown") {
        if (loopIterCount_ > 0) pollMouseButton();
        return LVal::makeBool(mouseDown_);
    }
    if (lowerName == "doubleclick") return LVal::makeBool(doubleClick_);
    if (lowerName == "optiondown") return LVal::makeBool(optionDown_);
    if (lowerName == "timer") {
        if (loopIterCount_ > 0) pumpWaitTick(false);
        return LVal::makeInt(static_cast<int32_t>((clockMs_ - timerOriginMs_) * 60.0 / 1000.0));
    }
    return LVal::makeInt(0);
}

LVal DirectorEngine::getTheEntity(int entityType, int entityField, const LVal& param) {
    if (entityType == 0) { // Movie properties
        if (entityField == 0) return LVal::makeInt(floatPrecision_);
        if (entityField == 5) return LVal::makeString(timeoutScript_);
    } else if (entityType == 4) { // Sound channel properties
        int ch = param.toInt();
        if (entityField == 1) return LVal::makeInt(audio_.channelVolume(ch));
    } else if (entityType == 6) { // Sprite properties
        int ch = param.toInt();
        if (ch < 1 || ch > 48) return LVal::makeInt(0);
        const RuntimeSprite& sp = stage_.sprite(ch);
        SpriteRect r = stage_.spriteRect(ch);
        switch (entityField) {
            case 1: return LVal::makeInt(sp.spriteType);
            case 2: return LVal::makeInt(sp.backColor);
            case 3: return LVal::makeInt(r.bottom);
            case 4: return LVal::makeInt(sp.castId);
            case 5: return LVal::makeInt(sp.constraint);
            case 7: return LVal::makeInt(sp.foreColor);
            case 8: return LVal::makeInt(r.height());
            case 10: return LVal::makeInt(sp.ink);
            case 11: return LVal::makeInt(r.left);
            case 12: return LVal::makeInt(sp.lineSize);
            case 13: return LVal::makeInt(sp.locH);
            case 14: return LVal::makeInt(sp.locV);
            case 18: return LVal::makeBool(sp.puppet);
            case 19: return LVal::makeInt(r.right);
            case 22: return LVal::makeBool(sp.stretch);
            case 23: return LVal::makeInt(r.top);
            case 24: return LVal::makeBool(sp.trails);
            case 25: return LVal::makeBool(sp.visible);
            case 27: return LVal::makeInt(r.width());
            case 28: return LVal::makeInt(100 - (sp.blend * 100) / 255);
            case 29: return LVal::makeInt(sp.scriptId);
            case 30: return LVal::makeBool(sp.moveable);
            default: return LVal::makeInt(0);
        }
    } else if (entityType == 7) { // Animation / global system properties
        switch (entityField) {
            case 6: return LVal::makeInt(8); // colorDepth
            case 12: return LVal::makeBool(doubleClick_);
            case 19: return LVal::makeInt(static_cast<int32_t>((clockMs_ - lastActivityMs_) * 60.0 / 1000.0));
            case 21: return LVal::makeBool(paused_);
            case 25: return LVal::makeBool(audio_.soundLevel() > 0);
            case 26: return LVal::makeInt(audio_.soundLevel());
            case 27: return LVal::makeInt(stage_.stageColor());
            case 31: return LVal::makeInt(timeoutLengthTicks_);
            case 32: return LVal::makeInt(static_cast<int32_t>((clockMs_ - timeoutOriginMs_) * 60.0 / 1000.0));
            case 34: {
                if (loopIterCount_ > 0) pumpWaitTick(false);
                return LVal::makeInt(static_cast<int32_t>((clockMs_ - timerOriginMs_) * 60.0 / 1000.0));
            }
            default: return LVal::makeInt(0);
        }
    } else if (entityType == 9 || entityType == 11) { // Cast / Field properties
        int slot = resolveCastSlot(param);
        const CastMember* cm = movie_ ? movie_->findCast(slot) : nullptr;
        switch (entityField) {
            case 1: return LVal::makeString(cm ? cm->name : "");
            case 2: return LVal::makeString(getFieldText(param));
            case 10: return LVal::makeInt(slot);
            default: return LVal::makeInt(0);
        }
    }
    return LVal::makeInt(0);
}

void DirectorEngine::setTheEntity(int entityType, int entityField, const LVal& param, const LVal& val) {
    if (entityType == 0) {
        if (entityField == 0) floatPrecision_ = val.toInt();
        else if (entityField == 5) timeoutScript_ = val.toString();
    } else if (entityType == 4) {
        if (entityField == 1) audio_.setChannelVolume(param.toInt(), val.toInt());
    } else if (entityType == 6) {
        int ch = param.toInt();
        if (ch < 1 || ch > 48) return;
        RuntimeSprite& sp = stage_.sprite(ch);
        switch (entityField) {
            case 1: sp.spriteType = static_cast<uint8_t>(val.toInt()); break;
            case 2: sp.backColor = static_cast<uint8_t>(val.toInt() & 0xFF); break;
            case 4:
                sp.castId = static_cast<uint16_t>(resolveCastSlot(val));
                if (sp.spriteType == 0 && sp.castId != 0) sp.spriteType = 1;
                break;
            case 5: sp.constraint = val.toInt(); break;
            case 7: sp.foreColor = static_cast<uint8_t>(val.toInt() & 0xFF); break;
            case 8: sp.height = val.toInt(); sp.stretch = true; break;
            case 10: sp.ink = static_cast<uint8_t>(val.toInt() & 0x3F); break;
            case 12: sp.lineSize = static_cast<uint8_t>(val.toInt() & 0x0F); break;
            case 13: stage_.setSpriteLocation(ch, val.toInt(), sp.locV); break;
            case 14: stage_.setSpriteLocation(ch, sp.locH, val.toInt()); break;
            case 18: stage_.setPuppet(ch, val.toBool()); break;
            case 22: sp.stretch = val.toBool(); break;
            case 24: sp.trails = val.toBool(); break;
            case 25: sp.visible = val.toBool(); break;
            case 27: sp.width = val.toInt(); sp.stretch = true; break;
            case 28: sp.blend = static_cast<uint8_t>(std::clamp(255 - (val.toInt() * 255) / 100, 0, 255)); break;
            case 29: sp.scriptId = static_cast<uint16_t>(val.toInt()); break;
            case 30: sp.moveable = val.toBool(); break;
            default: break;
        }
    } else if (entityType == 7) {
        switch (entityField) {
            case 25: audio_.setSoundLevel(val.toBool() ? 7 : 0); break;
            case 26: audio_.setSoundLevel(val.toInt()); break;
            case 27: stage_.setStageColor(static_cast<uint8_t>(val.toInt() & 0xFF)); break;
            case 31: timeoutLengthTicks_ = val.toInt(); break;
            case 32: timeoutOriginMs_ = clockMs_ - (double(val.toInt()) * 1000.0 / 60.0); break;
            default: break;
        }
    } else if (entityType == 9 || entityType == 11) {
        if (entityField == 2) {
            putFieldText(param, val.toString(), 1);
        }
    }
}

LVal DirectorEngine::callExt(const std::string& name, const std::vector<LVal>& args, bool /*expectRet*/) {
    std::string ln = asciiLower(name);

    // 1. Check user-defined movie script handlers first (Director lets movie scripts override/define verbs like `wait`)
    if (movie_) {
        for (int sid : movie_->movieScriptIds) {
            if (const LingoScript* sc = movie_->findScriptById(sid)) {
                int hi = sc->findHandler(ln);
                if (hi >= 0) return callHandler(sid, hi, args);
            }
        }
    }

    // 2. Built-in Director 4.04 commands and functions
    if (ln == "updatestage") {
        updateStageNow();
        return LVal::makeVoid();
    }
    if (ln == "nothing" || ln == "preload" || ln == "cursor" || ln == "puppettransition") {
        if (ln == "nothing" && loopIterCount_ > 0) pumpWaitTick(false);
        return LVal::makeVoid();
    }
    if (ln == "puppetsprite") {
        if (args.size() >= 2) stage_.setPuppet(args[0].toInt(), args[1].toBool());
        return LVal::makeVoid();
    }
    if (ln == "puppetsound") {
        if (args.empty()) return LVal::makeVoid();
        int ch = 1;
        LVal sndArg = args[0];
        if (args.size() >= 2) {
            ch = std::clamp(args[0].toInt(), 1, 2);
            sndArg = args[1];
        }
        if (sndArg.isNumber() && sndArg.toInt() == 0) {
            audio_.stop(ch);
        } else {
            int slot = resolveCastSlot(sndArg);
            if (slot > 0 && movie_) {
                if (const CastMember* cm = movie_->findCast(slot); cm && cm->type == CastType::Sound) {
                    audio_.play(ch, slot, cm->sound, cm->sound.looping);
                }
            } else {
                audio_.stop(ch);
            }
        }
        return LVal::makeVoid();
    }
    if (ln == "sound") {
        if (!args.empty()) {
            std::string sub = asciiLower(args[0].toString());
            int ch = (args.size() >= 2) ? args[1].toInt() : 1;
            int ticks = (args.size() >= 3) ? args[2].toInt() : 60;
            if (sub == "fadein") audio_.fadeIn(ch, ticks);
            else if (sub == "fadeout") audio_.fadeOut(ch, ticks);
            else if (sub == "stop" || sub == "close") audio_.stop(ch);
        }
        return LVal::makeVoid();
    }
    if (ln == "soundbusy") {
        int ch = args.empty() ? 1 : args[0].toInt();
        return LVal::makeBool(audio_.isBusy(ch));
    }
    if (ln == "go") {
        if (args.empty()) return LVal::makeVoid();
        const LVal& t = args[0];
        if (t.kind == LVal::Kind::Symbol) {
            std::string sym = asciiLower(t.s);
            if (sym == "loop") goToFrame(resolveMarkerFrame(0));
            else if (sym == "next") goToFrame(resolveMarkerFrame(1));
            else if (sym == "previous") goToFrame(resolveMarkerFrame(-1));
            else {
                int f = resolveLabelFrame(t.s);
                if (f > 0) goToFrame(f);
            }
        } else if (t.kind == LVal::Kind::String) {
            int f = resolveLabelFrame(t.s);
            if (f > 0) goToFrame(f);
            else if (t.toInt() > 0) goToFrame(t.toInt());
        } else if (t.isNumber()) {
            goToFrame(t.toInt());
        }
        return LVal::makeVoid();
    }
    if (ln == "marker") {
        int off = args.empty() ? 0 : args[0].toInt();
        return LVal::makeInt(resolveMarkerFrame(off));
    }
    if (ln == "puppettempo") {
        if (!args.empty()) puppetTempo_ = std::max(0, args[0].toInt());
        return LVal::makeVoid();
    }
    if (ln == "pause") {
        paused_ = true;
        return LVal::makeVoid();
    }
    if (ln == "continue") {
        paused_ = false;
        return LVal::makeVoid();
    }
    if (ln == "quit") {
        quitRequested_ = true;
        return LVal::makeVoid();
    }
    if (ln == "pass") {
        passCalled_ = true;
        return LVal::makeVoid();
    }
    if (ln == "starttimer") {
        timerOriginMs_ = clockMs_;
        return LVal::makeVoid();
    }
    if (ln == "delay") {
        int ticks = args.empty() ? 0 : args[0].toInt();
        double targetMs = clockMs_ + (double(ticks) * 1000.0 / 60.0);
        int guard = 0;
        while (clockMs_ < targetMs && !quitRequested_ && guard++ < 600) {
            pumpWaitTick(false);
        }
        return LVal::makeVoid();
    }
    if (ln == "beep") {
        audio_.playBeep();
        return LVal::makeVoid();
    }
    if (ln == "rollover") {
        if (args.empty()) return LVal::makeInt(stage_.hitTest(mouseX_, mouseY_));
        return LVal::makeBool(stage_.rollOver(args[0].toInt(), mouseX_, mouseY_));
    }
    if (ln == "spritebox") {
        if (args.size() >= 5) {
            stage_.setSpriteRect(args[0].toInt(), args[1].toInt(), args[2].toInt(),
                                 args[3].toInt(), args[4].toInt());
        }
        return LVal::makeVoid();
    }
    if (ln == "random") {
        int n = args.empty() ? 1 : args[0].toInt();
        return LVal::makeInt(rng_.randomInt(n));
    }
    if (ln == "integer") {
        return LVal::makeInt(args.empty() ? 0 : args[0].toInt());
    }
    if (ln == "string") {
        return LVal::makeString(args.empty() ? "" : args[0].toString());
    }
    if (ln == "length") {
        return LVal::makeInt(args.empty() ? 0 : static_cast<int32_t>(args[0].toString().size()));
    }
    if (ln == "chars") {
        if (args.size() >= 3) {
            std::string s = args[0].toString();
            int first = std::max(1, args[1].toInt());
            int last = args[2].toInt();
            if (last < first || first > int(s.size())) return LVal::makeString("");
            int startIdx = first - 1;
            int count = std::min<int>(int(s.size()) - startIdx, last - first + 1);
            return LVal::makeString(s.substr(size_t(startIdx), size_t(count)));
        }
        return LVal::makeString("");
    }
    if (ln == "offset") {
        if (args.size() >= 2) {
            std::string sub = asciiLower(args[0].toString());
            std::string str = asciiLower(args[1].toString());
            size_t pos = str.find(sub);
            return LVal::makeInt(pos == std::string::npos ? 0 : static_cast<int32_t>(pos + 1));
        }
        return LVal::makeInt(0);
    }
    if (ln == "value") {
        if (args.empty()) return LVal::makeVoid();
        std::string s = trimWhitespace(args[0].toString());
        if (s.empty()) return LVal::makeVoid();
        char* end = nullptr;
        long iv = std::strtol(s.c_str(), &end, 10);
        if (end && *end == '\0') return LVal::makeInt(static_cast<int32_t>(iv));
        double dv = std::strtod(s.c_str(), &end);
        if (end && *end == '\0') return LVal::makeFloat(dv);
        return LVal::makeVoid();
    }
    if (ln == "cast") {
        if (args.empty()) return LVal::makeInt(0);
        return LVal::makeInt(resolveCastSlot(args[0]));
    }
    if (ln == "put") {
        // Message window output (debug) — silent in production
        return LVal::makeVoid();
    }

    // Fallback: search all scripts for a handler of this name (Director 4 occasionally resolves across scripts)
    if (movie_) {
        for (const auto& [sid, sc] : movie_->scripts) {
            int hi = sc.findHandler(ln);
            if (hi >= 0) return callHandler(sid, hi, args);
        }
    }
    ++unresolvedCalls_;
    return LVal::makeVoid();
}

LVal DirectorEngine::callHandler(int scriptId, int handlerIdx, const std::vector<LVal>& params) {
    if (!movie_) return LVal::makeVoid();
    ++totalHandlersExecuted_;
    int savedLoopCount = loopIterCount_;
    loopIterCount_ = 0;

    uint64_t key = (uint64_t(uint32_t(scriptId)) << 32) | uint32_t(handlerIdx);
    LVal res = LVal::makeVoid();
    if (auto it = staticHandlers_.find(key); it != staticHandlers_.end()) {
        if (headless_) invoked_.insert(key);
        ++totalStaticCalls_;
        res = it->second(*this, params);
    } else if (const LingoScript* sc = movie_->findScriptById(scriptId)) {
        if (handlerIdx >= 0 && handlerIdx < int(sc->handlers.size())) {
            if (headless_) invoked_.insert(key);
            res = execBytecode(*sc, sc->handlers[size_t(handlerIdx)], params);
        }
    }
    loopIterCount_ = savedLoopCount;
    return res;
}

LVal DirectorEngine::execBytecode(const LingoScript& sc, const LingoHandler& h, std::vector<LVal> params) {
    if (params.size() < h.argNames.size()) params.resize(h.argNames.size());
    std::vector<LVal> locals(h.localNames.size());
    std::vector<LVal> st;
    st.reserve(24);
    LVal retVal = LVal::makeVoid();

    auto pop = [&]() -> LVal {
        if (st.empty()) return LVal::makeVoid();
        LVal v = std::move(st.back());
        st.pop_back();
        return v;
    };
    auto popChunk = [&]() -> ChunkRange {
        ChunkRange r;
        r.lastLine = pop().toInt();
        r.firstLine = pop().toInt();
        r.lastItem = pop().toInt();
        r.firstItem = pop().toInt();
        r.lastWord = pop().toInt();
        r.firstWord = pop().toInt();
        r.lastChar = pop().toInt();
        r.firstChar = pop().toInt();
        return r;
    };
    auto getName = [&](int32_t idx) -> std::string {
        return (idx >= 0 && size_t(idx) < sc.names.size()) ? sc.names[size_t(idx)] : "";
    };

    const auto& bc = h.bytecode;
    size_t ip = 0;
    while (ip < bc.size()) {
        size_t opStart = ip;
        uint8_t op = bc[ip++];
        uint8_t bop = op;
        int32_t arg = 0;
        if (op >= 0xC0) {
            if (ip + 4 > bc.size()) { ++unknownOpcodes_; break; }
            arg = beI32(bc.data(), ip);
            ip += 4;
            bop = static_cast<uint8_t>(op - 0x80);
        } else if (op >= 0x80) {
            if (ip + 2 > bc.size()) { ++unknownOpcodes_; break; }
            uint16_t u = beU16(bc.data(), ip);
            ip += 2;
            bop = static_cast<uint8_t>(op - 0x40);
            arg = (bop == 0x41) ? static_cast<int16_t>(u) : static_cast<int32_t>(u);
        } else if (op >= 0x40) {
            if (ip + 1 > bc.size()) { ++unknownOpcodes_; break; }
            uint8_t u = bc[ip++];
            arg = (bop == 0x41) ? static_cast<int8_t>(u) : static_cast<int32_t>(u);
        }

        switch (bop) {
            case 0x01: return st.empty() ? retVal : pop();
            case 0x03: st.push_back(LVal::makeInt(0)); break;
            case 0x04: { LVal b = pop(), a = pop(); st.push_back(lingoMul(a, b)); break; }
            case 0x05: { LVal b = pop(), a = pop(); st.push_back(lingoAdd(a, b)); break; }
            case 0x06: { LVal b = pop(), a = pop(); st.push_back(lingoSub(a, b)); break; }
            case 0x07: { LVal b = pop(), a = pop(); st.push_back(lingoDiv(a, b)); break; }
            case 0x08: { LVal b = pop(), a = pop(); st.push_back(lingoMod(a, b)); break; }
            case 0x09: { LVal a = pop(); st.push_back(lingoNeg(a)); break; }
            case 0x0A: { LVal b = pop(), a = pop(); st.push_back(lingoJoinStr(a, b)); break; }
            case 0x0B: { LVal b = pop(), a = pop(); st.push_back(lingoJoinPadStr(a, b)); break; }
            case 0x0C: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoCompare(a, b) < 0)); break; }
            case 0x0D: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoCompare(a, b) <= 0)); break; }
            case 0x0E: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(!lingoEquals(a, b))); break; }
            case 0x0F: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoEquals(a, b))); break; }
            case 0x10: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoCompare(a, b) > 0)); break; }
            case 0x11: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoCompare(a, b) >= 0)); break; }
            case 0x12: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(a.toBool() && b.toBool())); break; }
            case 0x13: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(a.toBool() || b.toBool())); break; }
            case 0x14: { LVal a = pop(); st.push_back(LVal::makeBool(!a.toBool())); break; }
            case 0x15: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoContainsStr(a, b))); break; }
            case 0x16: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoStartsStr(a, b))); break; }
            case 0x17: {
                std::string src = pop().toString();
                ChunkRange r = popChunk();
                st.push_back(LVal::makeString(lingoGetChunk(src, r)));
                break;
            }
            case 0x19: { int b = pop().toInt(), a = pop().toInt(); st.push_back(LVal::makeBool(spriteIntersects(a, b))); break; }
            case 0x1A: { int b = pop().toInt(), a = pop().toInt(); st.push_back(LVal::makeBool(spriteWithin(a, b))); break; }
            case 0x1B: { LVal fid = pop(); st.push_back(LVal::makeString(getFieldText(fid))); break; }
            case 0x41: st.push_back(LVal::makeInt(arg)); break;
            case 0x42:
            case 0x43: {
                int n = std::max(0, arg);
                LVal al;
                al.kind = LVal::Kind::ArgList;
                al.i = (bop == 0x43) ? 1 : 0;
                al.argList.resize(size_t(n));
                for (int i = n - 1; i >= 0; --i) al.argList[size_t(i)] = pop();
                st.push_back(std::move(al));
                break;
            }
            case 0x44: {
                size_t li = size_t(arg / 6);
                if (li < sc.literals.size()) {
                    const auto& lit = sc.literals[li];
                    if (lit.kind == LingoLiteral::Kind::String) st.push_back(LVal::makeString(lit.s));
                    else if (lit.kind == LingoLiteral::Kind::Int) st.push_back(LVal::makeInt(lit.i));
                    else if (lit.kind == LingoLiteral::Kind::Float) st.push_back(LVal::makeFloat(lit.f));
                    else st.push_back(LVal::makeVoid());
                } else {
                    st.push_back(LVal::makeVoid());
                }
                break;
            }
            case 0x45: st.push_back(LVal::makeSymbol(getName(arg))); break;
            case 0x48:
            case 0x49: st.push_back(getGlobal(asciiLower(getName(arg)))); break;
            case 0x4B: {
                size_t idx = size_t(arg / 6);
                st.push_back(idx < params.size() ? params[idx] : LVal::makeVoid());
                break;
            }
            case 0x4C: {
                size_t idx = size_t(arg / 6);
                st.push_back(idx < locals.size() ? locals[idx] : LVal::makeVoid());
                break;
            }
            case 0x4E:
            case 0x4F: setGlobal(asciiLower(getName(arg)), pop()); break;
            case 0x51: {
                size_t idx = size_t(arg / 6);
                LVal v = pop();
                if (idx >= params.size()) params.resize(idx + 1);
                params[idx] = std::move(v);
                break;
            }
            case 0x52: {
                size_t idx = size_t(arg / 6);
                LVal v = pop();
                if (idx >= locals.size()) locals.resize(idx + 1);
                locals[idx] = std::move(v);
                break;
            }
            case 0x53: ip = opStart + size_t(arg); break;
            case 0x54:
                if (shouldBreakLoop()) return retVal;
                ip = opStart - size_t(arg);
                break;
            case 0x55:
                if (!pop().toBool()) ip = opStart + size_t(arg);
                break;
            case 0x56: {
                LVal al = pop();
                bool er = (al.kind == LVal::Kind::ArgList && al.i != 0);
                LVal r = callHandler(sc.scriptId, arg, al.argList);
                if (er) st.push_back(std::move(r));
                break;
            }
            case 0x57: {
                LVal al = pop();
                bool er = (al.kind == LVal::Kind::ArgList && al.i != 0);
                LVal r = callExt(getName(arg), al.argList, er);
                if (er) st.push_back(std::move(r));
                break;
            }
            case 0x59: {
                int putType = (arg >> 4) & 0x0F;
                int varType = arg & 0x0F;
                LVal fid = pop();
                LVal v = pop();
                if (varType == 6) putFieldText(fid, v.toString(), putType);
                break;
            }
            case 0x5A: {
                int putType = (arg >> 4) & 0x0F;
                int varType = arg & 0x0F;
                LVal fid = pop();
                ChunkRange r = popChunk();
                LVal v = pop();
                if (varType == 6) putFieldChunk(fid, r, v.toString(), putType);
                break;
            }
            case 0x5B: {
                int varType = arg & 0x0F;
                LVal fid = pop();
                ChunkRange r = popChunk();
                if (varType == 6) putFieldChunk(fid, r, "", 1);
                break;
            }
            case 0x5C: {
                int fld = pop().toInt();
                bool takesParam = (arg == 4 || arg == 6 || arg == 9 || arg == 11);
                LVal prm = takesParam ? pop() : LVal::makeVoid();
                st.push_back(getTheEntity(arg, fld, prm));
                break;
            }
            case 0x5D: {
                int fld = pop().toInt();
                LVal val = pop();
                bool takesParam = (arg == 4 || arg == 6 || arg == 9 || arg == 11);
                LVal prm = takesParam ? pop() : LVal::makeVoid();
                setTheEntity(arg, fld, prm, val);
                break;
            }
            case 0x5F: st.push_back(getTopLevelProp(asciiLower(getName(arg)))); break;
            case 0x64: if (!st.empty()) st.push_back(st.back()); break;
            case 0x65: for (int k = 0; k < arg; ++k) pop(); break;
            case 0x66: {
                LVal al = pop();
                (void)al;
                st.push_back(getTheBuiltin(asciiLower(getName(arg))));
                break;
            }
            default: ++unknownOpcodes_; break;
        }
    }
    return retVal;
}

} // namespace id4
