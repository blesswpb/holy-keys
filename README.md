# Holy Keys 🎹

**A free worship instrument for Akai MPC standalone hardware, by Bless.**

One plugin, four layers on every note — worship **Piano** on top, a warm
**Pad** underneath, **Strings** swelling in, and **Shimmer** washing over it
all through a big stereo reverb. Built for Sunday morning, altar calls, and
every quiet moment in between. 🙏🏼

![Holy Keys — Layers page](docs/holy-keys-ui-layers.png)

## The sound

- **Piano** — warm, felt-like synthesized piano (triangle body + octave
  partial, piano-like decay, pan follows the keyboard). Made to sit inside
  the pad and shimmer, not to imitate a sampled grand.
- **Pad** — two detuned saws through a dark low-pass, slow swell.
- **Strings** — two detuned saws, brighter, gentle vibrato, slow swell.
- **Shimmer** — sine one octave up, slowest swell, sent mostly to the reverb.

12-voice polyphony. Sustain pedal, pitch bend, and all-notes-off supported.

**Every sound is original and synthesized from scratch — no samples, and no
sounds, code, or content from Sunday Keys or any other third-party product.**
Clean hands. The full source list is at the bottom of this page.

## Presets

| Preset | For |
|---|---|
| **Sunday Morning** | Balanced default — the full worship blend |
| **Altar Call** | Soft and prayerful, long reverb wash |
| **Full Worship** | Big and bright |
| **Walk In Blessed** | Upbeat and clear |

## Controls (Q-Links / touch screen)

- **Page 1 — LAYERS:** Piano, Pad, Shimmer, Strings, Reverb, Brightness,
  Swell (how slowly the pad/strings/shimmer bloom in), Volume
- **Page 2 — FEEL:** Release (how long it rings after you lift your hands),
  Velocity (how much your touch changes the volume), Room Size, Volume

Touch a control on screen to grab it with the Q-Link knobs.

## Requirements

- Akai MPC standalone running **MPC OS 3.10.1 or later**
  (MPC X, X SE, Live, Live II, One, One+, Key 61, Key 37, Force, Live III, XL).
- **Tested by the owner on an MPC Key 37 running OS 3.11.0.** Other models
  use the same package (32-bit and 64-bit builds are both included) but have
  not been hardware-tested by us yet — reports welcome.
- Holy Keys is an **instrument**, so it does **not** run on the MPC Sample
  (that one takes effect plugins only).

## Download & install

Grab **HolyKeys-v1.0.0.zip** from the
[Releases](../../releases) page, then:

1. **Save your project first.** External plugins are an Akai beta feature and
   run inside the MPC app without a sandbox — Akai's own warning is that a
   third-party plugin can crash the MPC. Save before the first load, and save
   often while you test.
2. Unzip the download. Inside is a folder named **`VST2 Plugins`**.
3. Copy that folder to the **root** of a USB stick or SD card (the top
   level, not inside another folder).
   - ⚠️ **The name must be exactly `VST2 Plugins`.** If your computer renames
     the copy to `VST2 Plugins 2` (macOS does this when that name is already
     taken on the card), the MPC will not see Holy Keys at all. Rename it
     back, or copy the `Bless - VST - Holy Keys` folder into the existing
     `VST2 Plugins` folder.
   - If the card already has a `VST2 Plugins` folder and your computer asks,
     choose **Merge** — never **Replace**, which can wipe other plugins
     already on the card.
   - **Eject the card properly** before pulling it out of the computer.
4. Put the USB stick / SD card in the MPC and **restart it with the card
   in** — it scans for external plugins at boot.
5. On the MPC: **Preferences → Enhancements (Beta)** → turn ON
   **Enable Enhancements** and **External Plugin Support**. Read Akai's
   warning and accept it. (No Enhancements menu? Your MPC OS is older than
   3.10.1 — update first.)
6. Make a new **Plugin** track and look under
   **External Plugins → Holy Keys**. Load it, pick a preset, and play. 🎹

**Updating later:** replace the `Bless - VST - Holy Keys` folder on the card
with the new version, then remove and re-add the plugin on the track (restart
the MPC if the screen layout changed). Your saved projects keep working.

## Build from source

Holy Keys is built with Akai's official, MIT-licensed
[MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk)
(not included in this repo). To rebuild:

```sh
git clone https://github.com/inmusic-software/mpc-plugin-builder-sdk
# copy this repo's plugin.json, ui.json and src/ into
# mpc-plugin-builder-sdk/plugins/Holy Keys/
cd mpc-plugin-builder-sdk
python3 tools/build.py "plugins/Holy Keys"
python3 tools/package.py "plugins/Holy Keys"
```

## Source list (clean hands)

- Layer design, voicing, presets, and all DSP in `src/HolyKeys.cpp`:
  original, written for this plugin.
- Oscillators, envelopes, filters, voice allocation: Akai's official
  **MPC Plugin SDK** framework headers, MIT licensed —
  https://github.com/inmusic-software/mpc-plugin-builder-sdk
- Reverb: classic Schroeder topology (parallel feedback combs into series
  allpasses), implemented from first principles with our own delay lengths.
  Schroeder reverb is a 1962 textbook technique.
- No samples. No Sunday Keys or any other third-party sounds, code, or
  content.

## License

MIT — see [LICENSE](LICENSE). Free for personal and church use, and free to
share. If Holy Keys blesses your service, we'd love to hear about it. 🙏🏼

---

*Holy Keys is made by Christian Sanchez of Bless Barbershop, West Palm Beach,
Florida — 850 S Military Trl Ste 24, West Palm Beach, FL 33415 ·
[@blesswpb](https://www.instagram.com/blesswpb). Walk in blessed, walk out
sharper. 💈*

*Not affiliated with Akai Professional or inMusic. MPC is a trademark of
inMusic Brands. External plugin support is an Akai beta feature — use at
your own risk and save your projects.*
