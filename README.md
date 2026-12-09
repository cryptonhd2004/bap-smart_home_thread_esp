# Prvky chytré domácnosti s ESP32 používající protokol Thread

*Smart home components based on ESP32 using the Thread protocol*

Semestrální práce (podklad pro navazující bakalářskou práci), VUT v Brně, FEKT, Ústav telekomunikací, 2026/2027.

- **Autor:** David Šindelář
- **Vedoucí:** doc. Ing. Ivo Lattenberg, Ph.D.
- **Detail práce:** https://www.vut.cz/studenti/zav-prace/detail/179908
- **Text práce:** [PDF soubor](bap_text/sablona-prace.pdf)

## O projektu

Tři zařízení chytré domácnosti, která komunikují protokolem Matter přes síť Thread
(IEEE 802.15.4) a jsou integrována do Home Assistantu. Všechna jsou postavena na
modulu Seeed Studio XIAO ESP32-C6.

| Zařízení | Napájení | Role v Thread | Firmware |
|---|---|---|---|
| Čidlo teploty a vlhkosti (SHT40) | ze sítě (USB) | FTD (Router) | ESPHome + `esphome-matter` |
| Chytré světlo (185× WS2812B) | ze sítě (5 V) | FTD (Router) | ESPHome + `esphome-matter` |
| Bateriový vypínač (2 tlačítka) | baterie 400 mAh | MTD / SED, Matter ICD | ESP-IDF + ESP-Matter |

Vypínač je v ESP-IDF, protože komponenta `openthread` v ESPHome nepodporuje automatický light sleep.

## Struktura repozitáře

| Cesta | Obsah |
|---|---|
| `bap_text/` | text práce (LaTeX, šablona VUT), obrázky v `bap_text/obrazky/` |
| `bap_text/obrazky/{teplomer,svetlo,tlacitko}/` | fotografie osazených desek (`pcb_front.jpg`, `pcb_back.jpg`) |
| `bap_text/obrazky/render_pcb.png` | 3D render všech tří desek |
| `pcb_design/thread_thermometer/` | KiCad: čidlo teploty |
| `pcb_design/thread_light/thread_light/` | KiCad: chytré světlo |
| `pcb_design/thread_button/thread_button/` | KiCad: bateriový vypínač |
| `pcb_design/pcb_render.blend` | zdroj 3D renderu (Blender) |
| `pcb_design/github_qr.*`, `pcb_design/qr_codes_for_pcb/` | QR kód repozitáře pro osazení na DPS |
| `builds/final_builds/chytre-tlacitko/` | firmware vypínače (ESP-IDF, ESP-Matter) |
| `builds/final_builds/sht40-teplomer.yaml` | ESPHome: čidlo teploty |
| `builds/final_builds/thread-light.yaml` | ESPHome: chytré světlo |
| `builds/test_builds/` | testovací konfigurace a binárka teploměru |
| `builds/logs_for_debuging/` | logy z ladění, data a skripty porovnání čidel |
| `osnova.txt` | osnova práce |

## Schémata a DPS

| Zařízení | Schéma | Výkres DPS | Projekt KiCad |
|---|---|---|---|
| Čidlo teploty | [PDF](pcb_design/thread_thermometer/plots/thread_thermometer_schema.pdf) | [PDF](pcb_design/thread_thermometer/plots/thread_thermometer_dps.pdf) | [složka](pcb_design/thread_thermometer) |
| Chytré světlo | [PDF](pcb_design/thread_light/thread_light/plots/thread_lights_schema.pdf) | [PDF](pcb_design/thread_light/thread_light/plots/thread_light_dps.pdf) | [složka](pcb_design/thread_light/thread_light) |
| Bateriový vypínač | [PDF](pcb_design/thread_button/thread_button/plots/thread_button_schema.pdf) | [PDF](pcb_design/thread_button/thread_button/plots/thread_button_dps.pdf) | [složka](pcb_design/thread_button/thread_button) |

Výrobní soubory (BOM, pozice součástek, netlist, vrtání) jsou ve složkách `production/` u každého projektu.

## Stav

| Část | Stav |
|---|---|
| Teoretická část | hotovo |
| Porovnání čidel teploty a vlhkosti | hotovo |
| Schéma a DPS (všechna tři zařízení) | hotovo, desky vyrobeny a osazeny |
| Firmware vypínače | funkční v Home Assistantu, přibližný odběr odhadnut z napětí baterie, měření odběru přístrojem zbývá |
| Firmware teploměru a světla | funkční v Home Assistantu, konfigurace v `builds/final_builds/` |
| Text práce | semestrální práce dokončena, navazuje bakalářská práce |

## Firmware vypínače

Projekt `builds/final_builds/chytre-tlacitko/` je aplikace ESP-IDF nad ESP-Matter.
Zdrojové soubory jsou v `main/`: `app_main`, `app_matter` (datový model), `app_buttons`,
`app_reset` (BOOT, factory reset), `app_battery` a `app_config.h` (konstanty).
Matter má 4 endpointy: 2× Generic Switch a Power Source.

Použité nástroje: ESP-IDF v5.5.5, esp-matter `release/v1.6`, `espressif/button` 4.2.3, Ubuntu 24.04.

| Soubor | Účel |
|---|---|
| `sdkconfig.defaults` | základ: MTD, light sleep, bez IPv4, ICD SIT |
| `sdkconfig.defaults.lit` | režim LIT (Slow Poll 20 s) |
| `sdkconfig.defaults.measure` | bez konzole a logů, pro měření odběru bez USB |
| `sdkconfig.defaults.debug` | konzole na USB-Serial/JTAG, podrobné logy |

```bash
. ~/esp/esp-idf/export.sh
. ~/esp/esp-matter/export.sh

cd builds/final_builds/chytre-tlacitko
rm -f sdkconfig                      # nutné při změně profilu
idf.py set-target esp32c6
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.lit;sdkconfig.defaults.measure" build
idf.py -p /dev/ttyACM0 flash monitor
```

Pro ladění použijte `sdkconfig.defaults;sdkconfig.defaults.debug`.
Testovací párování: passcode 20202021, discriminator 3840.

## Firmware teploměru a světla (ESPHome)

```bash
esphome run builds/final_builds/sht40-teplomer.yaml
esphome run builds/final_builds/thread-light.yaml
```

Používají externí komponentu `github://DavidvtWout/esphome-matter@main`.
Ověřeno s ESPHome 2026.11.2 a komponentou `esphome-matter` v commitu `547dbf8`.

## Porovnání čidel

Referenční čidlo je SHT40 (jen klidné minuty, definice v kap. 2.1.2 textu práce).
Rozdíl je čidlo minus SHT40.

**Teplota** (n = 3292)

| Čidlo | střední rozdíl [°C] | s_d [°C] | RMSE [°C] | podíl \|d\| ≤ 0,7 °C |
|---|---|---|---|---|
| ALPSTUGA (SEN63C) | 0,19 | 0,18 | 0,26 | 100,0 % |
| BMP180 | −0,74 | 0,02 | 0,74 | 8,3 % |
| DHT11 | 0,00 | 0,04 | 0,04 | 100,0 % |
| TIMMERFLOTTE | −0,52 | 0,07 | 0,53 | 99,4 % |

**Vlhkost** (n = 2882)

| Čidlo | střední rozdíl [%RH] | s_d [%RH] | RMSE [%RH] | podíl \|d\| ≤ 3,0 %RH |
|---|---|---|---|---|
| ALPSTUGA (SEN63C) | −8,86 | 0,69 | 8,89 | 0,0 % |
| DHT11 | −1,70 | 0,94 | 1,94 | 99,9 % |
| TIMMERFLOTTE | −6,21 | 0,87 | 6,27 | 0,0 % |

## Sestavení textu

Hlavní soubor je `bap_text/sablona-prace.tex`. Překlad: pdfLaTeX dvakrát.
Seznam literatury je psán ručně v `bap_text/text/literatura.tex`.
