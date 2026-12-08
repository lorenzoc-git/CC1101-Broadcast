//black magic
#pragma once

#include <Arduino.h>
#include <SPI.h>
#include "pins.h"
#include "pcm_config.h"


namespace Cc1101 {

enum : uint8_t {
  IOCFG0   = 0x02,
  FIFOTHR  = 0x03,
  PKTLEN   = 0x06,
  PKTCTRL1 = 0x07,
  PKTCTRL0 = 0x08,
  ADDR     = 0x09,
  CHANNR   = 0x0A,
  FSCTRL1  = 0x0B,
  FSCTRL0  = 0x0C,
  FREQ2    = 0x0D,
  FREQ1    = 0x0E,
  FREQ0    = 0x0F,
  MDMCFG4  = 0x10,
  MDMCFG3  = 0x11,
  MDMCFG2  = 0x12,
  MDMCFG1  = 0x13,
  MDMCFG0  = 0x14,
  DEVIATN  = 0x15,
  MCSM2    = 0x16,
  MCSM1    = 0x17,
  MCSM0    = 0x18,
  FOCCFG   = 0x19,
  BSCFG    = 0x1A,
  AGCCTRL2 = 0x1B,
  AGCCTRL1 = 0x1C,
  AGCCTRL0 = 0x1D,
  FREND1   = 0x21,
  FREND0   = 0x22,
  FSCAL3   = 0x23,
  FSCAL2   = 0x24,
  FSCAL1   = 0x25,
  FSCAL0   = 0x26,
  TEST2    = 0x2C,
  TEST1    = 0x2D,
  TEST0    = 0x2E,
  VERSION  = 0x31 | 0xC0,
  MARCSTATE= 0x35 | 0xC0,
};

enum : uint8_t {
  SRES  = 0x30,
  SCAL  = 0x33,
  STX   = 0x35,
  SIDLE = 0x36,
  SFTX  = 0x3B,
};

enum Mode : uint8_t {
  MODE_AM = 0,   
  MODE_NFM = 1,  
};

static const uint8_t WRITE_BURST = 0x40;

// CC1101 datasheet max for ~433 MHz: PATABLE 0xC0 ≈ +10 dBm
static const uint8_t PA_MAX = 0xC0;

// f_carrier = FREQ * f_xosc / 2^16  (assume 26 MHz crystal)
static const uint32_t F_XOSC_HZ = 26000000UL;

inline uint32_t freqBaseWord() {
  return (uint32_t)(
      ((uint64_t)((int64_t)rfTargetHz() + (int64_t)RF_CRYSTAL_CORR_HZ) * 65536ULL) /
      (uint64_t)F_XOSC_HZ);
}

// Convert Hz → CC1101 FREQ LSBs (≈ F_XOSC/65536 Hz each)
inline int32_t hzToFreqLsb(uint32_t hz) {
  return (int32_t)(((uint64_t)hz * 65536ULL + (F_XOSC_HZ / 2ULL)) / (uint64_t)F_XOSC_HZ);
}

// 2-pole low-pass (cascaded 1-pole) — sharper skirts than a single pole
inline float audioLpf(float x, float fc) {
  static float y1 = 128.0f;
  static float y2 = 128.0f;
  if (fc < 100.0f) {
    fc = 100.0f;
  }
  const float nyq = float(PCM_SAMPLE_RATE_HZ) * 0.5f - 1.0f;
  if (fc > nyq) {
    fc = nyq;
  }
  const float dt = 1.0f / float(PCM_SAMPLE_RATE_HZ);
  const float rc = 1.0f / (2.0f * 3.14159265f * fc);
  const float a = dt / (rc + dt);
  y1 += a * (x - y1);
  y2 += a * (y1 - y2);
  return y2;
}

// Peak NFM deviation from occupied BW (Carson): BW = 2*(Δf + fm)
inline uint32_t nfmDeviationHz() {
  const uint32_t fm = rfAudioBwHz();
  const uint32_t bw = rfBandwidthHz();
  if (bw <= 2U * fm) {
    return 1000;
  }
  return (bw / 2U) - fm;
}

inline void csLow()  { digitalWrite(PIN_CC1101_CSN, LOW); }
inline void csHigh() { digitalWrite(PIN_CC1101_CSN, HIGH); }

inline uint8_t strobe(uint8_t cmd) {
  csLow();
  uint8_t s = SPI.transfer(cmd);
  csHigh();
  return s;
}

inline void writeReg(uint8_t addr, uint8_t value) {
  csLow();
  SPI.transfer(addr);
  SPI.transfer(value);
  csHigh();
}

inline uint8_t readStatus(uint8_t addr) {
  csLow();
  SPI.transfer(addr);
  uint8_t v = SPI.transfer(0);
  csHigh();
  return v;
}

inline void writeBurst(uint8_t addr, const uint8_t *data, size_t len) {
  csLow();
  SPI.transfer(addr | WRITE_BURST);
  for (size_t i = 0; i < len; ++i) {
    SPI.transfer(data[i]);
  }
  csHigh();
}

inline void setFreqWord(uint32_t word) {
  uint8_t buf[3] = {
      uint8_t((word >> 16) & 0xFF),
      uint8_t((word >> 8) & 0xFF),
      uint8_t(word & 0xFF),
  };
  writeBurst(FREQ2, buf, 3);
}

inline void reset() {
  csHigh();
  delayMicroseconds(50);
  csLow();
  delayMicroseconds(50);
  csHigh();
  delayMicroseconds(50);
  strobe(SRES);
  delay(1);
}

inline void idle() {
  strobe(SIDLE);
  while ((readStatus(MARCSTATE) & 0x1F) != 0x01) {
    delayMicroseconds(100);
  }
}

inline bool begin(Mode mode) {
  pinMode(PIN_CC1101_CSN, OUTPUT);
  pinMode(PIN_CC1101_GDO0, OUTPUT);
  digitalWrite(PIN_CC1101_GDO0, HIGH);
  csHigh();

  SPI.begin(PIN_CC1101_SCK, PIN_CC1101_MISO, PIN_CC1101_MOSI, PIN_CC1101_CSN);
  SPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));

  reset();
  if (readStatus(VERSION) == 0x00 || readStatus(VERSION) == 0xFF) {
    return false;
  }

  writeReg(IOCFG0, 0x0D);
  writeReg(FIFOTHR, 0x47);
  writeReg(PKTLEN, 0xFF);
  writeReg(PKTCTRL1, 0x00);
  writeReg(PKTCTRL0, 0x32);
  writeReg(ADDR, 0x00);
  writeReg(CHANNR, 0x00);
  writeReg(FSCTRL1, 0x06);
  writeReg(FSCTRL0, 0x00);

  setFreqWord(freqBaseWord());

  writeReg(MDMCFG4, 0x8C);
  writeReg(MDMCFG3, 0x22);
  writeReg(MDMCFG1, 0x00);
  writeReg(MDMCFG0, 0xF8);

  writeReg(MDMCFG2, 0x30);
  writeReg(DEVIATN, 0x47);

  const uint8_t pa[2] = {0x00, PA_MAX};  // OOK off / max on
  writeBurst(0x3E, pa, 2);
  writeReg(FREND0, 0x11);
  (void)mode;

  writeReg(MCSM2, 0x07);
  writeReg(MCSM1, 0x00);
  writeReg(MCSM0, 0x18);

  writeReg(FOCCFG, 0x1D);
  writeReg(BSCFG, 0x1C);
  writeReg(AGCCTRL2, 0xC7);
  writeReg(AGCCTRL1, 0x00);
  writeReg(AGCCTRL0, 0xB0);
  writeReg(FREND1, 0xB6);
  writeReg(FSCAL3, 0xEA);
  writeReg(FSCAL2, 0x2A);
  writeReg(FSCAL1, 0x00);
  writeReg(FSCAL0, 0x1F);
  writeReg(TEST2, 0x81);
  writeReg(TEST1, 0x35);
  writeReg(TEST0, 0x09);

  idle();
  strobe(SCAL);
  delayMicroseconds(800);
  idle();
  return true;
}

inline void startContinuousTx() {
  digitalWrite(PIN_CC1101_GDO0, HIGH);
  idle();
  strobe(SFTX);
  strobe(STX);
}

inline int32_t &nfmCurDelta() {
  static int32_t d = 0;
  return d;
}

inline void modulateNfm(uint8_t sample) {
  const float filtered = audioLpf(float(sample), float(rfAudioBwHz()));
  const int32_t pcm = constrain((int)(filtered + 0.5f), 0, 255);

  const uint32_t devHz = nfmDeviationHz();
  const int32_t devLsb = hzToFreqLsb(devHz);
  const int32_t target =
      ((int32_t(pcm) - 128) * devLsb) / 128;

  int32_t &curDelta = nfmCurDelta();
  const float maxStepHz =
      2.0f * 3.14159265f * float(rfAudioBwHz()) * float(devHz) /
      float(PCM_SAMPLE_RATE_HZ);
  int32_t maxStep = hzToFreqLsb((uint32_t)(maxStepHz + 0.5f));
  if (maxStep < 1) {
    maxStep = 1;
  }
  int32_t step = target - curDelta;
  if (step > maxStep) {
    step = maxStep;
  } else if (step < -maxStep) {
    step = -maxStep;
  }
  curDelta += step;

  setFreqWord(uint32_t(int32_t(freqBaseWord()) + curDelta));
}

inline void modulateAm(uint8_t sample) {
  static const uint8_t levels[] = {0x03, 0x0E, 0x1D, 0x34, 0x60, 0x84, 0xC8, PA_MAX};

  uint32_t fc = rfBandwidthHz() / 2U;
  if (fc > rfAudioBwHz()) {
    fc = rfAudioBwHz();
  }
  const float filtered = audioLpf(float(sample), float(fc));
  const uint8_t shaped =
      (uint8_t)constrain((int)(filtered + 0.5f), 0, 255);
  const uint8_t idx = shaped >> 5;
  const uint8_t pa[2] = {0x00, levels[idx]};
  writeBurst(0x3E, pa, 2);
}

inline void restorePaMax() {
  // AM modulation rewrites PATABLE every sample; FM needs full power restored.
  const uint8_t pa[2] = {0x00, PA_MAX};
  writeBurst(0x3E, pa, 2);
  writeReg(FREND0, 0x11);
}

// Big frequency / mode jumps need idle + SCAL or the synth stays unlocked (no TX).
inline void applyRuntimeFreq() {
  nfmCurDelta() = 0;
  idle();
  setFreqWord(freqBaseWord());
  restorePaMax();
  strobe(SCAL);
  uint32_t t0 = millis();
  while ((readStatus(MARCSTATE) & 0x1F) == 0x08) {  // CALIBRATE
    if (millis() - t0 > 50) {
      break;
    }
    delayMicroseconds(100);
  }
  idle();
  startContinuousTx();
}

inline void stopTx() { idle(); }

}  // namespace Cc1101
