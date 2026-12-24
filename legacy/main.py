from machine import Pin
from neopixel import NeoPixel
from time import ticks_ms, ticks_diff, sleep_ms
from math import cos
from random import getrandbits

led = NeoPixel(Pin(4, Pin.OUT), 1)
key = Pin(2, Pin.IN, Pin.PULL_UP)
names = ("Rainbow", "Ocean", "Heartbeat", "Candle", "Aurora", "Warm white")
levels = (12, 48, 110, 200)


def wave(ms, period):
    return (1 - cos(6.2831853 * (ms % period) / period)) / 2


def color(effect, ms):
    if effect == 0:
        return tuple(wave(ms + shift, 6000) ** 2 for shift in (3000, 1000, 5000))
    if effect == 1:
        glow = wave(ms, 3200)
        return 0, .02 + .65 * glow, .09 + .91 * glow
    if effect == 2:
        t = ms % 1300
        beat = max(0, 1 - abs(t - 130) / 120, .7 - abs(t - 390) / 180)
        return .04 + .96 * beat, 0, .12 * beat
    if effect == 3:
        flame = .52 + .25 * wave(ms, 840) + getrandbits(8) / 1150
        return flame, .24 * flame ** 2, .01
    if effect == 4:
        return .58 * wave(ms, 3200), .7 * wave(ms, 4900), .35 + .65 * wave(ms, 2300)
    if effect == 5:
        return 1, .58, .24
    return 0, 0, 0


def run():
    # Mode 0 cycles through the six effects. The last mode turns the LED off.
    mode, level = 0, 1
    start = changed = pressed = ticks_ms()
    raw = stable = 1
    last = None
    while True:
        now = ticks_ms()
        sample = key.value()
        if sample != raw:
            raw, changed = sample, now
        if raw != stable and ticks_diff(now, changed) >= 35:
            stable = raw
            if not stable:
                pressed = now
            elif ticks_diff(now, pressed) >= 800:
                level = (level + 1) % len(levels)
            else:
                mode = (mode + 1) % (len(names) + 2)
                start = now

        elapsed = ticks_diff(now, start)
        if elapsed >= 720000:
            start, elapsed = now, 0
        effect = mode - 1 if mode else (elapsed // 8000) % len(names)
        rgb = color(effect, elapsed)
        led[0] = tuple(round(c * levels[level]) for c in rgb)
        led.write()
        state = (mode, effect, level)
        if state != last:
            print("Auto" if not mode else "Manual",
                  names[effect] if effect < len(names) else "Off", levels[level], led[0])
            last = state
        sleep_ms(20)


if __name__ == "__main__":
    run()
