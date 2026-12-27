#pragma once
#include "launcher/library.hpp"
#include "launcher/paths.hpp"
#include "player_options.hpp"

#include <atomic>
#include <future>
#include <mutex>

namespace id4::setup {

// Desktop setup shares one controller, layout and drawing list. Only the
// chooser, clipboard, text rasterization and event loop are platform-specific.
constexpr int panelWidth = 1000, panelHeight = 648;
enum class Button { folder, files, picture, sound, prepare, inactive };
struct Rect {
    int x, y, w, h;
    bool contains(int px, int py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};
struct Label {
    Rect bounds;
    std::string text;
    unsigned rgb;
    int size;
    bool bold, mono, center;
};
struct Panel {
    std::vector<uint32_t> pixels;
    std::vector<Label> labels;
};

class Setup {
public:
    Setup(fs::path directory, const std::vector<DiscoveredDisk>& existing, const Enhancements& hd);
    ~Setup();
    void select(std::vector<fs::path> paths);
    void paste(std::string path);
    void hover(int x, int y);
    void focusNext(bool reverse);
    Button at(int x, int y) const;
    Button focused() const { return focus; }
    bool enabled(Button button) const;
    void press(Button button);
    void cancel();
    void poll();
    bool done() const { return closed; }
    bool accepted() const { return ready && closed; }
    bool redraw();
    const Panel& panel() const { return frame; }
    std::vector<DiscoveredDisk> library;

private:
    enum class Job { idle, checking, installing };
    struct Result {
        Inputs sources;
        std::string error;
        std::vector<DiscoveredDisk> disks;
    };
    fs::path root;
    Inputs sources;
    bool picture, sound;
    bool dirty = true, ready = false, closed = false;
    Button hot = Button::inactive, focus = Button::inactive;
    std::string error, detail;
    Job job = Job::idle;
    std::atomic<bool> stop{false};
    std::mutex progressLock;
    Progress progress{}, latest{};
    std::future<Result> task;
    Panel frame;
};

bool showSetup(Setup& setup);
bool openLibrary(PlayerOptions& options, std::vector<DiscoveredDisk>& disks,
                 fs::path& root, bool reopen = false);
} // namespace id4::setup
