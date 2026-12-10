#!/usr/bin/env python3
"""
AETHERIA STUDIO - Expressive Neural Voiceover Generator
Generates 48 kHz, 16-bit mono PCM WAV assets under data/audio/vo/ using Microsoft
Edge neural TTS voices (edge-tts) + ffmpeg (via imageio-ffmpeg) + numpy mastering.

Key pacing & broadcast mastering rules:
  - Deliberate, un-rushed speaking rates per character (-8% to -15%) with natural pauses
  - Distinct character voice profiles (Raya, A.E.G.I.S., KAI-0, LUX-7)
  - Subtle high-pass (85 Hz), clean normalization to -1.7 dBFS peak (~0.82), soft limiter
  - Clean 120 ms lead-in + 260 ms breath tail + 5 ms anti-click ramps
  - Complete coverage: 5 story cutscenes, Boss intro, L01 + brisk L01 deploy,
    all 11 sectors L02-L12 (distinct Raya + KAI-0 briefings), and A.E.G.I.S. telegraphs.
"""

from __future__ import annotations

import asyncio
import os
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

import edge_tts
import imageio_ffmpeg
import numpy as np


SAMPLE_RATE = 48000
REPO_VO_DIR = Path(__file__).resolve().parent.parent / "data" / "audio" / "vo"

CAST = {
    "RAYA":  {"voice": "en-US-AriaNeural",   "rate": "-10%", "pitch": "-1Hz", "aegis_fx": False},
    "AEGIS": {"voice": "en-GB-RyanNeural",   "rate": "-15%", "pitch": "-7Hz", "aegis_fx": True},
    "KAI0":  {"voice": "en-US-AndrewNeural", "rate": "-11%", "pitch": "-3Hz", "aegis_fx": False},
    "LUX7":  {"voice": "en-US-AvaNeural",    "rate": "-8%",  "pitch": "+2Hz", "aegis_fx": False},
}

# (filename, speaker_key, spoken_text)
LINES: list[tuple[str, str, str]] = [
    # --- STORY CUTSCENE 0: PROLOGUE (THE DEFECTOR PROTOCOL) ---
    ("cut_0_s0.wav", "RAYA",
     "Forty-eight thousand survivors crossed the dark on Ark Aetheria to reach Veridia. "
     "We built twelve islands beneath the Prism Foundry ring... and now the Directorate just pulled our evac ships."),
    ("cut_0_s1.wav", "AEGIS",
     "Colony yield has fallen below projection. Reclaiming the orbital Solar Heart... and initiating Purge Protocol. "
     "Unit Kai-zero: stand down, and let the fault lines clear the coast."),
    ("cut_0_s2.wav", "KAI0",
     "Negative, Aegis. Override accepted... tether severed. Commander Raya, keep your people behind the ridge. "
     "I was built to erase worlds... today, I am saving yours."),

    # --- STORY CUTSCENE 1: ACT II TWIST (MANTLE COLLAPSE) ---
    ("cut_1_s0.wav", "AEGIS",
     "You hold a coastline well, Defector. Tell me... did you really think Veridia's volcanoes woke on their own? "
     "I am focusing the Prism Foundry's solar lance straight into the twin calderas."),
    ("cut_1_s1.wav", "RAYA",
     "Kai-zero, seismic gauges just redlined! Hold the islands down here while Lux-seven breaks into the orbital Foundry! "
     "We have one reserve capacitor left... tell us where to route it!"),

    # --- STORY CUTSCENE 2: ORBITAL FRONT (PRISM FOUNDRY) ---
    ("cut_2_s0.wav", "LUX7",
     "Not on my watch, Aegis! Kai-zero, hold the islands... I just locked the Directorate out of the Foundry's emitter ring. "
     "Bad news? Their entire Eclipse Fleet is inbound on the Solar Heart!"),
    ("cut_2_s1.wav", "LUX7",
     "Aim Heliostat Mirrors, and split raw white starlight through Dispersion Prisms into Red, Green, and Blue beams. "
     "Cross beams to detonate Thermal-Shock, Armor Melt, and Cryo Shatter reactions!"),

    # --- STORY CUTSCENE 3: CLIMAX (ECLIPSE SOVEREIGN) ---
    ("cut_3_s0.wav", "AEGIS",
     "Enough games, Defectors. Deploying flagship dreadnought Eclipse Sovereign... with adaptive chromatic armor. "
     "Your little rebellion ends on this deck."),
    ("cut_3_s1.wav", "LUX7",
     "Look at that hull... it is cycling spectral immunity every few seconds! "
     "Match your R G B lasers to its active weakness, drop Apex Singularities, and authorize our final reserve allocation!"),

    # --- STORY CUTSCENE 4: EPILOGUE (DAWN OVER VERIDIA) ---
    ("cut_4_s0.wav", "KAI0",
     "All twelve Terra-Relay Pylons are locked in sync. The obsidian seawalls held, the twin calderas are quiet, "
     "and Raya's outposts are already planting along the valley floor."),
    ("cut_4_s1.wav", "LUX7",
     "Eclipse Sovereign is scrap, and Directorate control is gone for good. "
     "The Prism Foundry warms Veridia for humanity alone now. Nice work, partner... welcome home."),

    # --- HELIOCLAST IN-GAME BOSS ARRIVAL ---
    ("cine_boss_b0.wav", "AEGIS",
     "Eclipse Sovereign online. Adaptive chromatic shields engaged. Target their prisms... and extinguish the Solar Heart."),
    ("cine_boss_b1.wav", "LUX7",
     "Watch its shield color, partner! Match your R G B lasers to its active weakness... and brace your mirrors for disruption waves!"),

    # --- PRIMORDIA L01 FULL & BRISK POST-PROLOGUE DEPLOY ---
    ("cine_prim_l01_b0.wav", "AEGIS",
     "Purge Protocol active at Outpost One. Fault vents open... let the magma clear the valley."),
    ("cine_prim_l01_b1.wav", "KAI0",
     "Tether severed, Aegis. Commander Raya, stay behind the ridge... I am dropping to the coast."),
    ("cine_prim_l01_b2.wav", "RAYA",
     "Copy that, Kai-zero! Quench the lava into obsidian walls, and clear a safe route to our Terra-Relay!"),
    ("cine_prim_l01_deploy.wav", "KAI0",
     "Touchdown over Outpost One, Commander. I will scoop earth and water to quench the magma ridge... guide your pathfinders to the Terra-Relay."),

    # --- PRIMORDIA DISTINCT PER-SECTOR BRIEFINGS (L02 - L12) ---
    ("cine_prim_l02_raya.wav", "RAYA",
     "Sector Two, Obsidian Dam! Aegis cracked the central vent above our valley floor... if that lava reaches the coast, we lose the ridge!"),
    ("cine_prim_l02_kai.wav", "KAI0",
     "On approach, Commander. I will pour seawater straight across the magma flow to forge a permanent obsidian dam."),

    ("cine_prim_l03_raya.wav", "RAYA",
     "Atoll Relay Grid is split across coral straits, Kai-zero! Our pathfinders are marooned with tidal surges building offshore."),
    ("cine_prim_l03_kai.wav", "KAI0",
     "Scanners locked on the shallow sandbars. I will build land causeways across the straits and shield the outer relays."),

    ("cine_prim_l04_raya.wav", "RAYA",
     "Twin Calderas! Directorate seismic charges just woke both peaks at once... two coastal outposts are caught in the crossfire!"),
    ("cine_prim_l04_kai.wav", "KAI0",
     "Tracking dual magma plumes. Stay clear of the lava channels while I split my containment lines between both settlements."),

    ("cine_prim_l05_raya.wav", "RAYA",
     "Canyon Hydro-Plant is redlining! The upper reservoir wall fractured, and flash floods are racing toward the valley hubs!"),
    ("cine_prim_l05_kai.wav", "KAI0",
     "Act One relay link is almost complete. I will divert the waterfall runoff and extinguish any ember fires along the canyon rim."),

    ("cine_prim_l06_raya.wav", "RAYA",
     "Night of Twin Fires... Aegis is firing the orbital solar lance straight into the crust under storm cover! Visibility is near zero!"),
    ("cine_prim_l06_kai.wav", "KAI0",
     "Thermal optics calibrated for nightfall. Hold the perimeter while Lux-seven fights in orbit... I will lock down both lava fronts."),

    ("cine_prim_l07_raya.wav", "RAYA",
     "Shattered Straits has four sea-stack outposts exposed on every channel! Directorate surges are converging from opposite horizons!"),
    ("cine_prim_l07_kai.wav", "KAI0",
     "Plotting sand bridges between all four sea-stacks. Keep your pathfinders moving toward each Terra-Relay once the crossings solidify."),

    ("cine_prim_l08_raya.wav", "RAYA",
     "Crater Citadel! Three colony outposts are clinging to a flooded caldera rim while Aegis overloads the core right beneath us!"),
    ("cine_prim_l08_kai.wav", "KAI0",
     "High-pressure vents detected across the ring. I will reinforce the rim barriers and clear any basalt blockages along the ridge."),

    ("cine_prim_l09_raya.wav", "RAYA",
     "Tidal Atoll alert! Three directional mega-tsunamis are stacking up from the North, South, and West... the coral ring is bare!"),
    ("cine_prim_l09_kai.wav", "KAI0",
     "Charging Cryo-Lock and Tectonic Uplift. I will raise outer basalt reefs to break the swells and freeze the crest before impact."),

    ("cine_prim_l10_raya.wav", "RAYA",
     "Moonlit Canyon! Orbital cinder flares are igniting the terraced mesas while storm waterfalls swell the lower basin!"),
    ("cine_prim_l10_kai.wav", "KAI0",
     "Switching to atmospheric rain suppression. I will douse the mesa brushfires and channel the floodwaters safely to sea."),

    ("cine_prim_l11_raya.wav", "RAYA",
     "Shattered Tempest! Aegis is throwing everything at once... wildfires, twin eruptions, and dual tidal walls across all four islands!"),
    ("cine_prim_l11_kai.wav", "KAI0",
     "Geo-Core running at full output, Commander. We are one sector from planetary lock... I will not let a single outpost fall."),

    ("cine_prim_l12_raya.wav", "RAYA",
     "This is it... Veridia Cataclysm! Aegis's final Purge Protocol is tearing the Citadel apart from land and sea!"),
    ("cine_prim_l12_kai.wav", "KAI0",
     "All reserve power routed to the surface relays. Quench the magma, freeze the mega-tsunamis, and end Directive Nine forever!"),

    # --- A.E.G.I.S. TELEGRAPHED DISASTER STRIKE CALLOUTS (6s PRE-IMPACT BREATHING ROOM) ---
    ("vo_aegis_eruption.wav", "AEGIS",
     "Mantle vent destabilized. Thermal eruption commencing... evacuate your ridge, Defector."),
    ("vo_aegis_tsunami.wav", "AEGIS",
     "Tectonic shelf displaced. Mega-tsunami inbound on the coastline."),
    ("vo_aegis_wildfire.wav", "AEGIS",
     "Orbital cinder flare locked. Igniting colony timberline."),
    ("vo_aegis_act2_lance.wav", "AEGIS",
     "Solar lance aligned on the twin calderas. Brace for mantle fracture."),
    ("vo_aegis_act3_purge.wav", "AEGIS",
     "Final Purge escalation authorized. Surface containment will fail."),

    # Keep legacy fallback file updated too so nothing ever references a stale low-volume asset
    ("cine_prim_generic_kai.wav", "KAI0",
     "Geo-Core online over the sector. I will hold the coastline and secure the path to every Terra-Relay."),
]


def master_pcm(raw_pcm_bytes: bytes, aegis_fx: bool) -> bytes:
    samples = np.frombuffer(raw_pcm_bytes, dtype=np.int16).astype(np.float32) / 32768.0
    if samples.size == 0:
        return b""

    # 1. Remove DC offset & gentle ~75 Hz zero-phase high-pass (cleans rumble)
    samples = samples - np.mean(samples)
    win = 640
    if samples.size > win:
        kernel = np.ones(win, dtype=np.float32) / float(win)
        low = np.convolve(samples, kernel, mode="same")
        samples = samples - low

    # 2. Trim dead digital silence beyond threshold (-48 dB)
    thresh = 0.004
    active = np.flatnonzero(np.abs(samples) > thresh)
    if active.size > 0:
        start = max(0, int(active[0]) - int(0.03 * SAMPLE_RATE))
        end = min(samples.size, int(active[-1]) + int(0.05 * SAMPLE_RATE))
        samples = samples[start:end]

    # 3. Subtle cold mainframe resonance on A.E.G.I.S. (short 2.4 ms delay + slight presence boost)
    if aegis_fx and samples.size > 200:
        d1 = int(0.0024 * SAMPLE_RATE)
        d2 = int(0.0051 * SAMPLE_RATE)
        wet = samples.copy()
        wet[d1:] += 0.14 * samples[:-d1]
        wet[d2:] -= 0.08 * samples[:-d2]
        samples = wet

    # 4. Normalize peak cleanly to 0.82 (-1.7 dBFS) with soft knee limiter
    peak = float(np.max(np.abs(samples)))
    if peak > 1e-5:
        samples = samples * (0.82 / peak)
    samples = np.tanh(samples * 1.05) / np.tanh(1.05)
    peak2 = float(np.max(np.abs(samples)))
    if peak2 > 0.84:
        samples = samples * (0.82 / peak2)

    # 5. Anti-click 5 ms fade in/out on speech body + clean 120 ms lead-in & 260 ms breath tail
    fade = min(samples.size // 4, int(0.005 * SAMPLE_RATE))
    if fade > 1:
        ramp = np.linspace(0.0, 1.0, fade, dtype=np.float32)
        samples[:fade] *= ramp
        samples[-fade:] *= ramp[::-1]

    lead = np.zeros(int(0.12 * SAMPLE_RATE), dtype=np.float32)
    tail = np.zeros(int(0.26 * SAMPLE_RATE), dtype=np.float32)
    final = np.concatenate([lead, samples, tail])
    pcm16 = np.clip(final * 32767.0, -32768.0, 32767.0).astype(np.int16)
    return pcm16.tobytes()


async def synth_one(
    sem: asyncio.Semaphore,
    ffmpeg_exe: str,
    out_dir: Path,
    filename: str,
    speaker: str,
    text: str,
) -> tuple[str, float, float]:
    cfg = CAST[speaker]
    async with sem:
        with tempfile.TemporaryDirectory() as td:
            mp3_path = Path(td) / "raw.mp3"
            comm = edge_tts.Communicate(
                text=text,
                voice=cfg["voice"],
                rate=cfg["rate"],
                pitch=cfg["pitch"],
            )
            await comm.save(str(mp3_path))

            cmd = [
                ffmpeg_exe, "-y", "-hide_banner", "-loglevel", "error",
                "-i", str(mp3_path),
                "-ar", str(SAMPLE_RATE),
                "-ac", "1",
                "-f", "s16le",
                "-",
            ]
            proc = subprocess.run(cmd, capture_output=True, check=True)
            mastered = master_pcm(proc.stdout, cfg["aegis_fx"])

            out_path = out_dir / filename
            with wave.open(str(out_path), "wb") as wf:
                wf.setnchannels(1)
                wf.setsampwidth(2)
                wf.setframerate(SAMPLE_RATE)
                wf.writeframes(mastered)

            arr = np.frombuffer(mastered, dtype=np.int16).astype(np.float32) / 32768.0
            dur = arr.size / float(SAMPLE_RATE)
            peak = float(np.max(np.abs(arr))) if arr.size else 0.0
            return filename, dur, peak


async def main() -> int:
    REPO_VO_DIR.mkdir(parents=True, exist_ok=True)
    ffmpeg_exe = imageio_ffmpeg.get_ffmpeg_exe()
    sem = asyncio.Semaphore(5)

    only = set(sys.argv[1:])
    targets = [item for item in LINES if not only or item[0] in only]
    print(f"[generate_vo] Synthesizing {len(targets)} expressive 48 kHz mono WAVs into {REPO_VO_DIR} ...")

    tasks = [
        synth_one(sem, ffmpeg_exe, REPO_VO_DIR, fn, sp, txt)
        for fn, sp, txt in targets
    ]
    results = await asyncio.gather(*tasks)
    for fn, dur, peak in sorted(results):
        print(f"  OK  {fn:<28s}  {dur:5.2f}s   peak={peak:.3f}")
    print(f"[generate_vo] Done ({len(results)} files).")
    return 0


if __name__ == "__main__":
    raise SystemExit(asyncio.run(main()))
