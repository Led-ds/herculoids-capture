# Test Fixtures

## `tone_neg2000hz_8ksps_cu8.iq`

- **Format**: SigMF `cu8` (unsigned 8-bit interleaved I/Q, 2 bytes per complex sample), com canais `I` e `Q` invertidos em relação a `tone_pos2000hz_8ksps_cu8.iq`.
- **Sample rate**: `8000` samples/s (8 kHz).
- **Length**: 8 complex samples (16 bytes).
- **Exact byte sequence** (duas repetições de `(128, 255), (255, 128), (128, 0), (0, 128)`):
  ```
  80 FF FF 80 80 00 00 80 80 FF FF 80 80 00 00 80
  ```
- **Finalidade**: teste negativo de inversão `I/Q` no `spaceGhost-spectrum` — o pico espectral deve deslocar para `-2000 Hz`.

---

## `tone_pos2000hz_8ksps_cu8.iq`

- **Format**: SigMF `cu8` (unsigned 8-bit interleaved I/Q, 2 bytes per complex sample).
- **Sample rate**: `8000` samples/s (8 kHz).
- **Length**: 8 complex samples (16 bytes).
- **Exact byte sequence** (two repetitions of `(255, 128), (128, 255), (0, 128), (128, 0)`):
  ```
  FF 80 80 FF 00 80 80 00 FF 80 80 FF 00 80 80 00
  ```
- **Mathematical interpretation (Python contract)**:
  Using `offset = 127.5` and `scale = 127.5`:
  `z[n] = ((I[n] - 127.5) + 1j * (Q[n] - 127.5)) / 127.5`
  produces a complex phasor rotating counterclockwise by $+\pi/2$ radians/sample, i.e., a tone at $+F_s / 4 = +2000\text{ Hz}$.
  If I and Q are swapped (inverted), the tone shifts to $-2000\text{ Hz}$.
