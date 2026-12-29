# Keep version resources ordered and bound PDB writes to the CodeView record

**Status** · Merged as 4e4371b (#345). Prepared against 9233b84.

## Implementation

The translation stores `0x0409` followed by `0x04B0`, matching `040904B0`. Sorting numeric resource leaves by type, name and language before laying out directories keeps payload offsets in the same order as the emitted entries.

Bound the terminator search by the declared RSDS record size. Keep the GUID and path updates conditional, zero-fill only the original name slot and preserve the terminator, age and following bytes. If the requested name is too long, keep a complete UTF-8 prefix. Truncated or unterminated records fail before the file is written. Named resource support is unchanged.

## Reproduction

Run from the repository root with the dependencies in tests/requirements.txt.

    python -m pytest -q tests/tools/repro/test_add_version_resource.py tests/tools/repro/test_normalize_pe.py

The original 5 cases now run as ordinary regression tests. I used synthetic Windows binaries. I did not rewrite or distribute any game executable or release DLL.
