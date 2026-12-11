# AROS ModelHub

Native AI model management infrastructure for AROS and the [AROS Sapience](https://github.com/JJDSNT/aros-sapience) suite.

ModelHub aims to discover, acquire, verify, store, version and administer AI models across modalities, inference engines and local or remote environments. It is not an inference engine. Applications may continue to load models directly through [inference.library](https://github.com/JJDSNT/aros-inference) without ModelHub.

## Planned deliverables

- Native C `modelhub.library`, with an engine-independent catalog and artifact lifecycle.
- Shell CLI and Zune/MUI ModelHub application.
- Local imports, Hugging Face, OCI/ModelPack and Ollama registry adapters; remote service catalogs.
- Bounded transfers, content-addressed storage, integrity and provenance, versioning and compatibility queries.

All modalities are in scope, including language, speech, vision, image/video generation and SNN. Remote model availability does not imply local installation or verified execution compatibility.

## Documentation

- [Architecture](docs/architecture.md)
- [Research](docs/research.md)
- [Roadmap](docs/roadmap.md)
- [Security](docs/security.md)

Status: planning only; no implementation or qualified backend support yet. Proposed project license: MIT, pending owner confirmation.
