// The Android app (android/): what the launcher asks of Android in place of the Linux desktop. android/native/pnl_droid.cpp has the code; on Linux only kAndroid is used
#pragma once
#include <string>
#include <vector>
#include <sys/types.h>
namespace pn {
#ifdef __ANDROID__
inline constexpr bool kAndroid = true;
#else
inline constexpr bool kAndroid = false;
#endif
}
#ifdef __ANDROID__
namespace pn::droid {
std::vector<std::string> storage();                 // the internal storage (/storage/emulated/0), then each card
// Starts a game's process (GameActivity) with this environment, log and pack; the pid is that of pnl-wait, the launcher's child that stands for it. -1: why says so
pid_t game_spawn(const std::string &pack, const std::vector<std::string> &env, const std::string &log, std::string &why);
int game_signal(int sig);                           // to the game's own process (pnl-wait only stands for it)
void game_ended(const std::string &log);            // after pnl-wait ended: Android's own reason goes into the log when the game did not end by itself
int start_bottom(const std::string &map, const std::string &env, const std::string &log);   // 0 started, 3 no second screen, 1 not opened
bool open_url(const std::string &url);
void hold(const std::string &text);                 // a notification that keeps this process and the CPU going; "": over
std::string install_apk(const std::string &path);   // "" or what went wrong
std::string battery();                              // "<percent> <1 charging> <watts> <temperature>"
void copy_text(const std::string &t);
std::string take_play();                            // the title ID a frontend asked to start (or "file:<path>" of a game's file), once; "" none
void to_back();                                     // the app that started the game (a frontend) comes to the front again
void toast(const std::string &t);
}
#endif
