# E3 first screenshot, hosted x86_64, 2026-12-13

Visual milestone, not the E3 qualification. `xvfb-run -a -s "-screen 0 1280x1024x24"
python3 tests/e3_screenshot.py` with `INFERENCE_ROOT=~/aros-inference-e2-claude`
(inference.library 7.0, dialogue profile). The viewer was started as
`SYS:Tools/Passarela SELECT=smollm ASSESS` on a catalog of three packages
registered by the CLI (`setup.log`): SmolLM (GGUF, with declared modality,
license and provenance), Piper (ORT weights + JSON config) and a GGUF of the
unsupported `gpt2` architecture. The compatibility block is the engine's
assessment, asked on demand.
