# Presets and external audio libraries

## Named effect presets

Open **Presets…** from the main window or ☰ menu. The manager supports:

- **Save Preset…** — choose **New Preset…** (the default) to enter a name, or
  select an existing named preset from the dropdown. Replacing an existing
  preset always requires confirmation, including a case-insensitive name match.
- **Load** — confirm replacement of the currently active effect configuration.
- **Apply to Audio Output…** — choose a remembered physical output (connected
  or disconnected) and confirm replacement of its saved effect settings.
  Assignment to the active output changes the live DSP; assignment to another
  output leaves the current sound untouched and takes effect when that output
  becomes active. This requires per-output memory to be enabled.
- **Rename** — update a name without changing the preset file's UUID filename.
- **Delete** — confirm removal of that saved file only.

The separate **Reset** button next to **Presets…** in the main-window footer
restores every effect control to its default value after an explicit warning
to save the current configuration as a preset first. **Cancel** is the default
and Escape action, so resetting requires choosing **Reset Effects** deliberately.

The reset enables master processing, restores the master limiter to its default
settings, and disables **all optional effects**, including ViPER Bass. It also
restores the parameters of disabled effects to their default values. It does **not** delete named presets, theme choices, window/tray
settings, or library files. Current active effect settings are saved separately and automatically.
Saving a named preset is an explicit snapshot, not a change to active playback.
Independent left/right gains are included in named presets and per-output
snapshots at 0.01 dB precision. Older snapshots without these fields default
to unity (0 dB) for both channels.

Each complete effect snapshot is a versioned `.ini` file in
`$XDG_DATA_HOME/viper4linux/presets/` (typically
`~/.local/share/viper4linux/presets/`). The GUI uses Qt's QSettings for current
settings under the `ViPERforLinux` organization and `ViPERClean` application.
On first use, an existing pre-library one-slot preset is imported as
**Previously Saved Preset**. This migration happens only once; users without
an older preset do not get a fictitious imported entry.

The full-effect preset library is also available through the top-level
`v4l-cli --preset` command, which lists presets by default. Use
`v4l-cli --preset --help` (or `--preset help`) for the available actions:
`--preset save NAME`, `--preset overwrite NAME`, `--preset load NAME`,
`--preset rename OLD NEW` and `--preset delete NAME`.
These are standalone preset operations (not effect selectors); names with spaces
need shell quotes. **Save** refuses duplicates, and **overwrite** must be
explicit. Save/load/overwrite require an active DSP channel; list, rename and
delete work offline. `v4l-cli --reset-effects` independently restores all
GUI-equivalent effect defaults without prompting, so save a preset first if
you want to keep the current sound. The GUI's Reset confirmation still defaults
to Cancel. Named format-v1 presets use the GUI's slider precision: finer
native CLI overrides in the `precision/` settings group are not embedded,
and a complete preset load or reset clears them.

The Graphic EQ also maintains **separate named EQ curve presets** inside its
editor. Those are not full-effect snapshots and remain stored in GUI settings.
The chosen EQ curve identity is retained in new named effect presets and
per-output snapshots; older presets that predate the EQ-name field may still
appear as **Custom** until resaved. Changing an output's settings after
assignment does not modify the original named preset.

## Data layout

```text
~/.local/share/viper4linux/
├── presets/    # named effect snapshots (.ini)
├── outputs/    # independent physical-output inventory and snapshots (.json)
├── IRS/        # convolver impulse responses (.irs, supported .wav)
└── VDC/        # headphone correction profiles (.vdc)
```

The precise base directory follows XDG data-home configuration. The GUI can
import external IRS or VDC files by copying them into their library folder,
with collision-safe naming, and can refresh the corresponding selector.
Files copied directly into the folders can also be selected after refresh.

### IRS (Convolver)

Use the Sound Correction tab's Convolver selector. Import supports multiple
files. The backend accepts supported mono/stereo RIFF PCM16/24/32 or float32
impulse-response data, and resamples IRs that differ from the processing rate.
Loads happen away from the real-time audio callback. **None** unloads the
selected kernel. A selected preset can recall an IRS **reference** but cannot
restore a file removed from disk.

### VDC (ViPER-DDC)

Select a `.vdc` file in Sound Correction; importing a file copies it to the
VDC library. The format contains filter coefficients for 44.1 and 48 kHz.
An invalid or absent profile must not silently enable effective processing;
other sampling rates bypass native DDC processing. Test profiles used during
development were deliberately excluded from the application repository.

**Back up** the preset library and any manually imported IRS/VDC files if you
intend to reuse configurations across installations. A named preset does not
embed those external files.
