# Holy Keys 🎹

**A free worship instrument for Akai MPC standalone hardware, by Bless.**

One plugin, layers on every note — **baby grand Piano** on top, a warm
**Pad** underneath, **Strings** swelling in, **Shimmer** washing over it,
and a fixed-key **drone pad** humming underneath it all, through a big
stereo reverb. Built for Sunday morning, altar calls, and every quiet
moment in between. 🙏🏼

**New in v1.1.0:** drone pads (pick any of the 12 keys, smooth crossfade
when you change) and a brighter baby-grand piano layer that opens up with
your touch. Updating from v1.0.0 is a folder swap — saved projects keep
opening, and the drone starts off unless a preset turns it on.

![Holy Keys — Layers and Feel pages](docs/holy-keys-ui-v110.png)

## The sound

- **Piano (baby grand)** — synthesized baby-grand impression: triangle body
  + inharmonic partials + a short hammer transient. Soft touch stays warm,
  hard touch gets bright; low notes ring longer than high ones; pan follows
  the keyboard (low left, high right).
- **Pad** — two detuned saws through a dark low-pass, slow swell.
- **Strings** — two detuned saws, brighter, gentle vibrato, slow swell.
- **Shimmer** — sine one octave up, slowest swell, sent mostly to the reverb.
- **Drone** — fixed-key worship drone: root + fifth + octave, detuned and
  dark, breathing slowly. Independent of the chords you play — set the song
  key, turn it up, play free on top. Key changes crossfade over ~1.5 s; it
  keeps sounding while its level is up, so turn **Drone** to 0 for silence.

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
| **Drone + Baby Grand** | v1.1 — drone bed (55, key of C) under the baby grand |
| **Altar Drone** | v1.1 — deep drone (70, key of C), soft piano, long wash |

The drone presets start in the key of C — set your song key with the
**Drone Key** knob on the FEEL page.

## Controls (Q-Links / touch screen)

- **Page 1 — LAYERS:** Piano, Pad, Shimmer, Strings, Reverb, Brightness,
  Swell (how slowly the pad/strings/shimmer bloom in), Volume
- **Page 2 — FEEL:** Release (how long it rings after you lift your hands),
  Velocity (how much your touch changes the volume), **Drone** (drone level,
  down = off), **Drone Key** (all 12 keys), Room Size, Volume

Touch a control on screen to grab it with the Q-Link knobs.

## Requirements

- Akai MPC standalone running **MPC OS 3.10.1 or later**
  (MPC X, X SE, Live, Live II, One, One+, Key 61, Key 37, Force, Live III, XL).
- **v1.0.0 was tested by the owner on an MPC Key 37 running OS 3.11.0.**
  v1.1.0 passed the Akai validator and host simulator; owner hardware
  testing of v1.1.0 is in progress. Other models use the same package
  (32-bit and 64-bit builds are both included) — reports welcome.
- Holy Keys is an **instrument**, so it does **not** run on the MPC Sample
  (that one takes effect plugins only).

## Download & install

Grab **HolyKeys-v1.1.0.zip** from the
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
