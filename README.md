# AROS Passarela

Formerly AROS ModelHub; renamed on 2026-12-13 ([ISSUE-0001](AI_context/issues/ISSUE-0001.md#identity-2026-12-13)).

Native AI model management infrastructure for AROS and the [AROS Sapience](https://github.com/JJDSNT/aros-sapience) suite.

Passarela aims to discover, acquire, verify, store, version and administer AI models across modalities, inference engines and local or remote environments. It is not an inference engine. Applications may continue to load models directly through [inference.library](https://github.com/JJDSNT/aros-inference) without Passarela.

## Planned deliverables

- Native C `passarela.library`, with an engine-independent catalog and artifact lifecycle.
- Shell CLI and Zune/MUI Passarela application.
- Local imports, Hugging Face, OCI/ModelPack and Ollama registry adapters; remote service catalogs.
- Bounded transfers, content-addressed storage, integrity and provenance, versioning and compatibility queries.

All modalities are in scope, including language, speech, vision, image/video generation and SNN. Remote model availability does not imply local installation or verified execution compatibility.

## Build and test

Hosted x86_64, with the qualified pair in `~/aros-sdk` (`AROS_SDK` selects another):

    make hosted-x86_64          # Libs/passarela.library, C/Passarela, SDK headers
    make check-host             # portable core, with sanitizers (needs OpenSSL headers)
    make check-hosted-x86_64    # native checks in a private overlay of the reference guest
    make check-hosted-x86_64-e2 # E2 with inference.library (INFERENCE_ROOT: aros-inference, dialogue profile built)

Outputs go to `.passarela-build/`. The `Passarela` command registers and inspects packages, for example `Passarela REGISTER piper Work:voice.onnx Work:voice.onnx.json ROLES=weights,config`. The current Express implementation uses `PASSARELA:`; the accepted next architecture replaces it with `MODELS:` (including multiassigns), OCI Image Layout, ModelPack and SQLite. No legacy fallback is required. `Passarela ASSESS <alias>` asks inference.library (version 7 or later, when present) about each file; applications load a package through inference.library with `pas_inf_load` from `<passarela/inference.h>` (`-lpasinference`).

### Conventional SQLite catalog

Build with `make hosted-x86_64-conventional`. The profile stages under
`.passarela-build/conventional/library/stage`. Use `CONVENTIONAL` with the
Shell command or the Zune viewer. Reads without `ROOT=` cover the physical
roots in `MODELS:`; writes and placement selection require an explicit root.

```text
Passarela REGISTER piper Work:voice.onnx Work:voice.json ROLES=weights,config ROOT=Work:Models CONVENTIONAL
Passarela LIST CONVENTIONAL
Passarela PLACEMENTS piper ROOT=Work:Models CONVENTIONAL
Passarela REFRESH piper ROOT=Work:Models CONVENTIONAL
Passarela VERIFY piper ROOT=Work:Models CONVENTIONAL
Passarela DISCOVER CONVENTIONAL
```

`PLACEMENT=<id>` selects a complete location for inspection or verification.
`FORGETMISSING` removes the metadata of a selected placement with a confirmed
missing component and preserves offline placements. `UNREGISTER` removes
catalog metadata only. `DELETE` requires a package and placement, and
`DELETEFILE` takes the exact path of one discovered file. Both require
confirmation. After a partially failed physical deletion, run `REFRESH` to
inspect the remaining files before correcting the catalog.

SQLite writes require a volume with the qualified synchronization barrier.
The hosted tests use AFS on a scratch image backed by `hostdisk.device`.
Hosted `SYS:` uses a different handler and rejects the required barrier.

### Zune viewer

Open `Tools/Passarela CONVENTIONAL` to browse conventional models. Use
`ROOT=Work:Models` for catalog changes. The viewer can refresh file status,
verify checksums, select a location, forget confirmed missing locations,
unregister models, and delete files after confirmation. The Discovered files
tab can register a single-file model or delete a discovered file. Use the
Shell interface to register a package with multiple components.

Execution statistics shows unavailable values by default. Use **Toggle
simulated example** or launch with `STATS DEMO` to show labeled sample values.
[Catalog screenshot](AI_context/evidence/express-ii/gui/catalog.png) ·
[Statistics preview](AI_context/evidence/express-ii/gui/statistics-demo.png)

## Documentation

- [Architecture](docs/architecture.md)
- [Inference–Passarela integration contract](docs/inference-passarela-contract.md)
- [Research](docs/research.md)
- [Accepted local model store architecture](docs/adr/0001-local-model-stores.md)
- [Storage and packaging ecosystem research](docs/research/model-storage-and-packaging-ecosystem.md)
- [Roadmap](docs/roadmap.md)
- [Security](docs/security.md)

E1 and E2 are qualified on hosted x86_64 within the documented scope. The E3
Zune viewer opens and browses conventional models independently. Its engine-backed
compatibility exercise remains pending. E4–E6 conventional administration is
qualified on hosted AFS. The final E7 integration qualification remains open.
[Qualification record](AI_context/followup.md) · [MIT license](LICENSE)

`Passarela ROOTS` lists the physical roots in the `MODELS:` multiassign. Conventional model directories and isolated managed OCI stores coexist under MODELS:. Passarela can catalog conventional files in place; importing into managed storage is optional. See the accepted local-store ADR.

Express II is planned as two cumulative local-first checkpoints (E7 conventional, E13 hybrid); foundations anticipate remote references without mandatory remote implementation. See [ISSUE-0002](AI_context/issues/ISSUE-0002.md).
