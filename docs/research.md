# Research and references

- [Hugging Face Hub](https://huggingface.co/docs/hub/) and [cache design](https://huggingface.co/docs/huggingface_hub/guides/manage-cache): repository revisions, snapshots, shared blobs, gated access. Audit redirects, LFS/Xet delivery, authentication, pagination and resume behavior.
- [OCI Distribution](https://github.com/opencontainers/distribution-spec): manifests, blobs, digest verification, registry authentication and optional range support. Implement a bounded read-only client first; no container runtime required.
- [ModelPack](https://modelpack.org/): vendor-neutral OCI packaging of models and dependencies. Pin a specification version and test media types and package fixtures against reference tools.
- [ORAS](https://oras.land/), [KitOps](https://kitops.org/): reference artifact clients and packaging workflows.
- [Ollama](https://github.com/ollama/ollama): registry and model configuration conventions; audit compatibility separately from generic OCI.
- [Kubeflow Model Registry](https://github.com/kubeflow/model-registry): catalog and lifecycle reference, not a required runtime.

## AROS evidence
Source tree [46131605b7f7486c4e1c0d9811fd2b01402404b6](https://github.com/aros-development-team/AROS/tree/46131605b7f7486c4e1c0d9811fd2b01402404b6) contains workbench/libs/mbedtls, workbench/c/Sha256Sum.c, rom/dos64/{read64,write64,seek64,setfilesize64}.c and compiler/crt/posixc/lseek64.c. Presence is not runtime qualification. Audit filesystem capabilities, SDK exports, TLS trust store, entropy and HTTP client options. libcurl, SQLite, libarchive and JSON libraries remain candidates, not mandatory dependencies. Evaluate Sapience HTTP infrastructure and dnssd.library without making them mandatory.

Qualify hosted x86_64 and m68k with bounded memory, endian-neutral metadata and offline operation; test large files only on capable volumes. Pin source versions and licenses before importing code. Model weights and software licenses are separate.
