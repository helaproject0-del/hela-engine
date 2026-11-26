#!/usr/bin/env python3
"""
Synthesize 10 Cinema-Grade 44.1 kHz 16-bit Sci-Fi Horror WAV Sound Effects
for USCSS ACHERON // SUB-LEVEL 04 (Alien: Isolation x Resident Evil).
"""
import math
import os
import random
import struct
import wave

OUT_DIR = os.path.join(os.path.dirname(__file__), "..", "assets", "audio", "xenolab")
os.makedirs(OUT_DIR, exist_ok=True)
SR = 44100


def write_wav(name, samples):
    path = os.path.join(OUT_DIR, name)
    with wave.open(path, "w") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        buf = bytearray()
        for s in samples:
            v = max(-1.0, min(1.0, s))
            buf.extend(struct.pack("<h", int(v * 32760.0)))
        w.writeframes(buf)
    print(f"Wrote {name} ({len(samples)/SR:.2f}s)")


def lowpass(samples, cutoff_hz):
    rc = 1.0 / (2.0 * math.pi * cutoff_hz)
    dt = 1.0 / SR
    alpha = dt / (rc + dt)
    out = [0.0] * len(samples)
    y = 0.0
    for i, x in enumerate(samples):
        y += alpha * (x - y)
        out[i] = y
    return out


def gen_ambience_hull():
    """6-second seamless Nostromo sub-bass hull drone + dark air filtration + distant metal groan."""
    dur = 6.0
    n = int(SR * dur)
    rng = random.Random(101)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    air = lowpass(noise, 260.0)
    samples = []
    for i in range(n):
        t = i / SR
        # Seamless loop harmonics (exact integer cycles over 6s!)
        sub = 0.36 * math.sin(2 * math.pi * 38.0 * t) + 0.24 * math.sin(2 * math.pi * 57.0 * t)
        beat = 0.65 + 0.35 * math.sin(2 * math.pi * (2.0 / dur) * t)
        groan = 0.10 * math.sin(2 * math.pi * 92.0 * t + 1.8 * math.sin(2 * math.pi * (1.0 / dur) * t))
        s = (sub * beat + groan + air[i] * 0.42) * 0.72
        samples.append(s)
    write_wav("xeno_ambience_hull.wav", samples)


def gen_tracker_ping():
    """Iconic Alien: Isolation Motion Tracker sonar ping (crisp resonant phosphor blip)."""
    dur = 0.22
    n = int(SR * dur)
    samples = []
    for i in range(n):
        t = i / SR
        env = math.exp(-t * 24.0) * (1.0 - math.exp(-t * 900.0))
        sig = (0.72 * math.sin(2 * math.pi * 2480.0 * t) +
               0.25 * math.sin(2 * math.pi * 4960.0 * t) +
               0.12 * math.sin(2 * math.pi * 1240.0 * t))
        samples.append(sig * env * 0.85)
    write_wav("xeno_tracker_ping.wav", samples)


def gen_blast_door_open():
    """Heavy hydraulic airlock door: latch clunk -> pressurized steam hiss -> heavy slide -> soft thud."""
    dur = 1.45
    n = int(SR * dur)
    rng = random.Random(202)
    raw_n = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    hiss = lowpass(raw_n, 2800.0)
    rumble = lowpass(raw_n, 180.0)
    samples = []
    for i in range(n):
        t = i / SR
        # Initial metallic bolt clunk (t=0..0.12)
        clunk = math.exp(-t * 38.0) * (0.65 * math.sin(2 * math.pi * 115.0 * t) + 0.35 * math.sin(2 * math.pi * 340.0 * t))
        # Pressurized pneumatic steam hiss (t=0.04..0.55)
        hiss_env = math.exp(-max(0.0, t - 0.04) * 5.2) * (1.0 if t >= 0.04 else 0.0)
        # Heavy sliding rail rumble (t=0.12..1.18)
        slide_env = math.sin(math.pi * min(1.0, max(0.0, (t - 0.10) / 1.12))) if 0.10 <= t <= 1.22 else 0.0
        motor = 0.22 * math.sin(2 * math.pi * (68.0 + 18.0 * slide_env) * t) * slide_env
        # Final heavy bulkhead lock thud (t=1.22..1.45)
        thud = math.exp(-max(0.0, t - 1.20) * 26.0) * 0.55 * math.sin(2 * math.pi * 72.0 * t) if t >= 1.20 else 0.0
        samples.append((clunk + hiss[i] * hiss_env * 0.45 + rumble[i] * slide_env * 1.15 + motor + thud) * 0.85)
    write_wav("xeno_blast_door_open.wav", samples)


def gen_blast_door_slam():
    """Violent heavy steel blast door SLAM for lockdown/ghost scares."""
    dur = 1.15
    n = int(SR * dur)
    rng = random.Random(303)
    noise = lowpass([rng.uniform(-1.0, 1.0) for _ in range(n)], 1400.0)
    samples = []
    for i in range(n):
        t = i / SR
        impact = math.exp(-t * 14.0) * math.sin(2 * math.pi * (95.0 - 45.0 * min(1.0, t * 4)) * t)
        clang = math.exp(-t * 6.5) * (0.35 * math.sin(2 * math.pi * 242.0 * t) + 0.25 * math.sin(2 * math.pi * 417.0 * t))
        tail = noise[i] * math.exp(-t * 8.0) * 0.85
        samples.append(math.tanh((impact * 1.1 + clang + tail) * 1.35) * 0.92)
    write_wav("xeno_blast_door_slam.wav", samples)


def gen_klaxon_alarm():
    """Iconic Nostromo / Quarantine two-tone emergency klaxon siren."""
    dur = 1.60
    n = int(SR * dur)
    samples = []
    for i in range(n):
        t = i / SR
        # Two sharp urgent pulses
        pulse = 0.0
        for p0 in (0.04, 0.84):
            dt = t - p0
            if 0.0 <= dt <= 0.52:
                env = min(1.0, dt * 40.0) * min(1.0, (0.52 - dt) * 18.0)
                freq = 510.0 - 110.0 * (dt / 0.52)
                # Harsh brassy sawtooth-like klaxon harmonics
                w = (0.55 * math.sin(2 * math.pi * freq * t) +
                     0.30 * math.sin(2 * math.pi * freq * 2.0 * t) +
                     0.18 * math.sin(2 * math.pi * freq * 3.0 * t))
                pulse += math.tanh(w * 1.6) * env
        samples.append(pulse * 0.62)
    write_wav("xeno_klaxon_alarm.wav", samples)


def gen_alien_hiss():
    """Terrifying wet organic Xenomorph predatory hiss & throat rattle."""
    dur = 1.35
    n = int(SR * dur)
    rng = random.Random(404)
    raw = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    lp = lowpass(raw, 1200.0)
    hi = [raw[i] - lp[i] for i in range(n)]
    samples = []
    for i in range(n):
        t = i / SR
        env = math.sin(math.pi * (t / dur)) ** 0.7
        rattle = 0.65 + 0.35 * math.sin(2 * math.pi * (28.0 + 14.0 * math.sin(t * 5.0)) * t)
        rasp = 0.20 * math.sin(2 * math.pi * (380.0 + 180.0 * math.sin(t * 7.0)) * t)
        samples.append(math.tanh((hi[i] * 0.95 * rattle + rasp) * env * 1.4) * 0.80)
    write_wav("xeno_alien_hiss.wav", samples)


def gen_alien_screech():
    """Brutal ear-splitting multi-harmonic Xenomorph jumpscare shriek + sub-bass slam!"""
    dur = 1.50
    n = int(SR * dur)
    rng = random.Random(505)
    raw = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    samples = []
    for i in range(n):
        t = i / SR
        # Massive horror brass/sub slam at t=0
        boom = math.exp(-t * 5.5) * math.sin(2 * math.pi * (62.0 - 22.0 * min(1.0, t)) * t) * 1.2
        # Dissonant metallic screech sweep
        s_env = min(1.0, t * 45.0) * math.exp(-max(0.0, t - 0.15) * 2.2)
        f1 = 920.0 + 520.0 * math.exp(-t * 3.0) + 90.0 * math.sin(2 * math.pi * 36.0 * t)
        f2 = f1 * 1.414  # dissonant tritone!
        f3 = f1 * 2.13
        shriek = (0.45 * math.sin(2 * math.pi * f1 * t) +
                  0.35 * math.sin(2 * math.pi * f2 * t) +
                  0.25 * math.sin(2 * math.pi * f3 * t) +
                  0.35 * raw[i]) * s_env
        samples.append(math.tanh((boom + shriek * 1.25) * 1.3) * 0.95)
    write_wav("xeno_alien_screech.wav", samples)


def gen_vent_thud():
    """Heavy overhead steel air-duct thud + metallic claw scrape scare."""
    dur = 1.10
    n = int(SR * dur)
    rng = random.Random(606)
    noise = lowpass([rng.uniform(-1.0, 1.0) for _ in range(n)], 1800.0)
    samples = []
    for i in range(n):
        t = i / SR
        s = 0.0
        for t0, amp in ((0.03, 0.95), (0.34, 0.72), (0.68, 0.50)):
            dt = t - t0
            if dt >= 0.0:
                s += amp * math.exp(-dt * 18.0) * (0.7 * math.sin(2 * math.pi * 88.0 * dt) + 0.4 * math.sin(2 * math.pi * 215.0 * dt))
        scrape = noise[i] * math.exp(-abs(t - 0.55) * 8.0) * 0.35
        samples.append(math.tanh((s + scrape) * 1.2) * 0.85)
    write_wav("xeno_vent_thud.wav", samples)


def gen_bulb_pop():
    """Fluorescent ballast buzz -> sharp glass POP -> crackling electrical arc sparks."""
    dur = 0.95
    n = int(SR * dur)
    rng = random.Random(707)
    samples = []
    for i in range(n):
        t = i / SR
        s = 0.0
        if t < 0.22:
            s += 0.16 * math.sin(2 * math.pi * 120.0 * t) + 0.08 * math.sin(2 * math.pi * 360.0 * t)
        elif t < 0.28:
            dt = t - 0.22
            s += math.exp(-dt * 65.0) * (rng.uniform(-1.0, 1.0) * 0.9 + 0.6 * math.sin(2 * math.pi * 420.0 * dt))
        else:
            # Random spark crackles
            if rng.random() < 0.04:
                s += rng.uniform(-0.7, 0.7) * math.exp(-(t - 0.28) * 3.2)
        samples.append(max(-1.0, min(1.0, s * 0.9)))
    write_wav("xeno_bulb_pop.wav", samples)


def gen_heartbeat():
    """Deep chest-pounding double lub-dub horror heartbeat."""
    dur = 0.72
    n = int(SR * dur)
    samples = []
    for i in range(n):
        t = i / SR
        s = 0.0
        for t0, amp, freq in ((0.02, 0.95, 52.0), (0.24, 0.68, 46.0)):
            dt = t - t0
            if dt >= 0.0:
                s += amp * math.exp(-dt * 20.0) * math.sin(2 * math.pi * freq * dt)
        samples.append(math.tanh(s * 1.2) * 0.88)
    write_wav("xeno_heartbeat.wav", samples)


def gen_pulse_rifle():
    """Iconic Aliens M41A 10mm Caseless Pulse Rifle crisp metallic-tech bark!"""
    dur = 0.16
    n = int(SR * dur)
    rng = random.Random(811)
    raw = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    bp = lowpass(raw, 4200.0)
    samples = []
    for i in range(n):
        t = i / SR
        punch = math.exp(-t * 52.0) * math.sin(2 * math.pi * (240.0 - 140.0 * min(1.0, t * 18.0)) * t)
        # Signature Aliens high-pitched electronic-metallic whine-crack!
        bark = math.exp(-t * 36.0) * (0.48 * math.sin(2 * math.pi * 1380.0 * t) + 0.30 * math.sin(2 * math.pi * 2760.0 * t))
        crack = bp[i] * math.exp(-t * 30.0) * 0.95
        samples.append(math.tanh((punch * 1.15 + bark * 0.85 + crack) * 1.45) * 0.92)
    write_wav("xeno_pulse_rifle.wav", samples)


def gen_flamethrower():
    """Pressurized M240 Incinerator roaring napalm jet burst."""
    dur = 0.42
    n = int(SR * dur)
    rng = random.Random(812)
    raw = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    roar = lowpass(raw, 950.0)
    hiss = lowpass(raw, 3600.0)
    samples = []
    for i in range(n):
        t = i / SR
        env = min(1.0, t * 24.0) * min(1.0, (dur - t) * 10.0)
        flick = 0.72 + 0.28 * math.sin(2 * math.pi * 22.0 * t + 1.4 * math.sin(2 * math.pi * 7.0 * t))
        s = (roar[i] * 1.45 + (hiss[i] - roar[i]) * 0.55) * env * flick
        samples.append(math.tanh(s * 1.35) * 0.88)
    write_wav("xeno_flamethrower.wav", samples)


def gen_plasma_cutter():
    """Heavy industrial X-09 Plasma Cutter electromagnetic discharge thump + zap."""
    dur = 0.28
    n = int(SR * dur)
    rng = random.Random(813)
    samples = []
    for i in range(n):
        t = i / SR
        freq = 860.0 * math.exp(-t * 14.0) + 115.0
        zap = math.exp(-t * 16.0) * (0.65 * math.sin(2 * math.pi * freq * t) + 0.35 * math.sin(2 * math.pi * freq * 2.02 * t))
        sub = math.exp(-t * 22.0) * math.sin(2 * math.pi * 74.0 * t) * 0.85
        spark = rng.uniform(-0.35, 0.35) * math.exp(-t * 28.0)
        samples.append(math.tanh((zap + sub + spark) * 1.4) * 0.92)
    write_wav("xeno_plasma_cutter.wav", samples)


def gen_railgun():
    """Hypersonic M42A Electromagnetic Railgun crack + sub-bass shockwave + capacitor whine."""
    dur = 0.65
    n = int(SR * dur)
    rng = random.Random(814)
    raw = lowpass([rng.uniform(-1.0, 1.0) for _ in range(n)], 5200.0)
    samples = []
    for i in range(n):
        t = i / SR
        boom = math.exp(-t * 8.0) * math.sin(2 * math.pi * (140.0 * math.exp(-t * 5.0) + 42.0) * t) * 1.25
        crack = raw[i] * math.exp(-t * 18.0) * 1.1
        ring = math.exp(-t * 4.5) * (0.28 * math.sin(2 * math.pi * (1850.0 - 900.0 * t) * t))
        samples.append(math.tanh((boom + crack + ring) * 1.45) * 0.95)
    write_wav("xeno_railgun.wav", samples)


def gen_pain_screech():
    """Shrill wounded Xenomorph recoil/burn shriek when staggered by heavy weapons!"""
    dur = 0.72
    n = int(SR * dur)
    rng = random.Random(815)
    samples = []
    for i in range(n):
        t = i / SR
        env = min(1.0, t * 35.0) * math.exp(-max(0.0, t - 0.08) * 3.8)
        f = 1280.0 - 420.0 * t + 140.0 * math.sin(2 * math.pi * 44.0 * t)
        s = (0.45 * math.sin(2 * math.pi * f * t) +
             0.35 * math.sin(2 * math.pi * f * 1.37 * t) +
             0.30 * rng.uniform(-1.0, 1.0)) * env
        samples.append(math.tanh(s * 1.4) * 0.88)
    write_wav("xeno_pain_screech.wav", samples)


def gen_acid_sizzle():
    """Molecular acid splatter hiss on deck steel."""
    dur = 0.55
    n = int(SR * dur)
    rng = random.Random(816)
    raw = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    lp = lowpass(raw, 1800.0)
    samples = []
    for i in range(n):
        t = i / SR
        hi = raw[i] - lp[i]
        env = min(1.0, t * 40.0) * math.exp(-t * 4.2)
        pop = 1.0 + (0.6 if rng.random() < 0.02 else 0.0)
        samples.append(max(-1.0, min(1.0, hi * env * pop * 0.78)))
    write_wav("xeno_acid_sizzle.wav", samples)


def gen_medstim():
    """Pneumatic bio-med injector hiss + soothing chime."""
    dur = 0.62
    n = int(SR * dur)
    rng = random.Random(817)
    raw = lowpass([rng.uniform(-1.0, 1.0) for _ in range(n)], 3200.0)
    samples = []
    for i in range(n):
        t = i / SR
        hiss = raw[i] * math.exp(-t * 8.0) * 0.55
        chime = math.exp(-max(0.0, t - 0.14) * 6.5) * (0.45 * math.sin(2 * math.pi * 880.0 * t) + 0.30 * math.sin(2 * math.pi * 1320.0 * t)) if t >= 0.14 else 0.0
        samples.append(max(-1.0, min(1.0, (hiss + chime) * 0.88)))
    write_wav("xeno_medstim.wav", samples)


def gen_weapon_switch():
    """Crisp metallic tactical weapon rack slide & bolt click."""
    dur = 0.18
    n = int(SR * dur)
    rng = random.Random(818)
    raw = lowpass([rng.uniform(-1.0, 1.0) for _ in range(n)], 2600.0)
    samples = []
    for i in range(n):
        t = i / SR
        c1 = math.exp(-t * 75.0) * math.sin(2 * math.pi * 620.0 * t) * 0.7
        c2 = math.exp(-max(0.0, t - 0.075) * 65.0) * math.sin(2 * math.pi * 920.0 * t) * 0.8 if t >= 0.075 else 0.0
        slide = raw[i] * math.exp(-t * 18.0) * 0.45
        samples.append(max(-1.0, min(1.0, (c1 + c2 + slide) * 0.85)))
    write_wav("xeno_weapon_switch.wav", samples)


def gen_ui_tones():
    """Sleek Weyland-Yutani CRT terminal hover blip & confirm beep."""
    for name, f0, f1, dur in (("xeno_ui_hover.wav", 1180.0, 1420.0, 0.055), ("xeno_ui_select.wav", 920.0, 1680.0, 0.11)):
        n = int(SR * dur)
        samples = []
        for i in range(n):
            t = i / SR
            env = min(1.0, t * 220.0) * math.exp(-t * (42.0 if dur < 0.08 else 24.0))
            freq = f0 + (f1 - f0) * (t / dur)
            samples.append(math.sin(2 * math.pi * freq * t) * env * 0.55)
        write_wav(name, samples)


if __name__ == "__main__":
    gen_ambience_hull()
    gen_tracker_ping()
    gen_blast_door_open()
    gen_blast_door_slam()
    gen_klaxon_alarm()
    gen_alien_hiss()
    gen_alien_screech()
    gen_vent_thud()
    gen_bulb_pop()
    gen_heartbeat()
    gen_pulse_rifle()
    gen_flamethrower()
    gen_plasma_cutter()
    gen_railgun()
    gen_pain_screech()
    gen_acid_sizzle()
    gen_medstim()
    gen_weapon_switch()
    gen_ui_tones()
    print("All 20 Xenolab cinema sci-fi horror & arsenal WAVs generated!")
