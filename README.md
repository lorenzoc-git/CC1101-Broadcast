# CC1101 Broadcast

An ESP32 sketch that plays a short audio clip through a [CC1101](https://www.ti.com/product/CC1101) radio as a looping **FM or AM** carrier. Tune an RTL-SDR to the same frequency and you hear the clip.

The CC1101 is a packet radio, so this is a workaround, not a broadcast transmitter. FM is made by nudging the carrier frequency on every sample. AM is made by stepping the transmit power. Speech is understandable; music is rough.

## What you need

- ESP32 dev board (the original ESP32, 4 MB flash) and a USB cable
- CC1101 module on **3.3 V**, with an antenna for the band you transmit on (a 433 MHz module for the default frequency)
- RTL-SDR, plus [SDR++](https://www.sdrpp.org/) or SDR#
- [Arduino IDE 2](https://www.arduino.cc/en/software) with the **esp32** board package installed (Boards Manager: "esp32 by Espressif Systems")
- Python 3 and [ffmpeg](https://ffmpeg.org/), only for converting your own audio

## Wire the radio

| CC1101 | ESP32 |
|--------|-------|
| VCC | **3.3 V** |
| GND | GND |
| SCK | GPIO 18 |
| MISO | GPIO 19 |
| MOSI | GPIO 23 |
| CSN | GPIO 5 |
| GDO0 | GPIO 4 |

GDO0 has to be connected. The sketch holds it high so the radio stays in transmit. Pins live in `cc1101_pcm_tx/pins.h`.

## 1. Make the audio file

The clip is raw **8-bit unsigned mono PCM** at **8000 Hz**, stored on the ESP32 filesystem as `/audio.pcm`.

```bash
ffmpeg -i your-audio.mp3 -acodec pcm_u8 -ac 1 -ar 8000 voice.wav
python tools/wav_to_pcm.py voice.wav -o cc1101_pcm_tx/data/audio.pcm
```

The file has to fit in the filesystem partition, which is about **1.3 MB** (a bit under 3 minutes at 8000 Hz). A longer file will fail to flash. If you change the sample rate, set `PCM_SAMPLE_RATE_HZ` in `cc1101_pcm_tx/pcm_config.h` to the same number.

Audio files are gitignored. The `data/` folder is empty until you create `audio.pcm`.

## 2. Flash the audio

Arduino IDE 2 has no "ESP32 Sketch Data Upload" menu, so this repo includes a PowerShell script. It uses `mklittlefs` and `esptool` from the ESP32 board package, which is why that package has to be installed first.

In Arduino IDE, set:

- Board: **ESP32 Dev Module**
- Partition Scheme: **Default 4MB with spiffs**

Close Serial Monitor, then:

```powershell
.\tools\upload_littlefs.ps1 -Port COM3
```

Leave `-Port` off and the script asks when more than one COM port is present. The image is written at `0x290000` (size `0x160000`), which matches that partition scheme. Use the same scheme when you upload the sketch.

## 3. Upload the sketch

1. Open `cc1101_pcm_tx/cc1101_pcm_tx.ino`.
2. Board **ESP32 Dev Module**, partition **Default 4MB with spiffs**.
3. Upload.

Open Serial Monitor at **115200**. A good boot looks like this:

```text
PCM Sample is 80000 bytes @ 8000 Hz
Transmitting on 430600000 Hz, demod FM
```

`LittleFS mount failed` means the partition scheme does not match the audio flash. `Missing /audio.pcm` means step 2 did not run. `CC1101 init failed` means wiring or power (the module must be on 3.3 V).

## 4. Listen

| | |
|--|--|
| Center | **430.600 MHz** |
| Demod | **NFM** for the default mode, **AM** if you switch mode |
| Filter | About the same width as the bandwidth you set (default **500 kHz**) |

The default is wide on purpose. For a normal narrow channel, set a smaller bandwidth (below) and narrow the SDR filter to match, around 12–25 kHz.

`RF_CRYSTAL_CORR_HZ` in `pcm_config.h` shifts the programmed frequency to cancel crystal error (default **+14 kHz**). If the carrier shows up above 430.600 MHz, lower that number by the difference. If it shows up below, raise it.

## Change mode, frequency, and bandwidth

Defaults are in `cc1101_pcm_tx/pcm_config.h`. Edit them, then upload the sketch again:

| Setting | Default | What it does |
|---------|---------|--------------|
| `RF_MODE` | `RF_MODE_NFM` | `RF_MODE_NFM` or `RF_MODE_AM` |
| `RF_TARGET_HZ` | `430600000` | Carrier frequency, in Hz |
| `RF_CRYSTAL_CORR_HZ` | `14000` | Crystal trim, in Hz |
| `RF_BANDWIDTH_HZ_SET` | `500000` | Occupied bandwidth, in Hz |
| `RF_AUDIO_BW_HZ` | `4000` | Audio low-pass, in Hz. Keep it under half the occupied bandwidth |
| `PCM_SAMPLE_RATE_HZ` | `8000` | Must match the PCM file |

You can also change the live radio settings over serial without reflashing. `reset` restores the values from `pcm_config.h`.

```text
mode fm
mode am
freq 430600000
bw 25000
audio 3000
get
reset
help
```

`freq` accepts the CC1101 bands: 300–348 MHz, 387–464 MHz, and 779–928 MHz.

In FM, bandwidth is the occupied width (Carson: about `2 × (deviation + audio)`). In AM it is the width of both sidebands, and the audio filter is capped at half of that.

## Project layout

```text
cc1101_pcm_tx/
  cc1101_pcm_tx.ino    sketch: reads PCM, modulates, serial commands
  pcm_config.h         frequency, mode, bandwidth, sample rate
  cc1101.h             CC1101 setup and per-sample AM / FM
  pins.h               ESP32 pins
  data/audio.pcm       your clip (created locally, not in git)
tools/
  wav_to_pcm.py        8-bit mono WAV to raw PCM
  upload_littlefs.ps1  flash data/ to the ESP32 (Windows)
```

## When it does not work

| What you see | What to check |
|--------------|----------------|
| Serial stays silent | Baud **115200**, and the right COM port |
| `CC1101 init failed` | 3.3 V, GND, and the five SPI/GDO0 wires |
| `Missing /audio.pcm` | Run `upload_littlefs.ps1`, and keep the PCM under ~1.3 MB |
| `LittleFS mount failed` | Partition scheme is **Default 4MB with spiffs** for both flashes |
| Waterfall is a comb of many tones | An old build that PWM-ed the data pin. Upload this sketch |
| Carrier is there, no audio | SDR demod matches the mode, and the filter is wide enough |
| Carrier is off frequency | Adjust `RF_CRYSTAL_CORR_HZ`, or set `freq` to where you want it |
| AM sounds worse than FM | Expected. AM only has 8 power steps |

## Before you transmit

Transmit only on a frequency and at a power your local rules allow, and only so you can receive your own signal. A continuous carrier is restricted in many ISM bands even when the frequency itself is legal. `PA_MAX` in `cc1101.h` is `0xC0` (about +10 dBm on a typical module). Lower it if you need less power.
