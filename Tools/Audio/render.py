"""Render the BuiltToBreak bank; run with numpy, scipy and soundfile."""
import json
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy import signal

root = Path.home() / "Desktop/GreatSFX"
out = root / "BuiltToBreak"
out.mkdir(exist_ok=True)
rate = 48000
rng = np.random.default_rng(61469031)
bank = {}
tau = 2 * np.pi


def time(seconds):
    return np.arange(round(rate * seconds)) / rate


def noise(t, low, high):
    sos = signal.butter(3, [low, high], "bandpass", fs=rate, output="sos")
    x = signal.sosfilt(sos, rng.normal(size=len(t)))
    return x / x.std()


def save(name, x, peak, source="original", loop=False):
    key = "S_" + name
    if not loop:
        x[:96] *= np.linspace(0, 1, 96)
        x[-960:] *= np.linspace(1, 0, 960)
    x *= peak / np.max(abs(x))
    path = out / (key + ".wav")
    sf.write(path, x, rate, subtype="PCM_16")
    y, sr = sf.read(path)
    assert sr == rate and 0.01 < np.max(abs(y)) < 0.9
    if loop:
        assert np.max(abs(y[0] - y[-1])) < 0.025
    bank[key] = dict(source=source, loop=loop, frames=len(y), channels=sf.info(path).channels,
                     peak_db=round(20*np.log10(np.max(abs(y))), 2),
                     rms_db=round(10*np.log10(np.mean(y*y)), 2))


def sample(path, t, speed=1):
    x, sr = sf.read(root / path, always_2d=True)
    x = x.mean(axis=1)
    x = x[np.argmax(abs(x) > np.max(abs(x)) * 0.06):]
    return np.interp(t*sr*speed, np.arange(len(x)), x / np.max(abs(x)), right=0)


def publish():
    data = json.dumps(bank, indent=2) + chr(10)
    (out / "bank.json").write_text(data)
    Path(__file__).with_name("bank.json").write_text(data)


t = time(.21)
invalid = "Interact/Invalid/invalid.mp3"
save("BuildError", sample(invalid, t) + .22*np.sin(tau*165*t)*np.exp(-13*t), .35, invalid)


for name, path, speed, freq, length in [
    ("BuildPlace", "snap-hit-sfx.mp3", 1.6, 215, .29),
    ("BuildDelete", "Interact/Door/sfx-heavy-door-open.mp3", 2.4, 125, .36),
    ("BuildRotate", "Interact/Door/sfx-heavy-door-close.mp3", 3, 590, .16),
    ("Hit", "hit-sfx.mp3", 1.35, 365, .46),
]:
    t = time(length)
    x = sample(path, t, speed) * np.exp(-1.5*t/length)
    for ratio in [1, 2.74, 4.18]:
        x += .19*np.sin(tau*freq*ratio*t)*np.exp(-6*ratio*t)
    if name == "Hit":
        x = signal.sosfilt(signal.butter(2, 2800, fs=rate, output="sos"), x)
    save(name, x, .33 if name == "Hit" else .42, path)

for name, notes, step in [
    ("UI", [740, 1110], .034), ("Victory", [294, 440, 587, 740, 880], .14),
    ("Defeat", [294, 220, 175, 147], .21), ("Cargo", [493, 740], .075),
    ("Warning", [440, 554, 440, 554], .155), ("Repair", [370, 493, 740], .09),
    ("Launch", [147, 220, 293, 440], .105),
]:
    t = time(step*(len(notes)+2))
    x = np.zeros_like(t)
    for i, f in enumerate(notes):
        u = np.maximum(t-i*step, 0)
        phase = tau*f*u
        x += (np.sin(phase)+.24*np.sin(2.003*phase))*np.exp(-2*u/step)*(1-np.exp(-800*u))
    save(name, x, .22 if name == "UI" else .29)

for name, length, base, sweep in [
    ("Fire", .38, 75, 20), ("Explosion", 2.1, 39, 9), ("Hover", .62, 260, -24)
]:
    t = time(length)
    x = np.sin(tau*(base*t-sweep*np.exp(-14*t)))*np.exp(-8*t/length)
    x += noise(t, 40, 250)*np.exp(-4*t/length)
    x += noise(t, 320, 6800)*np.exp(-26*t/length)*.76
    if name == "Explosion":
        for onset in [.08, .17, .38, .61]:
            u = np.maximum(0, t-onset)
            x += noise(t, 60, 1300)*np.exp(-8*u)*(1-np.exp(-180*u))*.45
    # Preserve the body without hard saturation. Round the initial crack before peak normalization.
    heavy = name == "Explosion"
    x = np.tanh(.48*x) * (1-np.exp(-t/(.012 if heavy else .004)))
    x = signal.sosfilt(signal.butter(2, 1550 if heavy else 3000, fs=rate, output="sos"), x)
    save(name, x, .38 if heavy else .32)

for name, low, high in [("Wind", 84, 760), ("Engine", 45, 300), ("Hangar", 120, 440)]:
    t = time(9)
    x = noise(t, low, high)*(.65+.18*np.sin(2.4*t)+.13*np.sin(3.71*t))
    if name != "Wind":
        f = 73 if name == "Engine" else 49
        x += sum(np.sin(tau*(f*i*t+.12*np.sin(i*t)))/i for i in [1, 2, 4, 7])
    blend = np.linspace(0, 1, rate)
    x[:rate] = x[:rate]*blend+x[-rate:]*(1-blend)
    save(name, x[:-rate], .32, loop=True)


def score(name, beat, roots, density):
    """Wrap releases and stereo taps into the next downbeat for gapless looping."""
    n = round(rate*beat*4*len(roots))
    mix = np.zeros((n, 2))

    def add(start, x, pan=0):
        i = round(rate*beat*start) % n
        a = min(n-i, len(x))
        stereo = x[:, None]*np.sqrt([1-pan, 1+pan])
        mix[i:i+a] += stereo[:a]
        mix[:len(x)-a] += stereo[a:]

    pad = time(beat*6)
    pluck = time(beat*2)
    drum = time(.42)
    for bar, root_note in enumerate(roots):
        start = bar*4
        chord = [0, 7, 15 if root_note in (38, 45, 40) else 16, 26]
        for j, interval in enumerate(chord):
            f = 440*2**((root_note+interval-69)/12)
            phase = tau*pad*f
            x = np.sin(phase)+.42*np.sin(phase*1.003)+.19*np.sin(phase*2)
            add(start, x*np.sin(np.pi*pad/(6*beat))**2*.24, (-1)**j*.36)
        for k in range(density):
            note = chord[(k+bar//2) % 4]+12
            f = 440*2**((root_note+note-69)/12)
            phase = tau*f*pluck
            x = (np.sin(phase)+.25*np.sin(phase*3.01))*(1-np.exp(-140*pluck))*np.exp(-5*pluck)
            pos = start + 4*k/density
            add(pos, x*.24, .3)
            add(pos+.75, x*.09, -.66)
        if density >= 4:
            for offset in ([0, 1.5, 2, 3.5] if density == 8 else [0, 2]):
                kick = np.sin(tau*(49*drum-2.4*np.exp(-29*drum)))
                add(start+offset, kick*np.exp(-12*drum)*(1-np.exp(-900*drum))*.74)
                add(start+offset+.5, noise(drum, 3800, 8900)*np.exp(-48*drum)*.09, -.3)
    # Taper the drum attack and wrap a short seam without changing bar length.
    blend = np.linspace(0, 1, 128)[:, None]
    mix[:128] = mix[-1]*(1-blend) + mix[:128]*blend
    save(name, mix, .36, loop=True)


score("Menu", .75, [38, 34, 41, 36, 38, 34, 43, 36]*2, 2)
score("Explore", .625, [41, 36, 38, 34, 41, 43, 45, 36]*2, 4)
score("Battle", .5, [38, 38, 34, 36, 38, 41, 40, 34]*2, 8)

# Loose grit followed by a low settling thud; digging scatters longer than filling.
for name, length, taps in [("Dig", .68, 18), ("Fill", .44, 8)]:
    t = time(length)
    x = noise(t, 65, 290)*np.exp(-7*t/length)
    grit = noise(t, 330, 2050)
    for onset in rng.uniform(0, length*.68, taps):
        u = np.maximum(t-onset, 0)
        x += .3*grit*(1-np.exp(-500*u))*np.exp(-65*u-onset*3)
    save(name, x, .35)
publish()
