// JNI front end. The same source can run under a desktop JVM for input tests.
#include "extract/projector_loader.hpp"
#include "launcher/disk_catalog.hpp"
#include "launcher/library.hpp"
#include "runtime/director_engine.hpp"

#include "org_openid4_missiondisks_PlayerSession.h"
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using id4::AudioMixer;
using id4::DirectorEngine;

// Only the writer touches the output stream. It joins before the engine or
// the movie (whose samples the mixer borrows) can be destroyed.
class Speaker {
public:
    explicit Speaker(AudioMixer& mixer) : mixer_(mixer) {}
    ~Speaker() {
        done_ = true;
        if (thread_.joinable()) thread_.join();
    }

    void start() { thread_ = std::thread([this] { write(); }); }
    void pause(bool value) { paused_ = value; }
    void mute(bool value) { muted_ = value; }

private:
#ifdef __ANDROID__
    AAudioStream* open() {
        AAudioStreamBuilder* builder = nullptr;
        if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK) return nullptr;
        AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
        AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
        AAudioStreamBuilder_setChannelCount(builder, 2);
        AAudioStreamBuilder_setSampleRate(builder, mixer_.outputRate());
        AAudioStream* result = nullptr;
        const auto status = AAudioStreamBuilder_openStream(builder, &result);
        AAudioStreamBuilder_delete(builder);
        if (status != AAUDIO_OK) return nullptr;
        if (AAudioStream_requestStart(result) == AAUDIO_OK) return result;
        AAudioStream_close(result);
        return nullptr;
    }
#endif
    void write() {
        constexpr int frames = 512;
        const int rate = mixer_.outputRate();
        const double ms = frames * 1000.0 / rate;
        // Round up to an integral interval, as sleep_for does. Keeping the
        // conversion integral also works on older ARM64 Android translators.
        const auto interval = std::chrono::nanoseconds((1'000'000'000LL * frames + rate - 1) / rate);
#ifdef __ANDROID__
        std::array<int16_t, 2 * frames> samples{};
        AAudioStream* stream = nullptr;
        auto retry = Clock::now();
        auto close = [&] {
            if (stream) {
                AAudioStream_requestStop(stream);
                AAudioStream_close(stream);
                stream = nullptr;
            }
        };
#endif
        while (!done_) {
#ifdef __ANDROID__
            if (paused_ || muted_) close();
#endif
            if (paused_) {
                std::this_thread::sleep_for(8ms);
                continue;
            }
#ifdef __ANDROID__
            if (!muted_ && !stream && Clock::now() >= retry) {
                stream = open();
                if (!stream) retry = Clock::now() + 2s;
            }
            if (stream) {
                mixer_.mixStereo(samples.data(), frames);
                int sent = 0;
                while (sent < frames && !done_ && !paused_ && !muted_) {
                    const auto n = AAudioStream_write(stream, samples.data() + 2 * sent,
                                                      frames - sent, 30000000);
                    if (n <= 0) {
                        close();
                        retry = Clock::now() + 500ms;
                        break;
                    }
                    sent += n;
                }
                continue;
            }
#endif
            // Lingo soundBusy must still expire when output is muted or absent.
            mixer_.advanceHeadless(ms);
            std::this_thread::sleep_for(interval);
        }
#ifdef __ANDROID__
        close();
#endif
    }

    AudioMixer& mixer_;
    std::atomic<bool> done_{false}, paused_{false}, muted_{false};
    std::thread thread_;
};

constexpr int width = 640, height = 480;
constexpr int shift = org_openid4_missiondisks_PlayerSession_SHIFT;
constexpr int mask = org_openid4_missiondisks_PlayerSession_MASK;
constexpr int actionShift = org_openid4_missiondisks_PlayerSession_ACTION_SHIFT;

class Playback {
    JNIEnv* env;
    jobject peer;
    jmethodID poll, present;
    jintArray pixels;
    DirectorEngine engine;
    Speaker speaker;
    bool paused = false, inPump = false;
    Clock::time_point due = Clock::now();

    void quit() {
        engine.cancelMouse();
        engine.callExt("quit", {}, false);
    }

    void show() {
        if (paused || engine.quitRequested()) return;
        const auto& buffer = engine.stage().display();
        if (buffer.size() != size_t(env->GetArrayLength(pixels))) { quit(); return; }
        env->SetIntArrayRegion(pixels, 0, jsize(buffer.size()), reinterpret_cast<const jint*>(buffer.data()));
        if (!env->ExceptionCheck()) {
            env->CallVoidMethod(peer, present, pixels, jboolean(engine.waitingForInput()));
        }
        if (env->ExceptionCheck()) quit();
    }

    // Return whether an input could have changed the displayed scene.
    bool receive(int waitMs, bool nested) {
        const jint packed = env->CallIntMethod(peer, poll, jint(waitMs), jboolean(nested));
        if (env->ExceptionCheck()) { quit(); return false; }
        const int x = (packed >> shift) & mask, y = packed & mask;
        const int action = packed >> actionShift;
        switch (action & org_openid4_missiondisks_PlayerSession_KIND) {
            case org_openid4_missiondisks_PlayerSession_MOVE:
                engine.onMouseMove(x, y);
                return engine.mouseDown();
            case org_openid4_missiondisks_PlayerSession_DOWN:
                if (!nested && !engine.mouseDown()) {
                    engine.onMouseMove(x, y);
                    engine.setOptionDown((action & org_openid4_missiondisks_PlayerSession_OPTION) != 0);
                    engine.onMouseDown(x, y, (action & org_openid4_missiondisks_PlayerSession_DOUBLE) != 0);
                }
                return true;
            case org_openid4_missiondisks_PlayerSession_UP:
                if (engine.mouseDown()) {
                    engine.onMouseMove(x, y);
                    engine.onMouseUp(x, y);
                    engine.setOptionDown(false);
                }
                return true;
            case org_openid4_missiondisks_PlayerSession_ADVANCE:
                engine.advanceInputWait();
                return true;
            case org_openid4_missiondisks_PlayerSession_CANCEL:
                engine.cancelMouse();
                engine.setOptionDown(false);
                return false;
            case org_openid4_missiondisks_PlayerSession_PAUSE:
                engine.cancelMouse();
                engine.setOptionDown(false);
                paused = true;
                speaker.pause(true);
                return false;
            case org_openid4_missiondisks_PlayerSession_RESUME:
                paused = false;
                due = Clock::now();
                speaker.pause(false);
                return true;
            case org_openid4_missiondisks_PlayerSession_MUTE:
            case org_openid4_missiondisks_PlayerSession_SOUND:
                speaker.mute(action == org_openid4_missiondisks_PlayerSession_MUTE);
                return false;
            case org_openid4_missiondisks_PlayerSession_STOP:
                quit();
                return false;
            default:
                return false;
        }
    }

public:
    Playback(JNIEnv* e, jobject session, const id4::MovieData* movie, bool hdAudio)
        : env(e), peer(session), engine(movie, hdAudio), speaker(engine.audio()) {
        auto cls = env->GetObjectClass(peer);
        poll = env->GetMethodID(cls, "poll", "(IZ)I");
        present = env->GetMethodID(cls, "present", "([IZ)V");
        pixels = env->NewIntArray(jsize(engine.stage().display().size()));
    }

    void run() {
        if (env->ExceptionCheck() || !pixels) return;
        engine.setHeadless(false);
        engine.setPumpCallback([this](bool redraw) {
            // A script can show a held note and wait for the finger to lift
            // before onMouseDown returns. Let releases through, never new presses.
            if (redraw) show();
            if (inPump || engine.quitRequested()) return;
            inPump = true;
            do {
                receive(paused ? 250 : (redraw ? 0 : 1), true);
            } while (paused && !engine.quitRequested());
            inPump = false;
        });
        // Apply initial mute or a pause that arrived during the file read.
        // A pending press stays queued until the first score frame exists.
        do {
            receive(paused ? 250 : 0, true);
        } while (paused && !engine.quitRequested());
        if (engine.quitRequested()) return;
        engine.startMovie();
        speaker.start();
        due = Clock::now();
        while (!engine.quitRequested()) {
            const auto now = Clock::now();
            if (!paused && now >= due) {
                const bool waiting = engine.waitingForInput();
                const int frame = engine.currentFrame();
                double period = engine.framePeriodMs();
                engine.stepFrame(period);
                // Score waits still tick for timers and sound. Avoid copying a
                // stationary card to Java and repainting it on every tick.
                if (!waiting || !engine.waitingForInput() || frame != engine.currentFrame()) show();
                const auto interval = std::chrono::duration<double, std::milli>(period);
                due = now + std::chrono::duration_cast<Clock::duration>(interval);
            }
            if (engine.quitRequested()) break;
            const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(due - Clock::now());
            if (receive(paused ? 250 : std::clamp(int(remaining.count()), 0, 100), false)) show();
        }
    }
};
} // namespace

JNIEXPORT jstring JNICALL Java_org_openid4_missiondisks_PlayerSession_play(
    JNIEnv* env, jobject session, jstring path, jint number, jboolean textures, jboolean audio, jstring pack) {
    if (!path) return env->NewStringUTF("Select a disk first.");
    const char* chars = env->GetStringUTFChars(path, nullptr);
    if (!chars) return nullptr;
    std::string file(chars);
    env->ReleaseStringUTFChars(path, chars);
    try {
        const auto* expected = id4::findDiskByNumber(number);
        auto movie = std::make_unique<id4::MovieData>();
        std::string error;
        if (!expected || !id4::loadDirector4Projector(file, *movie, error) ||
            movie->sha1Hex != expected->sha1Hex || movie->diskNumber != number ||
            movie->stageWidth != width || movie->stageHeight != height) {
            return env->NewStringUTF("This disk could not be verified. Try importing it again.");
        }
        id4::Enhancements hd{bool(textures), bool(audio), {}};
        if (pack && (hd.textures || hd.audio)) {
            const auto* name = env->GetStringUTFChars(pack, nullptr);
            if (!name) return nullptr;
            hd.pack = name;
            env->ReleaseStringUTFChars(pack, name);
        }
        const auto source = std::filesystem::path(file).parent_path();
        const auto root = source.filename() == "disks" ? source.parent_path() : std::filesystem::path{};
        if (!id4::setup::preparePlayback(*movie, hd, root, error)) return env->NewStringUTF(error.c_str());
        auto player = std::make_unique<Playback>(env, session, movie.get(), hd.audio);
        player->run();
        return nullptr;
    } catch (const std::exception&) {
        return env->NewStringUTF("The player could not open this disk.");
    }
}

JNIEXPORT jstring JNICALL Java_org_openid4_missiondisks_PlayerSession_recipeProfile(
    JNIEnv* env, jclass, jstring path) {
    if (!path) return nullptr;
    const auto* name = env->GetStringUTFChars(path, nullptr);
    if (!name) return nullptr;
    jstring profile = nullptr;
    try {
        std::string error;
        id4::setup::Profile selected{};
        if (id4::setup::loadRecipe(name, selected, error))
            profile = env->NewStringUTF(std::string(id4::setup::profileName(selected)).c_str());
    } catch (const std::exception&) {
        // Other inputs still have to pass the full binary pack validator.
    }
    env->ReleaseStringUTFChars(path, name);
    return profile;
}

JNIEXPORT jboolean JNICALL Java_org_openid4_missiondisks_PlayerSession_prepareDisk(
    JNIEnv* env, jclass, jstring root, jint number, jboolean textures, jboolean audio) {
    const auto* disk = id4::findDiskByNumber(number);
    if (!disk || !root) return JNI_FALSE;
    const auto* name = env->GetStringUTFChars(root, nullptr);
    if (!name) return JNI_FALSE;
    bool ready = false;
    try {
        std::string error;
        ready = id4::setup::extractInstalled(name, *disk, id4::setup::profile(textures,audio), error);
    } catch (const std::exception&) {
        // A preparation failure must leave the verified private copy playable.
    }
    env->ReleaseStringUTFChars(root, name);
    return jboolean(ready);
}

extern "C" JNIEXPORT jboolean JNICALL Java_org_openid4_missiondisks_PlayerSession_checkPack(
    JNIEnv* env, jclass, jstring path) {
    if (!path) return JNI_FALSE;
    const auto* name = env->GetStringUTFChars(path, nullptr);
    if (!name) return JNI_FALSE;
    bool valid = false;
    try {
        const auto disks = std::filesystem::path(name).parent_path() / "disks";
        valid = id4::validatePack(name, disks.string());
    } catch (const std::exception&) {
        // Preserve the current pack on any I/O or resource failure.
    }
    env->ReleaseStringUTFChars(path, name);
    return jboolean(valid);
}
