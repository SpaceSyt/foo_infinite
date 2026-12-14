# Third-party notices

Infinite links against the [foobar2000 SDK and pfc](https://www.foobar2000.org/SDK) by Peter Pawlowski. These libraries retain their original licenses. Their license texts are included in the SDK archive.

The optional setup script downloads the following third-party tools separately. The Infinite source license does not cover them.

- [uv](https://github.com/astral-sh/uv) and [Python](https://www.python.org/psf/license/)
- [NumPy](https://numpy.org/doc/stable/license.html), [ONNX Runtime](https://github.com/microsoft/onnxruntime), [SoundFile](https://github.com/bastibe/python-soundfile), [libsndfile](https://github.com/libsndfile/libsndfile) and [soxr](https://github.com/dofuuz/python-soxr)
- [MusiCNN](https://github.com/jordipons/musicnn) by Jordi Pons and collaborators, using the [AudioMuse-AI ONNX export](https://github.com/NeptuneHub/AudioMuse-AI/releases/tag/v5.0.0-model). Consult [AudioMuse-AI's model notices](https://github.com/NeptuneHub/AudioMuse-AI/blob/main/LICENSE) and the original model terms before redistributing the weights. The model is not included in this repository or its release archives.

The audio preprocessing uses 16 kHz mono audio, 96 Slaney mel bands and 187-frame patches. [Foo Sonic](https://github.com/thomasandro/foo_sonic) provided a reference for the ONNX input format and model checksum.
