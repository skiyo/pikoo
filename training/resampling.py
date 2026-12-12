# SPDX-License-Identifier: Apache-2.0
"""Audio conversion shared by the training and evaluation frontends."""
import numpy as np


def resample(pcm, rate):
    """Windowed-sinc anti-alias filter plus interpolation; NumPy only."""
    x = np.asarray(pcm, dtype=np.float64)
    if rate > 16000:
        positions = np.arange(-48, 49)
        cutoff = .45 * 16000 / rate
        taps = 2 * cutoff * np.sinc(2 * cutoff * positions) * np.hamming(len(positions))
        taps /= taps.sum()
        x = np.convolve(x, taps, mode='same')
    count = round(len(pcm) * 16000 / rate)
    return np.interp(np.arange(count) * rate / 16000, np.arange(len(x)), x)
