#ifndef LIBRARIES_INFERENCE_H
#define LIBRARIES_INFERENCE_H

#include <exec/types.h>
#include <utility/tagitem.h>

#define INF_EXPERIMENTAL_VERSION 1
#define INF_E2_VERSION 2
#define INF_E3_VERSION 3
#define INF_E4_VERSION 4
#define INF_BACKEND_LLAMA_CPU 3
#define INF_NAMED_TENSOR_VERSION 5
#define INF_BACKEND_ORT_CPU 4
#define INF_FORMAT_ORT 5
#define INF_CAP_NAMED_TENSORS 32
#define INF_ELEMENT_INT64 3
#define INF_LAYOUT_CONTIGUOUS 4
#define INF_NAMED_BINDINGS_MAX 8
#define INF_FORMAT_GGUF_V3 3
#define INF_CAP_GENERATE 16
#define INF_PARTIAL_UTF8_BYTES 1
#define INF_GENERATION_REQUEST_MAX_TOKENS 128
#define INF_GENERATION_OPTIONS_VERSION 6
#define INF_GENERATION_PARSE_SPECIAL 1

/* Model query (ADR 0002 feasibility query), library version 7. It reads the
 * artifact's header and never loads a model. The report keeps the four
 * categories of ADR 0002 apart: descriptive metadata (the artifact only),
 * the resource estimate (artifact, backend, build profile, configuration),
 * and the admission condition, an advisory verdict against the resources
 * free when the query ran. Admission at load time still decides. */
#define INF_MODEL_QUERY_VERSION 7

#define INF_SUPPORT_UNKNOWN 0     /* the backend cannot tell without loading */
#define INF_SUPPORT_YES 1
#define INF_SUPPORT_NO 2          /* reason holds the status a load would return */

#define INF_REPORT_METADATA 1     /* architecture .. kv_heads are valid */
#define INF_REPORT_ESTIMATE 2     /* resource .. session_bytes are valid */
#define INF_REPORT_CONDITION 4    /* available_bytes .. verdict are valid */
#define INF_REPORT_PROFILE_AVX2 8 /* the backend was built with AVX2 kernels */

#define INF_RESOURCE_SYSTEM_MEMORY 1

#define INF_VERDICT_UNKNOWN 0
#define INF_VERDICT_ADMIT 1        /* the estimate fits the memory free now */
#define INF_VERDICT_INSUFFICIENT 2 /* it does not: a load now would fail admission */
#define INF_VERDICT_BUSY 3         /* the backend holds its maximum of models */

#define INF_MODEL_ARCHITECTURE_BYTES 32

/* Set size to sizeof(struct InfModelReport). Later versions only append. */
struct InfModelReport {
    ULONG size;
    ULONG backend, format;
    ULONG support;
    LONG reason;
    ULONG flags;
    /* Descriptive metadata. */
    char architecture[INF_MODEL_ARCHITECTURE_BYTES];
    UQUAD tensor_bytes, largest_tensor_bytes, vocabulary;
    ULONG layers, embedding, heads, kv_heads;
    /* Resource estimate: model load, its largest contiguous block, and one
     * session at context_length positions (0 when the load includes it). */
    ULONG resource, context_length;
    UQUAD model_bytes, model_contiguous_bytes, session_bytes;
    /* Admission condition when the query ran. */
    UQUAD available_bytes, largest_free_bytes, reserve_bytes;
    ULONG verdict;
};

struct InfGeneration {
    ULONG size;
    CONST_APTR prompt;
    ULONG prompt_bytes;
    ULONG max_tokens;
};

/* Pass &base to InfSubmitGenerationA with base.size set to sizeof this object. */
struct InfGenerationOptions {
    struct InfGeneration base;
    ULONG flags;
};

struct InfPartial {
    ULONG type;
    ULONG sequence;
    ULONG bytes;
    ULONG element_id;
};
#define INF_BACKEND_AUTO 0xffffffffUL
#define INF_BACKEND_SNN_CPU 2
#define INF_FORMAT_LIF_BINARY64 2
#define INF_ELEMENT_FP64 2
#define INF_LAYOUT_VECTOR 3
#define INF_CAP_EVALUATE 1
#define INF_CAP_ADVANCE 2
#define INF_CAP_REWARD 4
#define INF_CAP_LEARNING 8
#define INF_TAG_REQUIRED_CAPS (TAG_USER + 0x1910)
#define INF_REQUEST_REWARD 1
#define INF_CONTROL_RESET 1
#define INF_CONTROL_RESET_KEEP_LEARNING 2
#define INF_CONTROL_SAVE_LEARNING 3
#define INF_CONTROL_LOAD_LEARNING 4
#define INF_BACKEND_NCNN_CPU 1
#define INF_FORMAT_MNIST12_FP32 1
#define INF_FORMAT_NCNN_FIXED_FP32 4
#define INF_ELEMENT_FP32 1
#define INF_LAYOUT_NCHW 1
#define INF_LAYOUT_NC 2
#define INF_INPUT 0
#define INF_OUTPUT 1

#define INF_OK 0
#define INF_INVALID 1
#define INF_UNSUPPORTED 2
#define INF_MALFORMED 3
#define INF_NO_MEMORY 4
#define INF_BUSY 5
#define INF_EXECUTION_FAILED 6
#define INF_CANCELED 7
#define INF_EMPTY 8

#define INF_ASYNC_EVALUATE 1
#define INF_ASYNC_ADVANCE 2
#define INF_ASYNC_QUEUED 1
#define INF_ASYNC_RUNNING 2
#define INF_ASYNC_TERMINAL 3
#define INF_ASYNC_CANCEL_REQUESTED 1
#define INF_ASYNC_EFFECTS_COMMITTED 2
#define INF_ASYNC_EFFECTS_STARTED 4

struct InfRequestID {
    UQUAD generation;
    ULONG slot;
};

struct InfAsyncStatus {
    struct InfRequestID id;
    ULONG phase, flags;
    LONG status;
    ULONG result_bytes;
};

struct InfModel;
struct InfSession;
struct InfContext;

struct InfTensorInfo {
    ULONG element;
    ULONG layout;
    ULONG rank;
    ULONG dimensions[4];
    ULONG bytes;
    ULONG alignment;
};

struct InfTensor {
    struct InfTensorInfo info;
    APTR data;
    ULONG capacity;
};

/* Synchronous named bindings. Output info is committed only on success. */
struct InfNamedTensor {
    CONST_STRPTR name;
    struct InfTensor tensor;
};

struct InfTensorRequest {
    ULONG size, input_count, output_count;
    const struct InfNamedTensor *inputs;
    struct InfNamedTensor *outputs;
};

struct InfBackendInfo {
    ULONG backend, format, capabilities, max_ticks, tick_microseconds;
};

struct InfRequest {
    ULONG size, ticks, flags;
    const struct InfTensor *input;
    const struct InfTensor *output;
    double reward, learning_rate;
};

struct InfSessionControl {
    ULONG size, operation;
    UQUAD seed;
    APTR bytes;
    ULONG capacity, used;
};

#endif
