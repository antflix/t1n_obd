#pragma once
// Board profiles. The R12 PCB is the default build. The earlier hand-rewired
// scanner stays available with -DT1N_BOARD_R12=0, its pins unchanged. Pin
// claims also fail compilation if the production constants no longer match
// the selected profile (audible_pin_contract.h).
#ifndef T1N_BOARD_R12
#define T1N_BOARD_R12 1
#endif
#if T1N_BOARD_R12
// R12 keeps the rewired audio, polled touch and ABS TX on GPIO23.
#if defined(T1N_REWIRED_AUDIO) && !T1N_REWIRED_AUDIO
#error "The R12 profile requires T1N_REWIRED_AUDIO=1"
#endif
#ifndef T1N_REWIRED_AUDIO
#define T1N_REWIRED_AUDIO 1
#endif
#define T1N_RELEASE_PROFILE "r12-pcb-ign3-can28-lcdrst25-audio-i2c1"
// Online updates name the board they are built for (92_self_update.ino).
#define T1N_UPDATE_BOARD "p4-r12"
// R12-only signals. The firmware has no CAN driver yet: CAN TX is held
// recessive (HIGH) and CAN RX is an input. Ignition sense is read only.
static constexpr int T1N_IGNITION_SENSE_PIN=3;
static constexpr int T1N_CAN_TX_PIN=28, T1N_CAN_RX_PIN=30;
#else
#define T1N_UPDATE_BOARD "p4"
#ifndef T1N_REWIRED_AUDIO
#define T1N_REWIRED_AUDIO 1
#endif
#if T1N_REWIRED_AUDIO
#define T1N_RELEASE_PROFILE "rewired-abs23-touch-polled-audio-i2c1"
#else
#define T1N_RELEASE_PROFILE "current-abs7-touch23-audio-off"
#endif
#endif
