#include "desktop_setup.hpp"

#include <algorithm>
#include <chrono>

namespace id4::setup {

Setup::Setup(fs::path directory, const std::vector<DiscoveredDisk>& existing,
             const Enhancements& hd) : root(std::move(directory)), picture(hd.textures), sound(hd.audio) {
    for (const auto& item : existing) {
        if (item.hashMatched) sources.push_back({item.info, nativePath(item.path)});
    }
    if (root.empty()) error = "Set ID4_LIBRARY to an absolute path to use setup.";
}

Setup::~Setup() {
    stop = true;
    if (task.valid()) task.wait();
}

void Setup::select(std::vector<fs::path> paths) {
    if (job != Job::idle || paths.empty() || root.empty()) return;
    dirty = true;
    ready = false;
    detail.clear();
    error.clear();
    std::vector<fs::path> files;
    bool recipe = false;
    Profile choice{};
    for (auto& path : paths) {
        if (recipeName(pathText(path))) {
            if (recipe) {
                error = "Choose one HD recipe at a time.";
                return;
            }
            if (!loadRecipe(path, choice, error)) return;
            recipe = true;
        } else files.push_back(std::move(path));
    }
    if (recipe) {
        const auto flags = settings(choice);
        picture = flags.textures;
        sound = flags.audio;
        detail = "HD recipe loaded. You can adjust the switches before setup.";
    }
    if (files.empty()) return;
    job = Job::checking;
    task = std::async(std::launch::async, [files = std::move(files)] {
        Result result;
        result.sources = selectInputs(files, result.error);
        return result;
    });
}

void Setup::paste(std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
        text = text.substr(1, text.size() - 2);
    if (text.empty() || text.size() > 32767 || text.find_first_of("\r\n") != std::string::npos) return;
    select({nativePath(text)});
}

bool Setup::enabled(Button button) const {
    if (button == Button::inactive || root.empty()) return false;
    if (job != Job::idle) return button == Button::prepare && !stop;
    return button != Button::prepare || !sources.empty();
}

void Setup::hover(int x, int y) {
    const auto button = at(x, y);
    if (button != hot) {
        hot = button;
        dirty = true;
    }
}

void Setup::focusNext(bool reverse) {
    const int n = int(Button::inactive);
    int i = focus == Button::inactive ? (reverse ? 0 : n - 1) : int(focus);
    for (int count = 0; count < n; ++count) {
        i = (i + (reverse ? -1 : 1) + n) % n;
        if (enabled(Button(i))) {
            focus = Button(i);
            dirty = true;
            return;
        }
    }
}

void Setup::press(Button button) {
    if (!enabled(button)) return;
    focus = button;
    dirty = true;
    if (button == Button::prepare) {
        if (job != Job::idle) {
            cancel();
            return;
        }
        if (ready) {
            closed = true;
            return;
        }
        progress = latest = {};
        job = Job::installing;
        error.clear();
        const auto choice = profile(picture, sound);
        task = std::async(std::launch::async, [this, choice] {
            Result result;
            auto onProgress = [this](Progress p) {
                std::lock_guard lock(progressLock);
                latest = p;
                return !stop;
            };
            if (install(sources, root, choice, result.error, onProgress)) {
                result.disks = installed(root);
                if (result.disks.empty()) result.error = "No disks could be verified in the library.";
            } else if (result.error.empty()) {
                result.error = "Setup failed. Check the original files and available space.";
            }
            return result;
        });
    } else if (button == Button::picture || button == Button::sound) {
        if (button == Button::picture) picture = !picture;
        if (button == Button::sound) sound = !sound;
        ready = false;
        detail.clear();
    }
}

void Setup::cancel() {
    if (job == Job::idle) {
        ready = false;
        closed = true;
    } else stop = true;
    dirty = true;
}

void Setup::poll() {
    if (job == Job::idle) return;
    if (job == Job::installing) {
        std::lock_guard lock(progressLock);
        if (latest.disk != progress.disk || latest.phase != progress.phase) {
            progress = latest;
            dirty = true;
        }
    }
    if (task.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    dirty = true;
    try {
        auto result = task.get();
        error = result.error;
        if (job == Job::checking && !stop && error.empty()) {
            // Merge verified selections, counting each catalog identity once.
            for (auto& input : result.sources) {
                auto it = std::find_if(sources.begin(), sources.end(),
                    [&](const Input& i) { return i.disk == input.disk; });
                if (it == sources.end()) sources.push_back(std::move(input));
                else *it = std::move(input);
            }
            focus = Button::prepare;
        } else if (job == Job::installing && error.empty()) {
            library = std::move(result.disks);
            ready = true;
        }
    } catch (const std::exception&) {
        error = "Setup could not read or write the selected files.";
    }
    if (stop && !ready) error = "Stopped. Completed disks are still available.";
    stop = false;
    job = Job::idle;
}

bool openLibrary(PlayerOptions& options, std::vector<DiscoveredDisk>& disks,
                 fs::path& root, bool reopen) {
    const auto dir = defaultLibrary();
    auto existing = installed(dir);
    auto hd = options.hd;
    if (!reopen && !hd.audio && !hd.textures && hd.pack.empty()) hd = settings(lastProfile(dir));
    if (reopen || options.setup || existing.empty()) {
        Setup setup(dir, existing, hd);
        if (!reopen) {
            std::vector<fs::path> paths;
            if (!options.recipe.empty()) paths.push_back(nativePath(options.recipe));
            if (!options.path.empty()) paths.push_back(nativePath(options.path));
            else if (existing.empty()) {
                std::error_code ec;
                if (fs::is_directory("POWERDS", ec)) paths.emplace_back("POWERDS");
            }
            setup.select(std::move(paths));
        }
        if (!showSetup(setup) || !setup.accepted()) return false;
        existing = std::move(setup.library);
        hd = settings(lastProfile(dir));
        hd.pack = options.hd.pack;
    }
    root = dir;
    disks = std::move(existing);
    options.path.clear();
    options.hd = std::move(hd);
    return true;
}

} // namespace id4::setup
