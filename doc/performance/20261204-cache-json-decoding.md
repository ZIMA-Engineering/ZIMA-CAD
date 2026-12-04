# Native cache JSON decoding investigation

## Scope and status

This experiment targets the JSON parse inside native cached-body decompression.
It leaves the native schema, shared-block expansion, typed geometry validation,
reference identities, persistence and command lifecycle unchanged. The ordinary
development executable and launcher have not been replaced by this experiment.

The private candidate uses the upstream simdjson 4.6.4 DOM parser followed by a
conversion into the existing nlohmann JSON representation. Both costs belong to
the measured operation. This is not a proposal to use display tessellation as
reference geometry or to omit BRep data.

Upstream source: <https://github.com/simdjson/simdjson/tree/v4.6.4/singleheader>.
After the measured comparison, the identical source and Apache-2.0 license were
added under `cpp/third_party/simdjson`. Both platforms use the same static target;
both packagers include both upstream license texts. Windows integration checks
have passed as recorded below.
There is no document-format change and the normal user executable is unchanged.

## Exact-value requirements

The conversion preserves signed and unsigned integer types, binary64 bits,
UTF-8 strings including embedded NUL, complete object keys and duplicate-key
last-value semantics. JSON integer `-0` needs the existing parser because the
alternative DOM does not distinguish it from positive integer zero. Parser
errors and unsupported numeric ranges are also resolved by the existing parser,
preserving accepted values and the established malformed-cache error path.

The negative-zero guard skips quoted text and handles escaped quotes. An earlier
guard searched text values as well, encountered `-0` inside a serialized BRep
archive and unnecessarily used the original parser. Its first complete pair was
39,677.5 / 41,405.0 ms (baseline/candidate), so the remaining trial was stopped.
That version is rejected; these numbers are not evidence of a speedup.

Independent comparison against the original parser passed for:

- 99,955 deterministic finite binary64 values and 100,000 generated decimal
  literals, with exact numeric types and bit patterns;
- signed zero, integer limits and overflow, subnormals, maximum finite values,
  Unicode, embedded NUL, duplicate keys and escaped-quote cases;
- 19 malformed or overflowing inputs, rejected by both paths;
- all 214 cached native Parts in the representative assembly fixture:
  460,924,189 decompressed JSON bytes compared recursively and exactly.
  Another 28 local fixture files contain no calculated cache and are explicitly
  excluded from this parser comparison;
- the existing shared-cache contract executable linked to the private reader,
  including array and Body input/output sharing, source edits, depth limits,
  malformed references and validation.

Non-nearest floating-point rounding was subsequently tested explicitly. The
unguarded accelerated parser differs from the original in upward/downward modes.
The integrated adapter checks the current mode and uses the original parser
unless it is `FE_TONEAREST`; it never changes the caller's rounding mode.

These are tested cases, not a proof over all possible JSON inputs. The native
document, GUI and whole-application verification gates still apply.

## Complete loading measurements

Two alternating series use the same frozen executables, first A/B/B/A/A/B and
then B/A/A/B/B/A. The second series was needed because the first had substantial
variation in unchanged phases; its median alone did not show a complete gain.
All twelve observations are retained in
`build/simdjson-cache-combined-comparison.json`.

| Complete/phase metric | Baseline median | Candidate median | Reduction |
| --- | ---: | ---: | ---: |
| Open to first model frame | 38,836.550 ms | 35,870.650 ms | 7.64% |
| Cached JSON parsing and conversion | 5,123.315 ms | 2,686.423 ms | 47.56% |
| Part cache expansion | 7,939.160 ms | 5,235.632 ms | 34.05% |
| Complete Part loading | 18,875.459 ms | 15,525.696 ms | 17.75% |
| Peak working set | 13,294,970,880 bytes | 13,298,497,536 bytes | -0.027% |
| Peak sampled private bytes | 13,861,384,192 bytes | 13,852,612,608 bytes | 0.063% |

All runs retain the same 861 by 742 viewport at DPR 1.5, 1,289,386 vertices,
1,228,282 triangles, 198,737 display edges, 207,094 reference edges, 131,111
points and 2,774 axes. These timings describe the tested machine and fixture;
they do not guarantee this improvement for every opening or Assembly.

Baseline executable SHA-256:
`C8466E43A3D16B4780AE56454A4C6440A9813110808DD0D895F15D2E956C44DE`.
Measured private candidate SHA-256:
`15FC06BD052CC29100BB633CA116FFA305DE8BE10FDD17A2827B42E94E5F1269`.
That candidate was frozen as `zima-cad-cpp-simdjson-cache-v2-measured.exe`.
The subsequent production integration additionally guards non-nearest rounding;
its final application checks and executable identity must be recorded separately.

## Private evidence

- `build/prepare-simdjson-cache-probe.py` and generated probe: isolated parse,
  bridge and exact-value comparison.
- `build/simdjson-cache-probe.log`: first three-Part diagnostic (unguarded bridge).
- `build/simdjson-cache-v2-guarded-probe.log`: guarded parser and numeric corpus.
- `build/simdjson-cache-all-native.log`: complete 214-Part cache comparison.
- `build/simdjson-cache-contract.log`: existing native cache contracts.
- `build/prepare-simdjson-cache-candidate.py`: isolated application with a cloned
  cache-reader translation unit; the ordinary production source is unchanged.
- `build/simdjson-cache-partial.json`: rejected text-search guard measurements.
- `build/verify-simdjson-cache-performance.py`: alternating fresh application
  processes using the accepted Body-sharing executable as baseline.

## Integrated verification and decision

Keep this optimization. The integrated executable is frozen as
`zima-cad-cpp-cache-json-accepted.exe`, SHA-256
`410CE8309527CD9C623EA8FCB7D0BA8222D4917E82D15B6839AE10291BCCA057`.
It uses the shared CMake static dependency and includes the non-nearest-rounding
guard. The ordinary development launcher and executable remain untouched.

- `build/cache-json-parser-native-checks.log`: all seven native suites passed
  in 56.25 seconds: cache storage, translations, native documents, reference
  transactions, component commands, Body links and Assembly profile commands.
  The new independent parser regression includes 100,000 generated decimal
  literals of up to 80 digits, finite binary64 round trips, 10,000 random byte
  strings, depth through 1,100 arrays, all four rounding modes and four parallel
  readers. Existing validation and source/history tests remain enabled.
- `build/cache-json-parser-gui-checks.log`: command-scene, history-cursor and
  refresh-scope GUI checks passed in owned test documents `tab-7b24af13`,
  `tab-0176d9c6` and `tab-98bf3231`.
- `build/cache-json-parser-final-navigation.out.log`: large-Assembly mouse
  navigation and 64 candidate identities passed with the existing identity
  digest `723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
  Five of seven golden frames are byte-identical; the other two differ by one
  channel level at 2 and 7 channels, within the unchanged existing tolerance.
  Orbit, pan and zoom perform zero geometry uploads; document state and kernel
  calculation count remain unchanged. The integrated first frame was
  35,779.1 ms at 845 by 742, DPR 1.5. This correctness run has a different
  viewport from the alternating measurements and is not another A/B pair.
- `build/cache-json-parser-package-checks.log`: 16 distribution tests completed,
  with 14 passing and the two Unix-only checks skipped on Windows. The source
  notice files are included by both platform packagers; an actual release
  archive has not yet been built for this change.

Linux execution remains unverified. Localization review: no user-visible strings
or translation keys are changed; the five-language catalog suite passed. No
native schema, factory asset conversion, shared placement solving, persistence
identity or explicit-regeneration policy is changed. The separate prepared
subassembly-result format remains an unadopted experiment.

## Subsequent private object-insertion probe

On 2026-12-04 a separate private converter used an end hint for inserting parsed
object keys into the JSON map. Three representative native payloads retained
exact typed values. A/B/B/A/A/B median parser times were 475.593/436.062 ms for
`part-8`, 108.949/102.909 ms for `part-2`, and 116.693/112.586 ms for `part-46`.
These are isolated parsing observations, not whole-Assembly results. The small
absolute savings do not yet justify another production parser change; the
accepted implementation above remains unchanged. Evidence is private in
`build/cache-object-hint-probe.log`. No application speedup is claimed for this
unadopted probe.
