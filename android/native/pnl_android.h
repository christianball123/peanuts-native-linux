// What peanuts-run's shared sources ask of Android (pnl_game_android.c)
#pragma once
void pnl_android_begin(void);
void pnl_android_imu(int (*sample)(float acc[3], float gyro[3]));   // sample: 0 ends it
int pnl_android_has_vibrator(void);
void pnl_android_vibrate(float amplitude, int ms);
int pnl_android_ask(const char *title, const char *sub, const char *guide, const char *initial, int max_chars, int min_chars, char *out, int cap);
int pnl_android_bottom(const char *map, const char *log);
void pnl_android_exit(int code) __attribute__((noreturn));
int pnl_android_battery(int *percent, int *charging, float *watts, int *celsius);   // 0: Android does not say
