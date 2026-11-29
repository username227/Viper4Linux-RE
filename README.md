# ViPER4Linux-RE

**Bringing ViPER back to Linux.**

ViPER4Linux-RE is a native Linux audio effects processor built around ViPERDSP, PipeWire and a Qt6 desktop interface. It provides graphic and dynamic equalization, bass enhancement, surround sound, convolution, presets and automatic audio-output routing.

I've always wanted a modern, working version of ViPER for Linux. The older
ViPER4Linux project hadn't been updated in years and no longer worked smoothly
for me, so I decided to see whether something new could be built.

ViPER4Linux-RE is the result. It brings ViPER's extensive sound enhancements
to the Linux desktop, letting you customize bass, clarity, surround sound,
equalization, and much more. It works with your existing music players and other
audio applications, without requiring you to change how you listen.

While building the GUI, I attempted to keep the *essence* of the original
ViPER4Android alive, so that it still feels like ViPER:

<!-- BEGIN ViPER4Linux screenshot gallery -->

<p align="center">
  <img src="docs/screenshots/output-classic-blue.png" width="100%" alt="ViPER4Linux-RE Classic Viper blue theme, Output tab with Master Limiter, playback gain and LUFS targeting controls">
</p>

## Additional Screenshots

<details>
<summary><strong>EQ &amp; Tone</strong> — 31-band graphic equalizer with Acoustic preset</summary>

<img src="docs/screenshots/equalizer-classic-blue.png" width="100%" alt="Classic Viper EQ and Tone tab with 31-band equalizer, Acoustic preset response graph, Dynamic EQ, and Clarity controls">

</details>

<details>
<summary><strong>Sound Correction</strong> — native IRS convolution</summary>

<img src="docs/screenshots/convolver-classic-blue.png" width="100%" alt="Classic Viper Sound Correction tab with ViPER-DDC, Speaker Correction and Convolver impulse response controls">

</details>

<details>
<summary><strong>Effect Presets</strong> — save, load, rename and assign to audio outputs</summary>

<img src="docs/screenshots/effect-presets-classic-blue.png" width="100%" alt="ViPER4Linux-RE Effect Presets dialog in Classic Viper theme, showing save, load, rename, delete and Audio Output assignment">

</details>

<details>
<summary><strong>Modern teal theme</strong> — alternative visual style</summary>

<img src="docs/screenshots/output-modern-teal.png" width="100%" alt="ViPER4Linux-RE Output tab with Master Limiter controls in the Modern teal theme">

</details>

<!-- END ViPER4Linux screenshot gallery -->


## A little about this project

I'm not a software developer. I created this project with the assistance of AI,
initially for my own use. But as it began to work, I realized it might be worth
sharing.

My primary goal is to demonstrate that this can be done. I'd be thrilled if an
experienced developer—or a group of developers—found the project interesting
enough to fork it, improve the code, and take it further than I can.

Until then, I'll do my best to maintain and improve it myself.

This is a working proof of concept, not a finished commercial product. I'm
sharing it because I believe there's still a place for ViPER on Linux, and I'd
like to see what the community can make of it.

Join us on [Telegram](https://t.me/Viper4Linux_RE) for further assistance.

> **Development status:** This project is under active development. Arch Linux with Cinnamon/X11 is the
> primary tested environment; KDE Plasma tray integration and other Linux
> environments need further testing. See [Current limitations](#current-limitations). Extensive testing comparing ViPER4Linux-RE with ViPER4Android-RE has now been completed across all 24 effect groups. Results demonstrate that audio output is generally identical or extremely close to ViPER4Android-RE under the tested conditions, suggesting that audible differences should be negligible in most cases. Any identified discrepancies, corrections, and remaining limitations are documented in the [Validation Test History](https://github.com/username227/Viper4Linux-RE/blob/main/docs/DSP-ANDROID-LINUX-VALIDATION.md). If you discover any audio processing errors or see opportunities for improvement, bug reports and suggestions are always welcome!

**For contributors:** `main` uses CMake for pinned ViPERDSP preparation, native builds, developer verification, and guarded system-package staging. See the [developer guide](docs/DEVELOPMENT.md) and [Arch packaging guide](docs/ARCH-PACKAGING.md). This was a build and packaging modernization, not a user-facing DSP or GUI feature change.

## What it offers

- **24 native ViPERDSP effect groups**, organized into six tabs rather than one
  long settings page.
- **PipeWire filter-chain integration** using a native LADSPA module; no
  Android runtime, Wine, or bundled web framework.
- **Smart output routing** to the default physical output, with recovery across
  ordinary player changes and supported Bluetooth reconnections.
- **Independent GUI and audio backend:** on quitting the interface, choose
  whether to leave processing active or stop only the ViPER backend, with
  a remembered choice configurable in Preferences. GUI-only upgrades
  do not need to interrupt playback.
- **Qt6 desktop interface:** collapsible effect cards, light/dark themes,
  system tray, optional login autostart, and configurable minimize/close behavior.
- **Named presets and external libraries** for impulse responses (`IRS`) and
  headphone correction profiles (`VDC`), plus a CLI for selected live controls.
- **Per-output effect memory** for independently remembered physical speakers
  and headphones, with saved-preset assignment to connected or disconnected
  outputs and restoration before music starts.

### Effect categories

| Tab | Included effects |
| --- | --- |
| **Output** | Master Limiter, Playback Gain Control, LUFS Targeting |
| **Bass** | ViPER Bass, ViPER Bass Mono, Psychoacoustic Bass, Dynamic System |
| **EQ & Tone** | Graphic EQ, Dynamic EQ, ViPER Clarity, Spectrum Extension, Tube Simulator, AnalogX |
| **Spatial** | Headphone Surround+, Differential Surround, Field Surround, Reverberation, Cure/Crossfeed, Stereo Imager |
| **Dynamics** | FET Compressor, Multiband Compressor |
| **Sound Correction** | Convolver, ViPER-DDC, Speaker Correction |

Each effect has its own enable control. The complete control and limitation
reference is in [docs/EFFECTS.md](docs/EFFECTS.md); not every internal upstream
parameter is exposed in the GUI yet.

## How it works

```text
Music players / other audio applications
                 |
              PipeWire
                 |
     ViPER for Linux filter-chain sink
        (LADSPA + native ViPERDSP)
                 |
        Selected physical output
       (headphones, speakers, etc.)

 Qt6 GUI / viper4linux-ctl
                 |
       Shared control interface
                 |
          Audio processing
```

The native CLI lifecycle controller starts the DSP backend when necessary, reuses a compatible
running instance, and replaces an outdated one when its backend components
have changed. It does **not** restart PipeWire itself. The DSP runs separately
from the GUI, so the window can be minimized or hidden in the tray
without stopping processing. When close (X) is configured to quit the GUI,
its saved preference can prompt to keep or stop the ViPER backend.
Both the application and tray menus offer explicit GUI-only and
complete-DSP exit actions without a prompt or changing that preference. For effect controls, the native CLI uses
`v4l-cli --effect option=value` syntax, such as
`v4l-cli --bass on gain=3`, and shares complete named presets with the GUI.

See the [user guide](docs/USER-GUIDE.md) for routing, tray settings, and
troubleshooting, and the [developer guide](docs/DEVELOPMENT.md) for the
architecture and source layout.

## Installation

**Requires PipeWire.** Arch Linux with Cinnamon/X11 is the primary tested
environment; broader desktop and distribution compatibility needs more testing.

**Note:** See complete installation guide [here](https://github.com/username227/Viper4Linux-RE/blob/main/docs/INSTALLATION.md).

| Distribution | Installation |
| --- | --- |
| **Arch Linux** | [Stable AUR](https://aur.archlinux.org/packages/viper4linux-re), [development AUR](https://aur.archlinux.org/packages/viper4linux-re-git), or prebuilt Arch package |
| **Ubuntu 24.04, 26.04, 26.10** | [Install through the ViPER4Linux-RE PPA](https://launchpad.net/~plenty-boot4220/+archive/ubuntu/viper4linux-re) (see instructions below) |
| **Linux Mint 22.x** | [Install through the ViPER4Linux-RE PPA](https://launchpad.net/~plenty-boot4220/+archive/ubuntu/viper4linux-re) (see instructions below) |
| **Debian 13 / LMDE 7** | Download the native Debian/LMDE `.deb` from the [releases](https://github.com/username227/Viper4Linux-RE/releases) page |
| **Other distributions** | Build from source; compatibility is not yet established |

### Ubuntu and Mint PPA Instructions
To automatically download, install and update directly through apt, please execute the following commands to add the ppa, update apt sources and install the package:
```
sudo add-apt-repository ppa:plenty-boot4220/viper4linux-re
sudo apt update
sudo apt install viper4linux-re
```

**Alternative:** Ubuntu 24.04 and Linux Mint 22.x users can download the matching
`ubuntu24.04mint22` `.deb` from [GitHub releases](https://github.com/username227/Viper4Linux-RE/releases) when available and install it with `sudo apt install ./filename.deb`
(using the actual filename). Standalone downloads require manual updates;
the PPA is recommended for automatic updates and provides native packages for
Ubuntu 26.04 and 26.10. Future releases include both standalone `.deb` packages.
Choose the package built for your distribution. For installation, updates,
and removal, see the [installation guide](docs/INSTALLATION.md). Packaging
internals are covered in the [Arch packaging](docs/ARCH-PACKAGING.md) and
[Debian-family packaging](docs/DEB-PACKAGING.md) guides.

### Building from source (Arch Linux)

```bash
sudo pacman -S --needed base-devel cmake git pkgconf ladspa pipewire qt6-base python
git clone --recurse-submodules https://github.com/username227/Viper4Linux-RE.git
cd Viper4Linux-RE
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --build build --target viper_source_check
```

For an existing checkout, initialize the recorded dependency with
`git submodule update --init --checkout third_party/ViPERDSP`. These commands
build and verify a source checkout; they do not install a system package.
Launching `./viper4linux` can replace a running packaged ViPER backend.
See the [developer guide](docs/DEVELOPMENT.md) for build and test details.

Once installed, launch `viper4linux` from the application menu or terminal.
For command-line controls and lifecycle operations (`--quit-gui`, `--quit-all`, `--restart-backend`), use `v4l-cli --help`;
see the [user guide](docs/USER-GUIDE.md) for operation and troubleshooting.

## Presets, profiles, and settings

Active settings are saved automatically. Named presets are separate snapshots
that you can save, load, rename or delete; resetting to the application's
defaults does **not** delete them. External `.irs`/supported `.wav` responses
and `.vdc` correction profiles are selected from their own libraries.

Typical user data layout:

```text
~/.local/share/viper4linux/
├── presets/       named effect configurations
├── outputs/       physical Audio Output snapshots and inventory
├── IRS/           impulse responses for Convolver
└── VDC/           ViPER-DDC correction profiles
```

See [presets and external libraries](docs/PRESETS-AND-LIBRARIES.md) for import
behavior, backup considerations, and what a preset does *not* embed.

## Current limitations

- **Testing coverage:** native audio, hardware combinations, and sample-rate
  behavior still need broader independent testing. Cinnamon/X11 tray behavior
  has been tested; KDE Plasma has not.
- **Some advanced DSP controls** are not individually exposed in the GUI; the
  CLI includes GUI-compatible effect controls and native backend lifecycle management.
- **ViPER-DDC** requires a valid `.vdc` file and its native processor currently
  handles only 44.1 and 48 kHz.
- **JamesDSP** may compete for PipeWire routing; reliable simultaneous
  processing has not been established.
- **PulseAudio** is not supported. The backend requires PipeWire.

## Acknowledgments

This project wouldn't exist without the efforts of others who helped bring
ViPER to Linux and made its audio processing engine accessible.

I'd particularly like to thank:

- **[Noah Bliss](https://github.com/noahbliss/Viper4Linux)** — for the original
  Viper4Linux project and his pioneering efforts to bring ViPER to the Linux
  desktop.
- **[ThePBone](https://github.com/Audio4Linux/Viper4Linux-GUI)** — for the earlier
  Viper4Linux graphical interface and contributions to Linux audio processing.
- **[likelikeslike](https://github.com/likelikeslike/ViPERDSP)** — for developing
  and maintaining the standalone reverse-engineered ViPERDSP library that makes
  this implementation possible.

Their work provided both the inspiration and the foundation for this experiment,
and I'm grateful for their contributions.

## Source, contributions, and licensing

The original application, Qt interface, PipeWire integration, launcher, CLI
and original supporting code are Copyright (C) 2026 Gerald Frank
(`username227`) and are licensed under the
[GNU General Public License version 3 only](LICENSE) (`GPL-3.0-only`).
The project copyright statement is in [COPYRIGHT](COPYRIGHT).
Earlier MIT-licensed versions retain the permissions originally granted;
the new GPL license does not retroactively revoke them.
**The GPL license applies only to original code licensed by its copyright
holder; it does not relicense ViPERDSP or other third-party material.**

ViPERDSP is a [separate upstream project](https://github.com/likelikeslike/ViPERDSP),
tracked here as a pinned Git submodule in `third_party/ViPERDSP`. Its upstream
README describes restrictions on use and does not grant a conventional
open-source redistribution license. **Do not assume that our GPL license
permits redistribution of the combined DSP library, binary packages or
unified-source archives.** See [third-party notices](THIRD-PARTY-NOTICES.md)
and the [development guide](docs/DEVELOPMENT.md) for the exact dependency
revision and three separately applied downstream fixes.

The project's source and documentation are intended to be reviewable and
forkable. Improvements to our original Linux integration are welcome; please
keep changes to upstream DSP code clearly distinguished from integration
changes. Releases and subsequent improvements will be documented in this repository.

## Documentation

| Guide | Covers |
| --- | --- |
| [Installation guide](docs/INSTALLATION.md) | Distribution packages, source builds, upgrades, and removal |
| [User guide](docs/USER-GUIDE.md) | Running the app, routing, tray, settings, troubleshooting |
| [Effects reference](docs/EFFECTS.md) | All 24 effect groups, parameters and cautions |
| [Presets and libraries](docs/PRESETS-AND-LIBRARIES.md) | Named presets, IRS, VDC, file locations |
| [Arch packaging](docs/ARCH-PACKAGING.md) | `-git` builds and stable source-distribution plan |
| [Debian/Ubuntu/Mint packaging](docs/DEB-PACKAGING.md) | Native `.deb` builds, supported release bases and manual publication |
| [Developer guide](docs/DEVELOPMENT.md) | Architecture, patch inventory, tests, outstanding work |

**Project:** [username227/viper4linux-re](https://github.com/username227/viper4linux-re)

**DSP dependency:** [likelikeslike/ViPERDSP](https://github.com/likelikeslike/ViPERDSP)
