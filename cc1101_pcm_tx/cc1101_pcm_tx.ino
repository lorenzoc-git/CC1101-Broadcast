#include <LittleFS.h>

#include "pins.h"
#include "pcm_config.h"
#include "cc1101.h"

static File pcmFile;
static size_t pcmLen = 0;
static size_t pcmIndex = 0;

static uint8_t nextSample() {
  if (!pcmFile || pcmLen == 0) {
    return 128;
  }
  if (pcmIndex >= pcmLen) {
    pcmFile.seek(0);
    pcmIndex = 0;
  }
  int v = pcmFile.read();
  pcmIndex++;
  return (v < 0) ? 128 : (uint8_t)v;
}

static const char *modeName(uint8_t m) {
  return (m == RF_MODE_AM) ? "AM" : "FM";
}

static void printRfStatus() {
  Serial.println(F("--- RF ---"));
  Serial.print(F("mode                = "));
  Serial.println(modeName(rfMode()));
  Serial.print(F("RF_TARGET_HZ        = "));
  Serial.println(rfTargetHz());
  Serial.print(F("RF_BANDWIDTH_HZ_SET = "));
  Serial.println(rfBandwidthHzSet());
  Serial.print(F("RF_AUDIO_BW_HZ      = "));
  Serial.println(rfAudioBwHz());
  Serial.print(F("effective BW (set+pad) = "));
  Serial.println(rfBandwidthHz());
  Serial.println(
      F("cmds: mode am|fm | freq <Hz> | bw <Hz> | audio <Hz> | get | reset | help"));
}

static void handleSerialLine(char *line) {
  while (*line == ' ' || *line == '\t') {
    line++;
  }
  if (*line == '\0') {
    return;
  }

  char *cmd = strtok(line, " \t");
  char *arg = strtok(nullptr, " \t");
  if (!cmd) {
    return;
  }

  if (!strcasecmp(cmd, "help") || !strcmp(cmd, "?")) {
    printRfStatus();
    return;
  }
  if (!strcasecmp(cmd, "get")) {
    printRfStatus();
    return;
  }
  if (!strcasecmp(cmd, "reset")) {
    rfRuntimeResetToConfig();
    Cc1101::applyRuntimeFreq();
    Serial.println(F("reset to pcm_config.h defaults"));
    printRfStatus();
    return;
  }

  if (!strcasecmp(cmd, "mode")) {
    if (!arg) {
      Serial.println(F("err: mode am|fm"));
      return;
    }
    if (!strcasecmp(arg, "am")) {
      rfMode() = RF_MODE_AM;
    } else if (!strcasecmp(arg, "fm") || !strcasecmp(arg, "nfm")) {
      rfMode() = RF_MODE_NFM;
    } else {
      Serial.println(F("err: mode am|fm"));
      return;
    }
    Cc1101::applyRuntimeFreq();
    Serial.print(F("ok mode="));
    Serial.println(modeName(rfMode()));
    Serial.print(F("SDR demod: "));
    Serial.println(modeName(rfMode()));
    return;
  }

  if (!arg) {
    Serial.println(F("err: need value (or use get/reset/help)"));
    return;
  }

  char *end = nullptr;
  const unsigned long v = strtoul(arg, &end, 10);
  if (end == arg) {
    Serial.println(F("err: bad number"));
    return;
  }

  if (!strcasecmp(cmd, "freq")) {
    const bool okBand =
        (v >= 300000000UL && v <= 348000000UL) ||
        (v >= 387000000UL && v <= 464000000UL) ||
        (v >= 779000000UL && v <= 928000000UL);
    if (!okBand) {
      Serial.println(F("err: freq outside CC1101 bands (300-348 / 387-464 / 779-928 MHz)"));
      return;
    }
    rfTargetHz() = (uint32_t)v;
    Cc1101::applyRuntimeFreq();
    Serial.print(F("ok RF_TARGET_HZ="));
    Serial.println(rfTargetHz());
    Serial.println(F("retune your SDR to this frequency"));
    return;
  }
  if (!strcasecmp(cmd, "bw")) {
    if (v < 1000UL || v > 2000000UL) {
      Serial.println(F("err: bw out of range"));
      return;
    }
    rfBandwidthHzSet() = (uint32_t)v;
    Serial.print(F("ok RF_BANDWIDTH_HZ_SET="));
    Serial.println(rfBandwidthHzSet());
    return;
  }
  if (!strcasecmp(cmd, "audio")) {
    if (v < 100UL || v > (PCM_SAMPLE_RATE_HZ / 2UL)) {
      Serial.println(F("err: audio out of range"));
      return;
    }
    if (2UL * v >= rfBandwidthHz()) {
      Serial.println(F("warn: audio should be < effective_BW/2"));
    }
    rfAudioBwHz() = (uint32_t)v;
    Serial.print(F("ok RF_AUDIO_BW_HZ="));
    Serial.println(rfAudioBwHz());
    return;
  }

  Serial.println(F("err: unknown cmd (help)"));
}

static void pollSerial() {
  static char buf[64];
  static size_t n = 0;
  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    if (c == '\r') {
      continue;
    }
    if (c == '\n') {
      buf[n] = '\0';
      handleSerialLine(buf);
      n = 0;
      continue;
    }
    if (n + 1 < sizeof(buf)) {
      buf[n++] = c;
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);

  rfRuntimeResetToConfig();

  if (!LittleFS.begin(false)) {
    Serial.println(F("LittleFS mount failed"));
    while (true) {
      delay(1000);
    }
  }

  pcmFile = LittleFS.open(PCM_PATH, "r");
  if (!pcmFile) {
    Serial.print(F("Missing "));
    Serial.println(PCM_PATH);
    while (true) {
      delay(1000);
    }
  }
  pcmLen = pcmFile.size();

  const Cc1101::Mode mode =
      (rfMode() == RF_MODE_AM) ? Cc1101::MODE_AM : Cc1101::MODE_NFM;

  if (!Cc1101::begin(mode)) {
    Serial.println(F("CC1101 init failed — check wiring / 3.3V"));
    while (true) {
      delay(1000);
    }
  }

  Cc1101::startContinuousTx();

  Serial.print(F("PCM Sample is "));
  Serial.print(pcmLen);
  Serial.print(F(" bytes @ "));
  Serial.print(PCM_SAMPLE_RATE_HZ);
  Serial.println(F(" Hz"));

  Serial.print(F("Transmitting on "));
  Serial.print(rfTargetHz());
  Serial.print(F(" Hz, demod "));
  Serial.println(modeName(rfMode()));
  printRfStatus();
}

void loop() {
  static uint32_t epochUs = micros();
  static uint32_t sampleIndex = 0;

  pollSerial();

  const uint8_t s = nextSample();
  if (rfMode() == RF_MODE_AM) {
    Cc1101::modulateAm(s);
  } else {
    Cc1101::modulateNfm(s);
  }

  sampleIndex++;
  const uint32_t periodUs = 1000000UL / PCM_SAMPLE_RATE_HZ;
  const uint32_t due = epochUs + sampleIndex * periodUs;
  while ((int32_t)(micros() - due) < 0) {
    pollSerial();
  }
}
