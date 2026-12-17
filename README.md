# Klangbild Analyse

Messgerät für Spur, Bus und Summe: Spektrum, Stereobild und Pegel auf einen Blick – das Signal bleibt bitgenau unverändert.
Audio Unit für Logic Pro (außerdem VST3 und Standalone), gebaut mit [JUCE](https://juce.com).

![Klangbild Analyse](docs/screenshot.png)

## Anzeigen

| Bereich | Was du siehst |
|---|---|
| **Spektrum** | 1/6-Oktav-geglättet von 20 Hz bis 20 kHz, Spitzenlinie, Bereiche Sub · Bass · Mitten · Präsenz · Brillanz |
| **Stereobild** | Goniometer (senkrecht = Mitte, waagerecht = Seite) mit automatischer Verstärkung |
| **Korrelation** | +1 = mono · um 0 = sehr breit · unter 0 = Phasenproblem; dazu eigene Anzeige für die **Tiefen unter 150 Hz** (sollten nahe +1 sein) |
| **Pegel** | L/R mit RMS-Balken, Spitze und Höchstwert; Zahlen für Höchstwert, RMS, Crest-Faktor und Balance |

## Bedienung

| Regler | Wirkung |
|---|---|
| **Neigung** | 0 / 3 / 4,5 dB pro Oktave – mit 4,5 dB wirkt ein ausgewogener Mix ungefähr flach |
| **Trägheit** | wie schnell das Spektrum abfällt |
| **Anzeige** | *M*: Mitte · *M+S*: Mitte und Seite · *L+R*: links und rechts getrennt |
| **Spitzen halten** | Spitzenlinie und Höchstwerte bleiben stehen, bis **SPITZEN ZURÜCKSETZEN** gedrückt wird |

Tipp: Als letztes Plugin auf den Master (hinter den Limiter) oder zum Vergleichen kurz auf einzelne Spuren.

## Installation in Logic Pro

Am einfachsten über den [Klangbild-Installer](https://github.com/Guitoli1/KlangbildInstaller):

```bash
curl -fsSL https://raw.githubusercontent.com/Guitoli1/KlangbildInstaller/main/install.sh | bash
```

## Selbst bauen

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```
