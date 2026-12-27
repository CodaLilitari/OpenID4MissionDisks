#include "desktop_setup.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace id4::setup {
namespace {

// One set of logical coordinates drives drawing, focus and hit testing.
constexpr std::array<Rect, 5> bounds = {{
    {64, 298, 223, 54}, {298, 298, 233, 54},
    {602, 251, 332, 92}, {602, 354, 332, 92}, {700, 550, 260, 62}
}};
constexpr unsigned white = 0xf1f9ff, light = 0xbad1e0, muted = 0x88a7bd;
constexpr unsigned mint = 0x69f6ca, gold = 0xffc56f, night = 0x061422;
constexpr unsigned deep = 0x0b2032, edge = 0x25455b;

unsigned blend(unsigned a, unsigned b, double t) {
    const int k = int(std::clamp(t, 0., 1.) * 256);
    return 0xff000000u |
        ((((a & 0xff00ffu) * (256 - k) + (b & 0xff00ffu) * k) >> 8) & 0xff00ffu) |
        ((((a & 0x00ff00u) * (256 - k) + (b & 0x00ff00u) * k) >> 8) & 0x00ff00u);
}

struct Ink {
    std::vector<uint32_t>& pixels;
    void dot(int x, int y, unsigned c, double alpha = 1) {
        if (unsigned(x) < panelWidth && unsigned(y) < panelHeight) {
            auto& p = pixels[y * panelWidth + x];
            p = blend(p, c, alpha);
        }
    }
    void box(Rect r, unsigned c, int radius = 0) {
        for (int y = 0; y < r.h; ++y) {
            const double dy = std::max(0., radius - std::min(y, r.h-1-y) - .5);
            const double cut = radius - std::sqrt(radius * radius - dy * dy);
            const int k = int(cut);
            auto offset = pixels.begin() + (r.y + y) * panelWidth + r.x;
            const auto left = offset[k], right = offset[r.w-1-k];
            std::fill(offset + k, offset + r.w - k, c | 0xff000000);
            if (cut > k) {
                // Use the surrounding ink at the antialiased corner.
                offset[k] = blend(c, left, cut-k);
                offset[r.w-1-k] = blend(c, right, cut-k);
            }
        }
    }
    void line(double x0, double y0, double x1, double y1, unsigned c, double w = 1) {
        const auto dx = x1-x0, dy = y1-y0;
        const int n = std::max(1, int(std::ceil(std::max(std::abs(dx), std::abs(dy)))));
        for (int i = 0; i <= n; i++) {
            const double x = x0 + dx*i/n, y = y0 + dy*i/n;
            for (int j = int(y-w); j <= y+w; ++j)
                for (int k = int(x-w); k <= x+w; ++k)
                    dot(k, j, c, w - std::hypot(x-k, y-j));
        }
    }
    void disc(double x, double y, double r, unsigned c) {
        for (int j = int(y-r-1); j < y+r+1; ++j)
            for (int k = int(x-r-1); k < x+r+1; ++k)
                dot(k, j, c, r+.5 - std::hypot(x-k, y-j));
    }
    void card(Rect r, unsigned fill, unsigned border, int radius = 12) {
        box(r, border, radius);
        box({r.x+1,r.y+1,r.w-2,r.h-2}, fill, radius-1);
    }
};

// Procedural orbital chart. The globe and its tilted coordinate grid,
// orbital tracks and starfield are player artwork independent of the disks.
std::vector<uint32_t> backdrop() {
    constexpr double pi = 3.141592653589793;
    std::vector<uint32_t> sky(panelWidth * panelHeight, night | 0xff000000);
    Ink ink{sky};
    unsigned seed = 1996;
    auto random = [&] { seed = 1664525u * seed + 1013904223u; return (seed >> 8) / 16777216.; };
    for (int y = 0; y < 360; ++y) {
        for (int x = 0; x < panelWidth; ++x) {
            const auto halo = std::hypot((x-760)*.6, y-128);
            ink.dot(x, y, 0x13425b, std::max(0., 1.-halo/290) * std::min(1., (360-y)/150.));
        }
    }
    for (int i = 0; i < 480; ++i) {
        const int x = int(random()*panelWidth), y = int(random()*230);
        const double s = random();
        ink.dot(x, y, white, s * (x < 520 ? .17 : .77));
        if (s > .982 && x > 520) {
            ink.line(x-2,y,x+2,y,0xb6f5f7);
            ink.line(x,y-2,x,y+2,0xb6f5f7);
        }
    }
    constexpr double cx = 776, cy = 175, r = 149;
    for (int y = 23; y <= 250; ++y) {
        for (int x = 624; x <= 928; ++x) {
            double u = (x-cx)/r, v = (y-cy)/r;
            double dist = std::hypot(u,v);
            if (dist > 1.015) continue;
            const double t = u*.94 - v*.341, s = v*.94 + u*.341;
            const double z = std::sqrt(std::max(0.,1-dist*dist));
            const double lat = std::asin(std::clamp(s,-1.,1.)), lon = std::atan2(t,z);
            const double edgeLight = std::exp(-z*9) * std::max(.1, -.58*u-.8*v);
            unsigned color = blend(0x061928, 0x156183, std::max(0., -.64*u-.66*v-.25*z));
            const double grid = std::min(std::abs(std::sin(lat*15)) * std::cos(lat),
                                         std::abs(std::sin(lon*15))*std::cos(lat));
            color = blend(color, 0x51ccb9, .48 * std::clamp(1-grid*10,0.,1.));
            color = blend(color, mint, edgeLight);
            ink.dot(x,y,color,1.2-(dist-1)*r);
        }
    }
    for (int i = 0; i < 420; ++i) {
        const double a = -pi + i*pi/420;
        const bool tick = (i%10 == 0);
        const auto from = tick ? 155. : 157.;
        ink.line(cx+from*std::cos(a),cy+from*std::sin(a),
                 cx+160*std::cos(a),cy+160*std::sin(a),tick ? 0x86d6cd : 0x2b5968);
    }
    for (int i = 0; i < 2; ++i) {
        double xx = 0, yy = 0;
        for (int k = 0; k <= 600; ++k) {
            const double a = k*2*pi/600;
            const double x = cx + (i ? 207. : 257.) * std::cos(a);
            const double y = cy + (i ? 64. : 45.) * std::sin(a) - (x-cx)*(i ? -.46 : .34);
            const bool visible = std::hypot(x-cx, y-cy) >= r || std::sin(a) >= 0;
            if (k && visible) ink.line(xx, yy, x, y, i ? 0x4daeaa : 0x6797bc);
            xx = x; yy = y;
        }
    }
    ink.disc(950, 83, 10, 0x255163);
    ink.disc(950, 83, 6, gold);
    ink.disc(950, 83, 3, night);
    // An offset four-point star and flight bars repeat on Android.
    for (int i = -13; i <= 13; ++i) {
        const auto k = int(14 * std::pow(1-std::abs(i)/14., 2.2));
        ink.box({53-k, 40+i, 1+2*k, 1}, mint);
    }
    ink.line(61,32,65,28,gold,1.75);
    return sky;
}

std::string number(int n) {
    return (n < 10 ? "0" : "") + std::to_string(n);
}
} // namespace

Button Setup::at(int x, int y) const {
    for (size_t i = 0; i < bounds.size(); ++i)
        if (bounds[i].contains(x,y) && enabled(Button(i))) return Button(i);
    return Button::inactive;
}

bool Setup::redraw() {
    if (!dirty) return false;
    dirty = false;
    static const auto sky = backdrop();
    frame.pixels = sky;
    frame.labels.clear();
    Ink ink{frame.pixels};
    auto label = [&](Rect r, std::string s, unsigned c = white, int size = 16,
                     bool bold = false, bool mono = false, bool center = false) {
        frame.labels.push_back({r, std::move(s), c, size, bold, mono, center});
    };
    auto small = [&](int x, int y, const std::string& s, unsigned c) {
        label({x,y,380,22},s,c,14,true,true);
    };
    auto active = [&](Button b) { return enabled(b) && (hot == b || focus == b); };
    const int count = int(sources.size());
    const bool busy = job != Job::idle;
    label({80,26,470,28}, "OPEN ID4    /    MISSION CONTROL", mint, 15, true, true);
    label({38,59,580,61}, "Mission Disk setup", white, 47, true);
    label({41,124,555,33}, "Build a local library from your original Mission Disks.", light, 19);
    ink.card({40,179,515,324},deep,edge,16);
    ink.card({578,179,381,324},deep,edge,16);
    small(64,208,"01",mint);
    small(602,208,"02",mint);
    label({102,200,418,38},"Select originals",white,24,true);
    label({640,200,292,38},"Choose upgrades",white,24,true);
    label({64,244,465,27},"Drop a POWERDS folder or individual EXE files here.",light,16);
    label({64,269,466,22},"You can also paste a path with Ctrl+V.",muted,15);
    for (auto b : {Button::folder, Button::files}) {
        auto r = bounds[int(b)];
        bool folder = b == Button::folder;
        unsigned accent = busy ? muted : active(b) ? white : mint;
        ink.card(r,active(b) ? 0x164a51 : 0x10303f,active(b) ? mint : 0x327575,9);
        const int x = r.x+22, y = r.y+18;
        if (folder) {
            ink.box({x,y-1,10,5},accent,2);
            ink.box({x,y+2,23,16},accent,2);
            ink.box({x+2,y+5,19,11},deep,1);
        } else {
            ink.box({x+3,y-2,16,20},accent,2);
            ink.box({x+5,y,12,16},deep,1);
            ink.box({x+7,y+4,8,2},accent);
            ink.box({x+7,y+8,6,2},accent);
        }
        label({x+36,r.y,r.w-74,r.h},folder ? "Choose folder" : "Choose files",busy ? muted : white,17,true);
    }
    ink.box({64,375,467,1},edge);
    small(64,391,"VERIFIED DISKS",muted);
    label({415,389,116,26},number(count)+" / 11",count ? mint : muted,16,true,true,true);
    for (int i = 1; i <= 11; ++i) {
        bool has = std::any_of(sources.begin(),sources.end(),[&](const Input& in){
            return in.disk->diskNumber == i;
        });
        Rect r{64+43*(i-1),426,37,44};
        ink.card(r, has ? 0x0c393e : 0x091928, has ? 0x287562 : edge,6);
        label(r,number(i),has ? mint : muted,16,true,true,true);
    }
    for (auto b : {Button::picture, Button::sound}) {
        auto r = bounds[int(b)];
        bool image = b == Button::picture;
        bool on = image ? picture : sound;
        unsigned accent = on ? mint : muted;
        ink.card(r,on ? 0x0d353e : 0x091b2c,active(b) ? white : on ? 0x3aa78c : edge,10);
        int x = r.x + 16, y = r.y + 34;
        if (image) {
            for (int i = 0; i < 4; ++i)
                ink.box({x+13*(i%2), y+13*(i/2),10,10},i == 1 && on ? gold : accent,2);
        } else {
            constexpr int lengths[] = {4,8,14,6,11,4};
            for (int i = 0; i < 6; ++i)
                ink.box({x+4*i,y+12-lengths[i],2,2*lengths[i]},accent,1);
        }
        label({x+39,r.y+15,190,32},image ? "HD textures" : "HD sound",white,19,true);
        label({x+39,r.y+48,213,25},image ? "2× picture resolution" : "48 kHz playback",light,15);
        ink.box({r.x+264,r.y+32,50,28},on ? mint : 0x355064,14);
        ink.disc(r.x+(on ? 300 : 277),r.y+46,10,on ? night : light);
    }
    label({602,455,332,34},(picture || sound) ? "Built offline from verified originals." :
          "Original picture and sound selected.", muted,15);

    const bool alert = !error.empty();
    std::string title, message;
    unsigned accent = mint;
    double fraction = 0;
    if (busy) {
        title = stop ? "Stopping safely" : job == Job::checking ? "Checking originals" :
                progress.disk ? "Disk " + number(progress.disk) + "   /   " + progress.phase : "Preparing library";
        message = job == Job::checking ? "Comparing each file with the disk catalog." :
            std::to_string(progress.completed) + " of " + std::to_string(count) + " disks prepared";
        if (progress.total) fraction = double(progress.completed)/progress.total;
    } else if (alert) {
        accent = gold;
        title = "Check your selection";
        message = error;
    } else if (ready) {
        title = "Your library is ready";
        message = "The player will remember these settings and your verified disks.";
        fraction = 1;
    } else {
        title = count ? std::to_string(count) + (count == 1 ? " disk verified" : " disks verified")
                      : "Waiting for original disks";
        accent = count ? mint : gold;
        message = !detail.empty() ? detail : count ? "Setup saves a private copy and extracts the original art and sound."
                                                 : "One disk is enough. You can add more later.";
    }
    ink.box({40,524,920,3},edge);
    if (fraction > 0) ink.box({40,524,int(920*fraction),3},mint);
    ink.disc(48,563,5,accent);
    label({65,546,624,33},title,white,19,true);
    label({40,579,642,47},message,alert ? gold : light,15);
    auto r = bounds[int(Button::prepare)];
    const bool enabledNow = enabled(Button::prepare);
    auto color = busy ? gold : active(Button::prepare) ? 0x9cffdf : mint;
    if (enabledNow && active(Button::prepare))
        ink.card({r.x-4,r.y-4,r.w+8,r.h+8},night,color,14);
    ink.box(r,enabledNow ? color : 0x1e394a,10);
    label(r,busy ? "Stop setup" : ready ? "Open library" : "Prepare library",
          enabledNow ? night : 0x93aebe,19,true,false,true);
    return true;
}
} // namespace id4::setup
