// The real library scan over generated files: a finished build stays listed (and playable) when its original dump is gone.
// Configure launcher with -DPNL_TEST_LIBRARY=ON in a separate build directory, then run ctest.
#define main launcher_main
#include "../launcher/src/ui.cpp"
#undef main
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <unistd.h>

namespace fs = std::filesystem;
static void check(bool ok, const char *reason) {
    if (!ok) throw std::runtime_error(reason);
}

static void test_installed(const std::string &base) {
    const std::string tid = "0100000000000001", builds = base + "/builds", title = builds + "/" + tid;
    C.kv["games_dir"] = base + "/empty";
    C.kv["builds_dir"] = builds;
    P.cache = base + "/cache";
    P.data = base + "/data";
    P.engine_version = "current";
    CAT.by_tid[tid] = {tid, "Test", {{"1.1", 65536}}, false};
    mkdirs(P.cache); mkdirs(P.data); mkdirs(C.get("games_dir"));
    const auto pack = title + "/" + tid + "-work/android-pack";
    mkdirs(pack);
    write_file(title + "/test.nup", "fixture");
    write_file(pack + "/pack.tsv", "title_id\t" + tid + "\nversion\t65536\nromfs\ttest.nup:base/romfs\n");
    auto scan = [] {
        LIB.rescan();
        for (int i = 0; i < 500 && LIB.scanning; ++i) usleep(10000);
        check(!LIB.scanning, "scan timed out");
        return LIB.snapshot();
    };
    check(scan().empty(), "unfinished package listed");
    write_file(title + "/.pnl-built", "previous 65536\n");
    auto games = scan();
    check(games.size() == 1 && games[0].is_nup && games[0].version == 65536 &&
          games[0].state == GameState::NeedsRebuild && games[0].base == title + "/test.nup",
          "older package missing from library");
    write_file(title + "/.pnl-built", "current 65536\n");
    check(scan().at(0).state == GameState::Ready, "current package not ready");
    fs::remove(title + "/test.nup");
    check(scan().empty(), "missing package listed");
}

// Players (issue #13): the list, whose folder saves go to, and what a game's process is given
static void test_players(const std::string &base) {
    P.data = base + "/pdata"; P.config = base + "/pconf"; P.logs = base + "/plogs"; P.bin = base + "/pbin"; P.engine = base + "/peng"; P.python = base + "/pbin/py"; P.share = base + "/pshare";
    for (auto &d : {P.data, P.config, P.logs, P.bin, P.engine, P.share, P.data + "/saves/01"}) mkdirs(d);
    write_file(P.data + "/saves/01/a", "first's");
    std::string why, kept, out = base + "/ran";
    check(players().size() == 1 && player_now().label() == "Player 1" && player_data() == P.data && !player_ask(), "one player: as before");
    check(!player_add("  ", why) && !player_add("player 1", why), "empty or taken name");
    check(player_add("Zo\u00eb & Co", why) && player_add("../../x", why) && player_add("zoe", why) && player_add("Zoe!", why), "add");
    auto v = players(); check(v.size() == 5 && v[1].colour == 1 && v[4].colour == 4 && v[1].id == "zo-co" && v[2].id == "x" && v[3].id == "zoe" && v[4].id == "zoe-2", "ids");
    check(player_ask() && player_now().id.empty(), "asks; the first until another is picked");
    check(player_clean(std::string(31, 'a') + "\u00eb") == std::string(31, 'a'), "cut between characters");
    check(!player_edit("x", "ZOE", 2, why) && player_edit("x", "Max", 5, why) && players()[2].colour == 5 && players()[2].name == "Max" && players()[2].id == "x", "rename keeps the folder");
    write_file(P.python, "#!/bin/sh\necho DM_ROMFS=x\n"); write_file(P.bin + "/peanuts-run", "#!/bin/sh\nenv | grep -E '^DM_(SAVE|USERS|USER)=' | sort > " + out + ".t; mv " + out + ".t " + out + "\n");
    chmod(P.python.c_str(), 0755); chmod((P.bin + "/peanuts-run").c_str(), 0755);
    Game g; g.tid = "0100000000000009"; g.name = "T"; g.pack_dir = base; g.nup = base + "/t.nup"; write_file(g.nup, "x");
    auto ran = [&] {
        unlink(out.c_str()); std::string log, err; pid_t pid = play_start(g, log, err); check(pid > 0, err.c_str());
        int rc = 0; for (int i = 0; i < 100 && !play_poll(pid, rc); i++) usleep(50000);
        return read_file(out);
    };
    check(ran() == "DM_SAVE=" + P.data + "/saves/" + g.tid + "\n", "the first player, unnamed: exactly as before");
    check(player_pick("zo-co") && ran() == "DM_SAVE=" + P.data + "/profiles/zo-co/saves/" + g.tid + "\nDM_USERS=78626c000000000153574e4154495645:Zo%C3%AB%20%26%20Co\n", "another player's own folder and name");
    check(!save_exists("01") && player_pick("") && save_exists("01"), "Game settings shows the player's own save");
    check(!player_force("nobody") && player_force("MAX") && player_now().id == "x" && C.get("player") == "" && !player_ask(), "--profile: this run only, no question");
    check(player_force("Player 1") && player_now().id.empty(), "--profile: the first player");
    write_file(P.data + "/profiles/x/saves/01", "keep"); C.set("player", "x");
    check(player_remove("x", kept) && read_file(kept + "/saves/01") == "keep" && players().size() == 4 && C.get("player") == "" && !player_remove("", kept), "removed: saves kept");
    check(player_edit("", "Ann", 7, why) && players()[0].colour == 7 && players()[0].name == "Ann" && player_data() == P.data && read_file(P.data + "/saves/01/a") == "first's", "the first player renamed: same saves");
}

int main() {
    char tmp[] = "/tmp/pnl-library-XXXXXX";
    check(mkdtemp(tmp) != nullptr, "mkdtemp");
    setenv("HOME", tmp, 1);
    try { test_installed(tmp); test_players(tmp); }
    catch (const std::exception &e) { std::fprintf(stderr, "FAIL: %s\n", e.what()); fs::remove_all(tmp); return 1; }
    fs::remove_all(tmp);
    std::puts("library: ok");
    return 0;
}
