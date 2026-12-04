# simdjson dependency

Unmodified upstream single-header sources from simdjson **4.6.4**:
<https://github.com/simdjson/simdjson/tree/v4.6.4/singleheader>.
`LICENSE` and `LICENSE-MIT` retain the upstream license texts from the same tag.

Windows and Linux compile this same pinned source into a static library. No
system simdjson version or separately installed runtime DLL is required.
Native cached-body reading uses it to construct the existing JSON data model;
the native schema and geometry validation remain unchanged. The adapter retains
the existing parser for signed integer zero, nondefault floating-point rounding
and inputs outside the accelerated parser's accepted range.

Upstream SHA-256 digests:

| File | SHA-256 |
| --- | --- |
| `simdjson.h` | `fec0cb4559e25456789efb153b7e5eaa27b50ce2bc2c9d3b531ea2000928380a` |
| `simdjson.cpp` | `826660ed60cf467641ab2f93a0e1a2dacf603c444f76d835358c814bc2caba3a` |
| `LICENSE` | `5fa8894e890bd77958f93b165433e0fb0dffa5bc982bfb147e4748e95bad24e5` |

Both release packagers include both license texts in the runtime notices. See
`doc/performance/20261204-cache-json-decoding.md` at the repository root for the
measured scope and verification record.
