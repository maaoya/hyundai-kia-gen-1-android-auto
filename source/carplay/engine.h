/* What the app (app/hkaa.c, Herbert.exe) and its two engines tell each other: a block of shared memory for each engine, both with the same layout. GPL-3.0.
 * The layout is that of the Android Auto engine (Hyundai-Gen15-AA-Mod, GPL-3.0, (C) kvonloraque, radio/service/navctl.h). "talk" is new and only CarPlay's. */
#ifndef ENGINE_H
#define ENGINE_H
#define NAVCTL_MAGIC 0x3156414EUL
enum { CAR_NONE, CAR_LOADING, CAR_WAIT_PHONE, CAR_PREPARE, CAR_CONNECTING, CAR_LIVE, CAR_ENDED, CAR_RETRY, CAR_REPLUG, CAR_ERROR };
typedef struct {
    volatile DWORD magic, want_visible, cmd_start, cmd_end, menu_player, menu_service;      /* want_visible: the picture belongs on the screen now. cmd_...: counters, connect / disconnect. menu_...: counters, the phone wants the car's own page */
    volatile DWORD state, detail, beat, sessions, player, audio_mode, hint, clock_mode, video_30, go_maps, assist;      /* state: CAR_..., detail 2 = look at the phone, 3 = CarPlay: "Trust This Computer?", 4 = CarPlay: the first start takes longer, 90 = files are missing. beat: GetTickCount of its last sign */
    volatile DWORD play, phone_first, key, key_n, no_music, night, kia, car;                /* play: counter, music comes from the phone now while the radio plays something else */
    volatile DWORD talk, phone_time, phone_time_at, reserved[4];                            /* talk: 1 = a call or Siri: the radio is to be silent as long as it lasts. phone_time: the iPhone's clock, seconds since 1 January 2000, world time, at GetTickCount phone_time_at; only if the radio had no time */
} NAVCTL;
#define ANDROID_MEMORY L"HyundaiNavCtl1"
#define CARPLAY_MEMORY L"HKCarPlayCtl1"
#define CARPLAY_WINDOW L"HKCarPlayPicture"                                   /* class of the window with CarPlay's picture */
#endif
