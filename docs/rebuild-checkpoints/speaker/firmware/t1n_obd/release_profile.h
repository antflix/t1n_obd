#pragma once
// Compile-time wiring contract. Never detect or remap a K-line at runtime.
#ifndef T1N_REWIRED_AUDIO
#define T1N_REWIRED_AUDIO 1
#endif
#if T1N_REWIRED_AUDIO
#define T1N_RELEASE_ID "1.10.51-p4-speaker-gpio23-r1"
#define T1N_RELEASE_PROFILE "rewired-abs23-touch-polled-audio-i2c1"
#else
#define T1N_RELEASE_ID "1.10.50-p4-alerts-current-r1"
#define T1N_RELEASE_PROFILE "current-abs7-touch23-audio-off"
#endif
