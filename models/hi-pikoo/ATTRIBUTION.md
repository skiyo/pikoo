# Hi, Pikoo · wake model sources

The training pipeline used synthetic target phrases, similar and incomplete phrases, ordinary speech and environmental negatives. The detector runs locally. The model card summarizes the evaluation. Source recordings, speech generators and personal data stay outside the package.

| Source | Use and attribution |
|---|---|
| [OpenAI API](https://openai.com/policies/services-agreement/) | Synthetic examples from authored prompts using `gpt-realtime-2.1`. [Account and use record](PERMISSION.md) |
| [Kokoro-82M, hexgrad](https://huggingface.co/hexgrad/Kokoro-82M) | Local phonetic contrasts. Apache-2.0 model |
| [Piper en_US-libritts_r-medium](https://huggingface.co/rhasspy/piper-voices/tree/3ec800d/en/en_US/libritts_r/medium) | Aligned synthesis, held-out voices and pause tests. Voice model based on [LibriTTS-R](https://www.openslr.org/141/), Koizumi et al., CC BY 4.0 dataset |
| [FLEURS, Google](https://huggingface.co/datasets/google/fleurs) | Mandarin speech negatives, `cmn_hans_cn`, Conneau et al., CC BY 4.0 |
| [LibriSpeech, Panayotov et al.](https://www.openslr.org/12/) | English speech negatives and separate continuous evaluation, CC BY 4.0 |
| [MUSAN, Snyder, Chen and Povey](https://www.openslr.org/17/) | Environmental sounds from the Freesound subset, CC BY 4.0 corpus |

Processing included resampling, timing changes, level variation, noise mixing, feature extraction and quantization.

[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) · [Model terms](LICENSE.md)
