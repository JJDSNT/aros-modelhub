"""Generate a well-formed GGUF v3 file for a given architecture.

The file has the metadata the llama.cpp backend reads (architecture,
tokens, block count, embedding length, head count) and one 4-element F32
tensor, with no trained weights. It exercises the family check of the
model query without depending on a real model of another family.
"""
import struct
import sys
from pathlib import Path


def string(value):
    data = value.encode()
    return struct.pack("<Q", len(data)) + data


def main():
    architecture, output = sys.argv[1], Path(sys.argv[2])
    entries = [
        string("general.architecture") + struct.pack("<I", 8) + string(architecture),
        string("tokenizer.ggml.tokens") + struct.pack("<IIQ", 9, 8, 2) + string("a") + string("b"),
        string(f"{architecture}.block_count") + struct.pack("<II", 4, 1),
        string(f"{architecture}.embedding_length") + struct.pack("<II", 4, 4),
        string(f"{architecture}.attention.head_count") + struct.pack("<II", 4, 1),
    ]
    header = struct.pack("<4sIQQ", b"GGUF", 3, 1, len(entries)) + b"".join(entries)
    # Tensor "w": one dimension of 4, type F32 (0), data offset 0.
    header += string("w") + struct.pack("<IQIQ", 1, 4, 0, 0)
    header += bytes(-len(header) % 32)
    output.write_bytes(header + struct.pack("<4f", 0, 0, 0, 0))


if __name__ == "__main__":
    main()
