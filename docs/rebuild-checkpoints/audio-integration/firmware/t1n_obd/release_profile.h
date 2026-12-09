#pragma once
// This candidate assumes Anthony's rewired scanner. Pin claims also fail
// compilation if the production constants no longer match this profile.
#ifndef T1N_REWIRED_AUDIO
#define T1N_REWIRED_AUDIO 1
#endif
#if T1N_REWIRED_AUDIO
#define T1N_RELEASE_PROFILE "rewired-abs23-touch-polled-audio-i2c1"
#else
#define T1N_RELEASE_PROFILE "current-abs7-touch23-audio-off"
#endif
