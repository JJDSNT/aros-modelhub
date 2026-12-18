# Passarela and FinOps — bidirectional research checkpoint

Date: 2026-12-18. Status: research hypothesis, not an accepted ADR, ABI,
implementation gate or change to Express delivery priorities. Companion:
[Inference routing research](https://github.com/JJDSNT/aros-inference/blob/main/docs/inference-routing-research.md).

## 1. Finding

The model catalog is a natural starting point for financial visibility, but
the catalog is not itself a billing authority. Passarela can identify what
a model is, its provenance, license, immutable revision and artifact
locations, and potentially the commercial offerings under which it can be
executed. FinOps can use that identity to interpret costs, and return
observations and recommendations about acquisition, retention and deployment.
This is useful even when a model is acquired without using Inference.

A provider offering is not a model or a local artifact. A downloaded
weight file may have no acquisition fee and still incur compute, storage,
energy and maintenance costs. A remote model may have no downloadable
artifact at all. Model availability, readiness, authorization and price
are different dimensions.

## 2. Functional boundaries (candidate)

| Responsibility | Candidate owner |
| --- | --- |
| Model identity, provenance, license, package, placement, integrity, leases and artifact lifecycle | Passarela |
| Model-to-provider offering references and pricing metadata/snapshot references with provenance | Passarela catalog, sourced from provider or authorized pricing adapter |
| Actual service capability, live state, compatibility, admission, dispatch, execution and observed workload meters | Inference and provider adapters |
| Budget policy, reservation/accounting authority, allocation, reconciliation and historical economic analysis | FinOps capability; physical owner and persistence not decided |
| Actual invoice, negotiated tariff or infrastructure charge | Supplier/billing authority, not Passarela |
| User approval, acquisition and deletion of owned artifacts | Passarela lifecycle operation under existing safeguards; financial recommendations do not authorize changes |

Inference retains final runtime admission/dispatch authority; a shared budget
authority, if selected, must provide atomic reservation/settlement rather
than letting a catalog price check act as authorization. Passarela can
consult the same authority independently for a paid acquisition or storage
commitment. A FinOps function need not imply a separate library, daemon or
database. Do not introduce a cyclic library dependency or require FinOps for
direct local execution. Catalog-backed managed features may justify a direct
optional dependency on Passarela; review ADR 0002 and the cross-repository
contract before implementing.

## 3. Economic identities and candidate records (semantic, not ABI)

- ModelIdentity: stable identity plus publisher/revision/digest where known;
  variants (quantization, fine-tunes) are explicit. A mutable alias is not
  sufficient for historical attribution.
- ArtifactPlacement: location, ownership, availability, size, integrity and
  leases. One model may have several placements; do not double count shared
  physical bytes or infer deletion authority from financial advice.
- ExecutionOffering: provider-scoped model ID, endpoint reference, supplier,
  reseller when applicable, deployment/region and scoped billing profile
  reference, supported tasks/capabilities and freshness. Many offers per
  model; no equivalence guarantee from name alone. No secrets in packages.
- PriceReference: offering, source and evidence, account/contract scope,
  currency, SKU or meter, unit, tier, effective interval and observation
  time. Distinguish public/list, contracted, effective/billed and estimated
  rates; cache or reference rather than duplicate authoritative tariffs.
  Missing or expired rates are unknown, not zero. Pricing profiles are
  not ordinary portable per-root MODELS: artifact metadata; access scope,
  storage and synchronization remain open.
- UsageEvent: workload/application/agent/project attribution as available,
  stable request and attempt IDs, model revision and offering identity,
  execution time, meter quantity/unit, pricing snapshot reference and
  outcome; record chargeable partial, cancelled and retried work separately.
  Local meters may include compute time, memory residency and measured
  energy when available; do not manufacture unavailable measurements.
- CostRecord: estimated, provider-reported, reconciled or uncertain;
  distinguish billed and allocated/shadow local resource cost. Use
  precision, currency, adjustment and idempotency rules appropriate for
  accounting. Do not silently merge currencies or count intermediated
  provider charges twice.
- FinancialPolicy: budget, scope, period, reservation/settlement,
  authorization constraints and explicit behavior on unavailable pricing.
  Not a catalog property; storage and authority are unresolved.

A price identity alone is not a universally valid join: scope by supplier,
SKU/price ID, account/contract, price type, currency and effective period
as supported. Avoid storing billing credentials or user financial history
inside shared model artifacts. Removing or moving a model cannot erase
historical charges, reservations or attribution.

## 4. Passarela -> FinOps and FinOps -> Passarela

Forward: discovered models and offerings, locations, artifact sizes and
license/provenance establish asset inventory; pricing references and
availability make estimates and workload placement comparable. The concrete
charge comes from meters and rate/billing evidence, not the artifact catalog.

Backward: cost per comparable successful task, utilization, quality/SLO
evidence, storage usage and demand can inform recommendations to download
or keep a model local, evaluate another provider, stage an explicitly
compatible variant, retire an unused owned copy, or avoid a recurring
deployment. Distinguish download, storage, loading into RAM/VRAM and remote
provisioning. Recommendations are not commands. Respect offline roots,
shared blobs, artifact ownership, leases and existing confirmation rules.
FinOps has no independent permission to delete, purchase, download or send
data. A paid acquisition and a paid inference request are distinct events.

Illustrative sensitivity check (synthetic, USD): assuming comparable
quality, service objectives and privacy, an incremental local preparation
cost of 3, local marginal cost of 0.002 and remote marginal cost of 0.012
per successful comparable request imply a crossover at 300 requests.
At 100 requests: local 3.20 vs remote 1.20; at 500: local 4.00 vs remote
6.00. This is arithmetic only, not an AROS or provider benchmark. Real
estimates need amortization, storage, idle cost, energy, concurrency,
network/egress, cold start, retries, opportunity cost and uncertainty
where relevant. Never interpret free acquisition as zero total cost.

## 5. Prior art and applicability

- [Hugging Face Inference Providers](https://huggingface.co/docs/inference-providers/index)
  and [Hub API](https://huggingface.co/docs/hub/api): model discovery can
  coexist with independently scoped provider offers and billing.
- [LiteLLM model cost map](https://github.com/BerriAI/litellm/blob/main/model_prices_and_context_window.json):
  an example of independently changing model/provider tariff metadata and
  multiple meter units; not a billing or model identity authority.
- [FOCUS specification](https://focus.finops.org/focus-specification/):
  price and usage/cost concepts, account scope, effective versus billed cost
  and consistent normalization. Use as conceptual guidance; a full FOCUS
  implementation is neither needed now nor implied. Evaluate applicable
  version and maturity of AI/model and price-catalog extensions before use.
- [FinOps Framework](https://www.finops.org/framework/) and its workload
  placement, usage/rate optimization and allocation capabilities: economic
  feedback is not limited to per-call routing. It can influence lifecycle
  and placement decisions under technical and governance constraints.
- [OpenRouter pricing FAQ](https://openrouter.ai/docs/faq): intermediary
  and bring-your-own-key billing arrangements motivate explicit billed
  supplier/account identity instead of attributing every upstream charge twice.

Sources reviewed 2026-12-18; pin versions, scope and terms before integration.

## 6. Next experiments and roadmap placement

1. Design small reference fixtures: same immutable model in two local
   roots and offered by two suppliers; remote-only model; aliased revision;
   missing/stale price; same endpoint with two billing scopes; paid versus
   free acquisition. Check that catalog references remain useful without a
   mandatory financial subsystem.
2. Prototype price/usage joins and test distinct attempts, cancellation,
   stale price, shared charges, accounting adjustments, and historical
   lookup after model relocation/unregistration; use synthetic data only.
3. Evaluate atomic budget reservation for concurrent acquisition and
   inference, failure recovery and disabled/absent FinOps behavior;
   explicitly distinguish authorization from advice.
4. Compare demand-based local/remote recommendations against quality,
   SLO, privacy and measured resource use; test leases/offline roots and
   deletion safeguards. No automatic provider call or infrastructure spend.
5. Consider exposing economic annotations and usage/cost summaries in the
   existing Passarela UI when evidence and authority are defined. Current
   demonstration statistics are not an implemented financial dashboard.

Map catalog/provenance and offer metadata to MM9; acquisition/installation
to MM4–MM6 as applicable, compatibility to MM7, lifecycle to MM8, UI to
MM11, integrated consumer handoff to MM12, and Inference routing experiments
to the existing R1/R3/R4/R5/R7 tracks. These are research anchors, not
new completion criteria or Express gates. Native AROS tests remain pending;
this checkpoint is documentary and no change to storage/schema/ABI or
accepted dependency direction is made.

Open: authority/persistence and scope of shared financial policy, reliable
provider tariff sources and normalized units, history aggregation and
privacy, local cost calibration, estimate uncertainty, budget recovery,
catalog lookup strategy and optional dependency lifecycle.


## 7. Research deepening: cost outcomes and lifecycle feedback (2026-12-18)

See [five-track FinOps research](https://github.com/JJDSNT/aros-inference/blob/main/docs/inference-routing-research.md#14-finops-control-and-outcome-economics--research-deepening-2026-12-18).
It adds outcome-based economic comparisons, forecast and retention
recommendations, budget reserve/settle/reconcile semantics, marginal versus
fully allocated hybrid inference cost, and cross-agent/workflow accounting
identities. A sequential synthetic ten-assertion budget fixture illustrates
late billing exposure and overrun visibility; it does not prove concurrency
or native recovery. A dedicated aros-finops research repository is preferred
but not created; deployment/library/persistence decisions remain open.
Acquisition can consume the same financial authority independently of
Inference; no financial advice authorizes purchases, physical deletion,
or provisioning. No new gates, implementation or contract freeze.
