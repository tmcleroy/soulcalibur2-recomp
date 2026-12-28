// SPDX-License-Identifier: GPL-3.0-or-later
// The Suits page: swimsuits for six of the fighters, made from the player's own Dead or Alive Xtreme Beach Volleyball
// disc by a program of its own beside the launcher (suitmaker/), into <player's folder>/suits: suits.pack, and
// swimsuits-root.olk, which the game reads in place of the disc's root.olk (--suits, docs/suits.md). The discs are only
// read. A build stopped, or cut short, goes on where it was.

#include "suits_page.h"

#include "guest_page.h"
#include "layout.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>

namespace {

namespace fs = std::filesystem;
using layout::Card;
using layout::row;
using ui::Kind;

// A few first: two that all six have
constexpr const char *kFew = "25,219";

struct State {
    std::mutex lock;
    std::string picked, error;      // a disc the dialog gave; why the last build ended early, or ""
    std::string last;               // the maker's last line, for an error
    SDL_Process *process = nullptr; // (under lock)
    std::atomic<bool> dialog{false}, building{false}, stopping{false};
    std::atomic<int> done{0}, total{0};
    std::thread worker;
    ~State() {
        stop();                     // (closing the launcher stops a build: the next one goes on from there)
        if (worker.joinable()) worker.join();
    }
    void stop() {
        std::lock_guard<std::mutex> guard(lock);
        stopping = true;
        if (process) SDL_KillProcess(process, false);
    }
};

State &state() {
    static State s;
    return s;
}

bool is_file(const fs::path &path) {
    std::error_code error;
    return fs::is_regular_file(path, error);
}

// The program that makes them, in suitmaker/ beside the launcher (SDL's base path: in an app on macOS its Resources
// folder): one program on macOS, elsewhere a Python of its own and its script. Empty: this build has none.
std::vector<std::string> maker() {
    const char *base = SDL_GetBasePath();
    if (!base) return {};
    const fs::path folder = fs::u8path(base) / "suitmaker", script = folder / "make_suits.py";
#ifdef _WIN32
    const fs::path python = folder / "python" / "python.exe";
#else
    const fs::path python = folder / "python" / "bin" / "python3";
    if (is_file(folder / "suitmaker")) return {(folder / "suitmaker").u8string()};
#endif
    if (is_file(python) && is_file(script)) return {python.u8string(), script.u8string()};
    return {};
}

fs::path suits_folder(const fs::path &folder) { return folder / "suits"; }
bool made(const fs::path &folder) {
    return is_file(suits_folder(folder) / "suits.pack") && is_file(suits_folder(folder) / "swimsuits-root.olk");
}

// Suits in the pack (its header, runtime/sc2_suits.cpp)
int count_in(const fs::path &pack) {
    std::ifstream f(pack, std::ios::binary);
    char magic[8] = {};
    unsigned char n[4] = {};
    if (!f.read(magic, 8) || std::string(magic, 8) != "SC2SUIT1" || !f.read(reinterpret_cast<char *>(n), 4)) return 0;
    return n[0] | n[1] << 8 | n[2] << 16 | n[3] << 24;
}

// What the suits' root.olk was made over: the guests' file by its size and time, or none
std::string base_stamp(const std::string &guests) {
    if (guests.empty()) return "disc";
    std::error_code error;
    const fs::path file = fs::u8path(guests);
    return "guests " + std::to_string(fs::file_size(file, error)) + " " +
           std::to_string(static_cast<long long>(fs::last_write_time(file, error).time_since_epoch().count()));
}
std::string stamp_of(const fs::path &folder) {
    std::ifstream f(suits_folder(folder) / "base.txt");
    std::string line;
    std::getline(f, line);
    return line;
}
void write_stamp(const fs::path &folder, const std::string &stamp) {
    std::ofstream(suits_folder(folder) / "base.txt") << stamp << "\n";
}

std::string lower_extension(const std::string &path) {
    std::string e = fs::u8path(path).extension().u8string();
    for (char &c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return e;
}
bool is_image(const std::string &path) {
    const std::string e = lower_extension(path);
    return e == ".iso" || e == ".xiso";
}
// A disc's image, or the folder its files are in
std::string disc_source(const std::string &file) {
    return is_image(file) ? file : fs::u8path(file).parent_path().u8string();
}
std::string guests_of(const fs::path &folder, const std::string &game_file) {
    const std::vector<std::string> args = GuestArguments(folder, game_file);
    return args.size() == 2 ? args[1] : std::string();
}

// Runs the maker, its lines read as they come: its exit code, or -1 (it did not start)
int run(const std::vector<std::string> &args) {
    State &s = state();
    std::vector<const char *> argv;
    for (const std::string &a : args) argv.push_back(a.c_str());
    argv.push_back(nullptr);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char **>(argv.data()));
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    SDL_Process *process = nullptr;
    {
        std::lock_guard<std::mutex> guard(s.lock);
        if (!s.stopping) process = s.process = SDL_CreateProcessWithProperties(props);
    }
    SDL_DestroyProperties(props);
    if (!process) return -1;
    SDL_IOStream *out = SDL_GetProcessOutput(process);
    std::string line;
    int code = -1;
    for (;;) {
        char buffer[512];
        const size_t got = out ? SDL_ReadIO(out, buffer, sizeof buffer) : 0;
        for (size_t i = 0; i < got; ++i) {
            if (buffer[i] != '\n' && buffer[i] != '\r') {
                line += buffer[i];
                continue;
            }
            int done = 0, total = 0;
            if (std::sscanf(line.c_str(), " %d of %d ", &done, &total) == 2) {
                s.done = done;
                s.total = total;
            } else if (std::sscanf(line.c_str(), "%*d suits, %d to build", &total) == 1) {
                s.total = total;
            } else if (!line.empty()) {
                std::lock_guard<std::mutex> guard(s.lock);
                s.last = line;
            }
            line.clear();
        }
        if (got) continue;
        if (SDL_WaitProcess(process, false, &code)) break;
        SDL_Delay(100);
    }
    std::lock_guard<std::mutex> guard(s.lock);
    if (!line.empty()) s.last = line;
    SDL_DestroyProcess(process);
    s.process = nullptr;
    return code;
}

void start(launcher::PageContext &page, bool all) {
    State &s = state();
    if (s.building) return;
    if (s.worker.joinable()) s.worker.join();
    const std::string game_file = page.prefs.get("game", "disc"), guests = guests_of(page.folder, game_file);
    std::vector<std::string> args = maker();
    args.insert(args.end(), {"--xbv", disc_source(page.prefs.get("suits", "disc")), "--sc2", disc_source(game_file), "--out",
        suits_folder(page.folder).u8string()});
    if (!all) args.insert(args.end(), {"--suits", kFew});
    else args.push_back("--tidy");   // (with every suit made there is nothing left to go on with)
    if (!guests.empty()) args.insert(args.end(), {"--base", guests});
    s.building = true;
    s.stopping = false;
    s.done = s.total = 0;
    {
        std::lock_guard<std::mutex> guard(s.lock);
        s.error.clear();
        s.last.clear();
    }
    s.worker = std::thread([args, folder = page.folder, stamp = base_stamp(guests)] {
        State &s = state();
        std::error_code ignored;
        fs::create_directories(suits_folder(folder), ignored);
        const int code = run(args);
        if (made(folder) && code == 0) write_stamp(folder, stamp);
        {
            std::lock_guard<std::mutex> guard(s.lock);
            if (code != 0 && !s.stopping) s.error = s.last.empty() ? "The suits could not be made." : s.last;
        }
        s.building = false;
    });
}

void choose(launcher::PageContext &page) {
    State &s = state();
    s.dialog = true;
    static const SDL_DialogFileFilter filter = {"Xbox disc image, or datahdd.afs among the disc's files", "iso;xiso;afs"};
    SDL_ShowOpenFileDialog(
        [](void *, const char *const *files, int) {
            State &st = state();
            if (files && files[0]) {
                std::lock_guard<std::mutex> guard(st.lock);
                st.picked = files[0];
            }
            st.dialog = false;
        },
        nullptr, page.window, &filter, 1, nullptr, false);
}

void take(launcher::PageContext &page, const std::string &path) {
    page.prefs.set("suits", "disc", path);
    page.prefs.save();
}

} // namespace

bool SuitsAvailable() { return !maker().empty(); }

void SuitsPage(launcher::PageContext &page) {
    State &s = state();
    const ui::Palette &p = ui::palette();
    std::string error;
    {
        std::lock_guard<std::mutex> guard(s.lock);
        if (!s.picked.empty()) {
            take(page, s.picked);
            s.picked.clear();
            s.error.clear();
        }
        error = s.error;
    }
    layout::heading("Swimsuits",
                    "With your own Dead or Alive Xtreme Beach Volleyball disc for the Xbox, Taki, Sophitia, Cassandra, "
                    "Mina, Xianghua and Ivy get its swimsuits. RB lists them on character select, the right stick changes "
                    "them in a fight, and the in-game menu's Costume tab turns them all off. They are made from your "
                    "discs, which are only read.",
                    page.width);
    const std::string game_file = page.prefs.get("game", "disc"), disc = page.prefs.get("suits", "disc");
    const bool european = !game_file.empty() && IsEuropeanDisc(game_file), have = made(page.folder);
    layout::label("YOUR DISC");
    Card card(page.width);
    row(page.width, disc.empty() ? "No disc chosen" : fs::u8path(disc).filename().u8string().c_str(),
        "Dead or Alive Xtreme Beach Volleyball (USA) for the Xbox, as a disc image (.iso), or the datahdd.afs among the "
        "disc's files. Drop it on this window or choose it.",
        110, 36, [&] {
            if (ui::button("Choose…##xbv", Kind::Secondary, 110.0f, !s.dialog && !s.building)) choose(page);
        });
    layout::inset_separator(page.width);
    const bool can = !disc.empty() && !game_file.empty() && !european && !s.building && !page.playing;
    const int count = have ? count_in(suits_folder(page.folder) / "suits.pack") : 0;
    std::string status = have ? std::to_string(count) + " suits made." : "Not made yet.";
    if (!error.empty()) status = error;
    if (s.building) {
        status = s.stopping ? "Stopping…"
                 : s.total > 0 ? std::to_string(int(s.done)) + " of " + std::to_string(int(s.total)) + " made. You can stop: the next build goes on from there."
                               : "Reading your discs…";
        row(page.width, "Making the suits", status.c_str(), 130, 36, [&] {
            if (ui::button("Stop##suits", Kind::Secondary, 130.0f, !s.stopping)) s.stop();
        });
        ui::gap(4);
        ui::progress_bar(ImGui::GetID("suits_progress"), float(s.done) / float(std::max(1, int(s.total))), page.width, ui::px(6));
    } else {
        row(page.width, "A few suits first", (status + " Two for each fighter, in a few minutes.").c_str(), 130, 36, [&] {
            if (ui::button("Make a few##suits", Kind::Secondary, 130.0f, can && count < 976)) start(page, false);
        });
        layout::inset_separator(page.width);
        row(page.width, "Every suit", "All 976. Can take an hour or more, and needs about 6 GB free while it works (3 GB after).", 130, 36, [&] {
            if (ui::button(count >= 976 ? "Make again##suits" : "Make all##suits", Kind::Primary, 130.0f, can)) start(page, true);
        });
    }
    card.end();
    const char *hint = game_file.empty() ? "Choose your Soulcalibur II disc on the Game page first."
                       : european        ? "The suits need the USA disc of Soulcalibur II: they were never made for the European one."
                                         : nullptr;
    if (hint) {
        ui::gap(10);
        ui::text(hint, ui::Font::Regular, ui::size::kDetail, p.secondary);
    }
}

void SuitsDrop(launcher::PageContext &page, const char *path) {
    if (!state().building) take(page, path);
}

bool SuitsBusy() { return state().building || state().dialog; }

std::vector<std::string> SuitsArguments(const fs::path &folder, const std::string &game_file, const std::string &guests) {
    if (!made(folder) || state().building || IsEuropeanDisc(game_file)) return {};
    const fs::path root = suits_folder(folder) / "swimsuits-root.olk";
    const std::string stamp = base_stamp(guests);
    if (stamp != stamp_of(folder)) {
        // (over the guests as they are now, or the disc's own from the maker's copy or the disc's files)
        const fs::path beside = fs::u8path(game_file).parent_path() / "root.olk";
        const std::string base = !guests.empty() ? guests : is_image(game_file) ? game_file : beside.u8string();
        state().stopping = false;
        std::vector<std::string> args = maker();
        if (args.empty()) return {};
        args.insert(args.end(), {"root", base, (suits_folder(folder) / "suits.pack").u8string(), root.u8string()});
        if (run(args) != 0) return {};
        write_stamp(folder, stamp);
    }
    return {"--suits", root.u8string()};
}
