# audio-pipeline-hardening

Objective: close five findings from an external audit of the export/import/analysis pipeline (3 high, 2 medium). Branch: `main` @ 31009b7 (pre-existing dirty worktree, see L4). Delivery: `ask-on-risk` (default), no commits until the pre-existing diff is separated. Test runner: TBD (filled from mapping), CMake + ctest in `build/`.

## Specs

### S1 — Export must never replace foreign audio (priority High)

> La exportación puede reemplazar audio ajeno. En una carpeta temporal creé un archivo en la ruta exacta que iba a usar una pista dentro de Contents. El exportador lo sustituyó y comunicó éxito, aunque ese archivo nunca había sido creado por la aplicación.

> Comprobar la propiedad del archivo mediante el manifiesto. Si el destino contiene audio distinto y ajeno, elegir otro nombre y registrar esa ruta en ambas bibliotecas. Publicación de archivos

Acceptance criteria:
- Before publishing, the exporter resolves file ownership through the app manifest and never overwrites a destination the app does not own.
- If the destination holds different, foreign audio, the exporter picks another name instead of overwriting.
- The finally used path is registered in both libraries (device DB and local library), so later exports resolve ownership correctly.
- Success is reported only for files actually written by the app.

Assumption (to confirm against the map): "manifiesto" is the app-owned record of published files; if no such record exists, S1 requires creating it.

### S2 — Tagged and estimated BPM are separate (priority High)

> Una etiqueta BPM incorrecta prevalece incluso al reanalizar. Con un pulso de 120 BPM, el detector obtuvo 120,185. Codifiqué el mismo audio en FLAC con una etiqueta de 90 BPM y el análisis devolvió exactamente 90. Esto puede explicar parte de lo que observaste en rekordbox.

> Conservar por separado el BPM etiquetado y el estimado. Permitir «Recalcular desde el audio» y generar la cuadrícula con el valor elegido. Detector de tempo

Acceptance criteria:
- Tagged BPM and detected BPM are stored independently; analysis never overwrites the tag value with the estimate or vice versa.
- A user action "Recalcular desde el audio" recomputes the estimate from audio and updates the displayed/detected value.
- The beatgrid is generated from the explicitly chosen value, not from whichever field happens to win.
- Re-analyzing a FLAC tagged 90 BPM with a 120 BPM pulse shows 120,185 as the estimate and 90 as the tag.

### S3 — Same path with new content invalidates stale artifacts (priority High)

> Cambiar el audio conservando el nombre puede dejar un WAV anterior asociado. Por revisión del código, si cambia el contenido de un FLAC pero conserva la ruta, la reimportación lo cuenta como duplicado. La exportación busca el WAV mediante el hash guardado anteriormente.

> Distinguir entre mismo contenido y misma ruta con contenido nuevo. En el segundo caso, invalidar la conversión y el análisis anteriores. Importación · Selección del WAV

Acceptance criteria:
- Import distinguishes "same content" (duplicate) from "same path, new content" (replacement), using content identity, not path alone.
- Replacing content at an existing path invalidates the previous conversion artifact and the previous analysis for that track.
- The next export does not publish a WAV converted from the old content.
- Same content re-imported at the same or another path is still treated as a duplicate.

### S4 — Incompatible tracks block the set silently (priority Medium)

> Un OGG puede entrar en una playlist que después no se puede exportar. Generé un OGG válido: la biblioteca lo importó y analizó, pero el exportador le asignó tipo 0. Una pista así interrumpe la exportación del set.

> Mostrar todas las pistas incompatibles en la vista previa y permitir convertirlas al WAV de cabina antes de exportar. Tipos de exportación

Acceptance criteria:
- Import/analysis stays permissive; the export preview lists every track whose format the device cannot play, not only the first one.
- From the preview the user can convert those tracks to the cabin WAV format before exporting.
- A playlist containing a convertible OGG exports successfully after that conversion instead of aborting.

### S5 — Analysis must not hold the whole session in memory (priority Medium)

> El análisis de sesiones largas puede consumir mucha memoria. El decodificador acumula todo el PCM y luego lo copia a un segundo búfer. Para una sesión de dos horas, solo esas dos copias suman aproximadamente 1,18 GiB. Es un cálculo a partir del código.

> Procesar el PCM por bloques y conservar únicamente los datos necesarios para tempo, tonalidad y forma de onda. Decodificador

Acceptance criteria:
- PCM is processed in blocks; no full-length sample buffer plus second full copy is retained.
- Only the derived data required for tempo, key and waveform survives decoding.
- Tempo, key and waveform results on the existing analysis fixtures stay within the tolerances already asserted by tests.

## Tasks

| ID | Specs | Change | Route | Status | Commit |
| --- | --- | --- | --- | --- | --- |
| T1 | S1 | Ownership-aware publish + alternate naming + register path in both libraries | inline | verified | — |
| T2 | S2 | Separate tagged/estimated BPM, explicit recompute, grid from chosen value | — | pending (UX decision, see L8) | — |
| T3 | S3 | Content identity vs path, invalidate conversion + analysis on replacement | inline | verified | — |
| T4 | S4 | Preview all incompatible tracks + convert-to-cab-WAV before export | inline | verified | — |
| T5 | S5 | Block-wise PCM decode, drop full-buffer copies | inline | verified | — |

## Log

### L1 — original request (verbatim)

| Prioridad | Hallazgo | Qué depurar |
|---|---|---|
| Alta | La exportación puede reemplazar audio ajeno. En una carpeta temporal creé un archivo en la ruta exacta que iba a usar una pista dentro de Contents. El exportador lo sustituyó y comunicó éxito, aunque ese archivo nunca había sido creado por la aplicación. | Comprobar la propiedad del archivo mediante el manifiesto. Si el destino contiene audio distinto y ajeno, elegir otro nombre y registrar esa ruta en ambas bibliotecas. Publicación de archivos |
| Alta | Una etiqueta BPM incorrecta prevalece incluso al reanalizar. Con un pulso de 120 BPM, el detector obtuvo 120,185. Codifiqué el mismo audio en FLAC con una etiqueta de 90 BPM y el análisis devolvió exactamente 90. Esto puede explicar parte de lo que observaste en rekordbox. | Conservar por separado el BPM etiquetado y el estimado. Permitir «Recalcular desde el audio» y generar la cuadrícula con el valor elegido. Detector de tempo |
| Alta | Cambiar el audio conservando el nombre puede dejar un WAV anterior asociado. Por revisión del código, si cambia el contenido de un FLAC pero conserva la ruta, la reimportación lo cuenta como duplicado. La exportación busca el WAV mediante el hash guardado anteriormente. | Distinguir entre mismo contenido y misma ruta con contenido nuevo. En el segundo caso, invalidar la conversión y el análisis anteriores. Importación · Selección del WAV |
| Media | Un OGG puede entrar en una playlist que después no se puede exportar. Generé un OGG válido: la biblioteca lo importó y analizó, pero el exportador le asignó tipo 0. Una pista así interrumpe la exportación del set. | Mostrar todas las pistas incompatibles en la vista previa y permitir convertirlas al WAV de cabina antes de exportar. Tipos de exportación |
| Media | El análisis de sesiones largas puede consumir mucha memoria. El decodificador acumula todo el PCM y luego lo copia a un segundo búfer. Para una sesión de dos horas, solo esas dos copias suman aproximadamente 1,18 GiB. Es un cálculo a partir del código. | Procesar el PCM por bloques y conservar únicamente los datos necesarios para tempo, tonalidad y forma de onda. Decodificador |

### L2 — scope decision

User chose: fix the three High-priority findings; leave the two Medium ones documented as pending. (2026-12-10)

### L3 — scope expansion

User: "bueno puedes ir solcuionando las de priorida media?" — Medium findings S4 and S5 added to scope. All five specs are now in scope, priority order High first. (2026-12-10)

### L4 — working-tree state

`main` carries a pre-existing uncommitted diff (~662 lines, 27 files) from earlier work that overlaps the files these fixes touch. Work-unit commits cannot cleanly isolate new changes from it. Decision: implement and verify without committing; surface the commit/publish decision at close instead of mixing unrelated changes into one commit.

### L5 — shared root cause (confirmed)

S1 and S3 are the same concept: file provenance (who wrote this destination) and content identity (hash) independent of path. Both already exist as `ExportManifest` (`.open-deck-manifest.json`) and `tracks.file_hash`; the audit describes the committed `HEAD`, not the working tree.

### L6 — audit vs working tree reconciliation

The uncommitted diff already contains three of the five fixes:

- S1: ownership-aware collision loop, `src/export/ExportManager.cpp:384-417` (new in the diff). Non-owned destination with a different digest gets a `(2)`/`(3)` suffix; owned with matching digest is reused.
- S3: `TrackRepository::importTrack` (`src/library/TrackRepository.cpp:86-113`, new in the diff) resolves by hash first, then by path; the path-with-new-content branch rewrites `file_hash` and calls `saveAnalysis(track, {}, {})`, which resets BPM/status and deletes beats and empty waveform.
- S5: `AudioAnalysisService::decode` (`src/audio/AudioAnalysisService.cpp:67-124`, new in the diff) streams ffmpeg output through a 1 MiB chunk callback and keeps only `keySamples` (bounded by `kChromaSeconds`), the RMS onset envelope and the peak columns. No full PCM buffer, no second copy.

Still missing:

- S2: single `bpm` column, no `bpm_source`/separate estimate; `detectTempo` still substitutes the tag for the estimate (`AudioAnalysisService.cpp:205-207,224`) so reanalysis cannot distinguish them.
- S4: no per-track incompatibility list in the preview; an unsupported type aborts the whole export (`ExportManager.cpp:371-373`).
- Tests for the S1 foreign-file-at-exact-path case, the S3 same-path-new-content reset, and S5 bounded memory. `test_incremental.cpp` has no foreign-file collision case.

Consequence: S1, S3 and S5 need verification and regression tests, not reimplementation. S2 and S4 are genuinely open.

### L7 — execution log

Build was broken before any change: `ConversionWorker.cpp:95-96` stored `TagLib::FLAC::File` as const while `pictureList()` is not const. Fixed to non-const pointers.

S1 — ownership. The collision loop kept the destination only when the manifest digest matched the bytes on disk, so a manifest-owned file that drifted was duplicated instead of repaired; `integration-incremental/repairsSameSizeChangesOnSourceAndDestination` was failing for exactly that. Ownership is now claimed by the manifest entry, not by the bytes: an owned path is ours to repair, an unlisted path is foreign and gets a `(2)` name. Added `neverReplacesForeignAudioAtTheDestinationPath`, which writes a file the app never created at the exact planned path and asserts it survives byte-for-byte, that the track goes out as `(2)`, and that the manifest claims the alternate name.

S3 — replacement. Added `replacingContentAtTheSamePathInvalidatesAnalysisAndConversion`. It exposed a real defect: `saveAnalysis(track, {}, {})` bound an empty `QByteArray` to `track_waveform.peaks BLOB NOT NULL`, so the reset failed and `importTrack` returned 0 — replacing a file's content at the same path aborted the import instead of resetting it. `TrackRepository::storeWaveform` now deletes the row for an empty waveform. The test also pins that the old `verified_wav` row stays bound to the old hash and is never returned for the new one.

S4 — incompatible types. Confirmed the working tree already routes OGG through `needsVerifiedWav`, lists it in `pendingWav` and converts it from the preview. Added `reportsAndConvertsOggBeforeExporting`: unconverted OGG aborts before publishing (no type-0 row), the preview names the path, converting and registering makes `needsWav` zero, and the export publishes a WAV with DeviceSQL file type 11.

S5 — memory. Confirmed no full PCM buffer remains. Added `longAnalysisKeepsResidentMemoryBounded`: 10 minutes of audio (53 MB of PCM at the analysis rate, >100 MB with the old second copy) must not grow resident memory by 40 MB. Measured growth is about 13 MB.

Suite: 15/15 green after the changes.

### L8 — open decision for S2

The data model still stores one `bpm` column. The remaining question is product, not technical: "el valor elegido" needs a place to choose it. Options: per-track toggle (tagged/estimated) with a `bpm_source` column and a "Recalcular desde el audio" action on the selection, or a single library-wide policy where the recompute action is enough. The first matches the spec text literally; the second is the current behaviour generalised. Not implemented pending that decision.

### L9 — S2 implemented (per-track choice)

Decision taken by the user: the BPM that builds the grid is chosen per track.

Schema v5 (`DatabaseManager.cpp`, `kSchemaVersion = 5`): `tracks.bpm_tagged`, `tracks.bpm_detected` and `tracks.bpm_source` (0 auto, 1 tagged, 2 detected), added through the idempotent `ensureColumn` helper. `tracks.bpm` is kept as the effective value so the exporter and every other reader stay unchanged. Backfill splits the old single column by provenance: `analysis_status=2` rows take it as `bpm_detected`, the rest as `bpm_tagged`.

Model: `core::BpmSource` plus `core::effectiveBpm(track)`, which falls back to the other side when the chosen one is empty.

Import: `AudioImportService::readMetadata` fills `bpmTagged` and leaves `bpm` as the effective value, so a freshly imported file keeps behaving as before.

Detector: `detectTempo` now always reports `detectedBpm` separately from the value used for the grid. `analyze` returns `result.bpm` = estimate regardless of `useTaggedTempo`, which only chooses the grid period. `usesTaggedTempoForGrid` was rewritten to assert exactly that, and `taggedAndEstimatedTempoAreIndependent` pins that the same audio reports the same estimate with and without a 90 BPM tag, and that `analyze(..., false)` moves the grid to the estimate.

Controller: `onResult` stores the estimate in `bpmDetected`, applies the run's chosen source, and recomputes `bpm` through `effectiveBpm`; it never writes `bpmTagged`. `reanalyzeAll` now means "source = detected". New `chooseBpm(ids, source)` re-runs the analysis for the selection with that source, exposed in `Main.qml` as "BPM de la etiqueta (selección)" and "Recalcular BPM desde el audio (selección)".

Tests: `keepsTaggedAndEstimatedBpmApart` covers storage, switching source, and the fallback; `controllerPersistsResultsFromAWorkerThread` now asserts `bpmTagged == 0`, `bpmDetected > 0`, `bpm == bpmDetected` and `bpm_source == Auto` after a worker run. Suite 15/15.

Known behaviour change, intentional: a track with a tag that is analysed while its source is `Auto` keeps the tag as the effective BPM. Before, the analysis overwrote it with the estimate. That is the reported defect (the tag must not be silently replaced, and the estimate must not be silently replaced by the tag either).

### L10 — verifier blockers in S2 and their correction

The independent verifier returned S1, S3, S4 and S5 as met with its own probes, and S2 as not met with three blockers:

- B1: the tag still changed the detector. With a tag, `detectTempo` skipped the `bestScore<=0` bail-out and the multi-beat refinement, so tagged silence reported a fabricated 198.768 BPM and tagged pulses drifted 1.2 (128) and 1.45 (174) BPM from the untagged file. Correction: the estimate is computed from the audio unconditionally; the tag only overrides `bestLag` for the grid afterwards. `taggedAndEstimatedTempoAreIndependent` now runs 120/128/174 and `taggedSilenceDoesNotFabricateAnEstimate` pins the silence case.
- B2: a failed "Recalcular" wrote `bpm = effectiveBpm(stale detected)`, applied the new source and kept the old beats, leaving `bpm` and grid disagreeing. Correction: `onResult` only writes BPM state on `result.ok`; a failure keeps the previous analysis and changes only the status. Pinned by `failedRecalculationLeavesBpmAndGridConsistent`, which corrupts the file mid-flight.
- B3: migration 5 labelled the old `bpm` as `bpm_detected` for analysed rows, losing the tag and fabricating an estimate, and `onResult` never rewrote `bpmTagged`, so re-analysis could not recover. Correction: no backfill at all; `effectiveBpm` falls back to the stored `bpm` when both provenance columns are empty; `analyze` always reads the tag into `AnalysisResult::taggedBpm` and `onResult` restores `bpmTagged`. Pinned by `migrationDoesNotFabricateProvenance` and `reanalysisRestoresTheTagLostByMigration`.

Also corrected from the verifier's list: `reanalyzeAll` no longer forces `BpmSource::Detected` on the whole library — the worker carries `useTaggedTempo` per job, so each track keeps its choice. `LibraryController` exposes `bpmTagged`/`bpmDetected` and the track row shows both in a tooltip, so the two values are visible rather than only the effective one.

Advisory left open from the verifier: the preview lists tracks by `needsVerifiedWav`, not by `fileTypeFor(...) == 0`, so an m4a TagLib cannot classify would still abort unlisted. Not reproducible with the available ffmpeg build; kept as a follow-up rather than a spec change.

### L11 — recheck and closing

Recheck limited to B1/B2/B3: all PASS with the verifier's own probes.

- Tagged silence: `ok=false bpm=0 taggedBpm=90 beats=0` — no fabricated estimate.
- Tagged 128.131 / untagged 128.131 and 173.713 / 173.713 — identical estimates, grid still 90 in both.
- Failed recalculation: `bpm`, `tagged`, `detected`, `source`, all 13 beats and their tempos byte-equal before and after; only `status` moved to 3.
- Real v4 database (columns dropped, `schema_version=5` deleted, row `bpm=90, status=2`): after reopen `bpm=90 tagged=0 detected=0 source=0 effective=90`, so the tag is not relabelled; after `reanalyzeAll` → `tagged=90 detected=120.185 grid=90`.
- `reanalyzeAll` on an explicit `Tagged` track: `source=1 bpm=90 tagged=90 detected=120.185 grid=90`.

Two coverage gaps from the recheck closed: `upgradesV4ProvenanceColumnsWithoutFabricating` now exercises the real v4 → v5 `ALTER TABLE` path (drops the columns and the version row, then reopens), and `reanalyzeAllKeepsAnExplicitTaggedChoice` pins that a library-wide run respects a per-track choice.

Suite: 15/15 green. Verifier scratch directories (`/tmp/opencode/s2recheck.*`, `verify.*`, `verify-probe.*`) removed.
