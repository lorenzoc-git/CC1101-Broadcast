#pragma once
#include <Arduino.h>

static const uint8_t RF_MODE_AM  = 0;
static const uint8_t RF_MODE_NFM = 1;

#ifndef RF_MODE
#define RF_MODE RF_MODE_NFM  // set to AM/NFM
#endif

static const uint32_t PCM_SAMPLE_RATE_HZ = 8000;
static const char *PCM_PATH = "/audio.pcm";

// Boot / reset defaults (Serial `reset` restores these)
static const uint32_t RF_TARGET_HZ = 430600000UL;       // freq Hz
static const int32_t RF_CRYSTAL_CORR_HZ = 14000;        // crystal trim (+Hz)
static const uint32_t RF_BANDWIDTH_HZ_SET = 500000;     // signal bandwidth (Hz)
static const uint32_t RF_BANDWIDTH_PAD_HZ = 6500;       // internal pad (do not change lightly)
static const uint32_t RF_AUDIO_BW_HZ = 4000;            // audio LPF; must be < half of effective BW

// Runtime values — start as the constants above; change live via Serial
inline uint8_t &rfMode() {
  static uint8_t v = (uint8_t)RF_MODE;
  return v;
}
inline uint32_t &rfTargetHz() {
  static uint32_t v = RF_TARGET_HZ;
  return v;
}
inline uint32_t &rfBandwidthHzSet() {
  static uint32_t v = RF_BANDWIDTH_HZ_SET;
  return v;
}
inline uint32_t &rfAudioBwHz() {
  static uint32_t v = RF_AUDIO_BW_HZ;
  return v;
}

inline void rfRuntimeResetToConfig() {
  rfMode() = (uint8_t)RF_MODE;
  rfTargetHz() = RF_TARGET_HZ;
  rfBandwidthHzSet() = RF_BANDWIDTH_HZ_SET;
  rfAudioBwHz() = RF_AUDIO_BW_HZ;
}

// Effective BW used by modulator (same as old RF_BANDWIDTH_HZ)
inline uint32_t rfBandwidthHz() {
  return rfBandwidthHzSet() + RF_BANDWIDTH_PAD_HZ;
}
