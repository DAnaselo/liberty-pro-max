# Liberty Pro Max optimization audit

> **Historical results.** Read the [follow-up on port `a4489ac` and runtime `2241b71`](optimization-follow-up.md) first. It verifies which earlier issues are fixed and ranks the remaining work.

19 December 2026 · Apple M5, 16 GB · macOS · Port and x86recomp

**First, fix the clean install and stale bundle. Then fix the ignored denoiser setting, frame ordering and post-hitch sleep.** These have specific failure cases. The best bounded memory project is a smaller dispatch table. For smoother play, prioritize shader misses and GPU work before more worker threads or a longer list of translated functions.

| Priority | Action | Evidence | Scope and effort |
|---|---|---|---|
| P0 | Align the installer pin and refresh bundled libraries (§1–2) | Pinned launcher compile failed. Test dylib UUIDs differed. | All Mac source builds, small to medium |
| P1 | Honor requested denoiser scale (§6) | A 58% request ran at 100% in the game. | RT users, small |
| P1 | Reset pacing after a long wait (§3) | Warm pacer requested another 10.167 ms after a 50 ms stall. | Default low-latency mode, small |
| P1 | Order frame interpolation correctly and separate GPU timing from CPU delay (§4–5) | Code path and Metal queue semantics. Visible validation needed. | Optional modes, medium |
| P1 | Log and prebuild the expensive pipelines first (§9–10) | 139.5 ms compilation next to a 143.4 ms hitch. | Player-visible stalls, medium |
| P2 | Compact dispatch and batch guest memory commits (§7–8) | Exhaustive mapping check and isolated microbenchmark. | All devices, medium |
| P2 | Measure jobs, native compilation, file costs and audio (§11–14) | Specific avoidable work. Gains depend on the route. | Profile before committing |
| P2 | Separate build cache keys and add a fast test path (§15–16) | Build and test timings, cache invalidation rules. | Builder and contributors, medium |

## What ran and what changed during review

I froze the initial clean checkouts at port `d5e5ab7` and runtime `49a232d` before testing. Both branches advanced during the audit. I checked the resulting port `7c357bd` and runtime `e4f103c` for source changes, rechecked the pin failure against them, and ran the newer Builder checks. Source links below target that later pair. The runtime is a separate Git repository under [vendor/x86recomp](../vendor/x86recomp). Links there require a populated checkout.

The later runtime includes parallel archive loading, changes to the denoiser, static acceleration structure compaction, SIMD work and a new frame-generation presentation interval. The newer port enables depth-clear optimizations. **The game measurements below predate those changes.** Retest on the chosen release pair before shipping. The historical [M3 Pro figures](building.md#speed) use different hardware, resolution and settings.

- I built an isolated Mac app and ran the 102 tests registered before adding the local generated game code. 101 passed and the real-executable test skipped. I supplied the game folder and it passed separately. The additional invalid-folder startup test passed after linking the game. All **103 distinct checks** therefore passed across these invocations. The newer Swift Builder checks passed separately. The optional UI quit suite and physical mobile devices were outside this run.
- I ran twelve hidden sessions including a warm-up, six exploratory captures, one settings probe and four follow-up captures. The exploratory captures overlapped a separate build, with changing workloads and cache state. I excluded those from the comparison below. No implementation changes were made to either repository for these tests.

## What the frame logs show

The four follow-up sessions used the same copied save and [fixed street](../tools/shader_bench.sh#L37-L39) at 1920×1080, hidden, muted, uncapped, VSync off. I disabled aggregate performance counters and retained per-frame logging. Each session ran 36 seconds after placement. The table uses the final 12 logged seconds, after the scene marker in every case. No dropped log lines were reported. “Frame” means the interval between recorded Present calls. GPU and recording times can overlap. All times are milliseconds.

| Mode | Frames | Median | p95 | p99 | Worst | GPU median | Record median | Median draws |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| TAA native | 2,860 | 4.05 | 4.96 | 6.86 | 145.29 | 4.04 | 2.43 | 1,662 |
| MetalFX temporal 67% | 2,664 | 4.41 | 5.34 | 6.62 | 12.71 | 4.42 | 2.37 | 1,673 |
| MetalFX 67% with RT reflections | 1,638 | 7.21 | 9.45 | 11.86 | 32.07 | 7.26 | 3.93 | 1,703 |
| RT reflections with MetalFX denoising at 67% | 886 | 13.40 | 16.09 | 18.02 | 21.23 | 13.31 | 3.34 | 2,272 |

**For this machine and scene, keep native TAA as the general default.** Cutting the input dimensions to 67% did not improve median interval in this sample. In frames with 1,500–1,799 draws the medians were 4.01 ms for TAA and 4.31 ms for MetalFX. TAA also had one major outlier. Its log showed 74 pipelines already built ahead, then a 139.5 ms draw-time compile and a 143.4 ms hitch in adjacent messages. The separate frame log’s worst interval was 145.29 ms. A p99 alone hides a hitch this rare.

**For ray tracing, measure denoising first.** The denoised run had more draws. Restricting both RT runs to 2,200–2,599 draws still yielded medians of 7.51 ms without denoising (618 frames) and 13.05 ms with it (366 frames). Matching draw counts only partially controls scene complexity. The GPU medians tracked frame intervals closely. The denoised run exceeded 16.667 ms on 29 of 886 frames. Test the denoiser as an opt-in quality feature with actual output comparisons. Separate its timing from neighboring work before optimizing the shader labeled “depth copy”.

The final time windows contain 8,048 Present calls. These are single observations per mode, with a shared, progressively populated test cache, variable traffic and other activity on the Mac. They support prioritization. They cannot establish causal speedups, visible frame rate, full input latency or sustained performance in traffic. The reproduction procedure and acceptance tests are at the end.

## Make builds trustworthy first

### 1. Ship the runtime that the launcher uses

**Reproduced build failure.** [The installer](../install.sh#L43-L49) fetches Awis13’s `liberty` branch and checks out [the pin](../X86RECOMP#L1). [CMake](../CMakeLists.txt#L20-L32) builds whatever is already in the local tree. I passed the launcher’s actual compile arguments to Clang with `-fsyntax-only` and substituted the pinned headers. [The call at line 922](../src/launcher_mac.mm#L922) fails because `recomp::gfx::FrameGenSupportedHere` is absent. This failed for both reviewed port/pin pairs, `d5e5ab7` with `1fe1ea1` and `7c357bd` with `81f4bd7`. It passed against the local [runtime header](../vendor/x86recomp/src/runtime/gfx/rt_denoise.h#L112) at `e4f103c`.

Publish or select a reachable, tested runtime commit and pin the repository URL, fetchable ref and SHA together. Check that the installer can fetch the SHA from a completely empty checkout. A fork-only hash in the current pin file is insufficient. Add an early configure-time API probe and a macOS CI job compiling the launcher against the actual pin, even when no game files are available. Keep a local runtime override for developers. Verify the offline Builder’s kit and the terminal-built app report matching feature support.

### 2. Refresh the app bundle without relinking the game

**Observed mismatch.** [CMakeLists.txt lines 16–18](../CMakeLists.txt#L16-L18) suppress a relink when a runtime library changes. [Lines 123–137](../CMakeLists.txt#L123-L137) copy libraries and sign the app only as a post-build step of the executable. In the existing local test build, the standalone graphics dylib had Mach-O UUID prefix `1ADBB985` and the copy in the bundle had `2FC0EE2C`. The release pair matched. This proves the test artifacts differed. It does not establish which library any given process loaded. CMake documents both the [dependency behavior](https://cmake.org/cmake/help/latest/prop_tgt/LINK_DEPENDS_NO_SHARED.html) and [build events](https://cmake.org/cmake/help/latest/command/add_custom_command.html#build-events).

Add a bundle target depending on the executable, explicit runtime library files, plist and icon. Stage changed inputs and sign the staged copies, then the bundle. Preserve the fast dylib-only rebuild. Validate with a renderer-only edit, a second no-op build, a clean launch without build-tree paths, and a Mach-O UUID check on both the bundled and loaded library. Record both Git revisions, dirty flags, compiler and actual binary identifiers with each benchmark. [The current runner](../tools/shader_bench.sh#L244-L273) records checkout revisions even if an older app was supplied.

## Fix frame delivery and graphics settings

### 3. Stop sleeping after long handoffs

**Reproduced in isolation.** [The main pacer](../src/main_pacer.h#L44-L83) tests the minimum of its last 16 periods. A long period leaves the old minimum intact, and periods of at least 100 ms never enter the ring. Warm 24 frames at 16.667 ms with 2.5 ms work after each wake. Then advance from entry to exit by 50 ms or 120 ms. Both independent probes returned **10.167 ms of additional sleep**. This is the requested delay in the synthetic case. Real scheduler overshoot and the frequency of this case in play are unknown.

Reject the newest invalid period before using history. Reset on loading, a long gap, or a rendering mode change. Test the transition back to stable cadence as well as the two stalls in [main_pacer_test](../tests/main_pacer_test.cpp#L73-L116). Next, distinguish actual render wait from the audio and particle joins and six frame hooks inside [the timed span](../src/bench.cpp#L140-L164). [The wait wrapper](../src/perf.cpp#L224-L234) already identifies the FB8 wait for the render thread. Measure requested and actual sleep, missed refreshes and input age with the Metal pacer fixed. Under `--no-launcher`, vary `GTAIV_LOW_LATENCY` alone with `RECOMP_LOW_LATENCY=1` to avoid changing audio and the GPU pacer at the same time.

### 4. Give dynamic resolution real GPU timings and usable tiers

**Source finding.** [The controller](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L6704-L6735) reads `last_gpu_ms`, but [the completion handler](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L8159-L8165) supplies time since frame start, including CPU work and queue delay. The value is [stored by NoteWork](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L11227-L11235). The same sample can be consumed more than once. A CPU stall can lower image quality with little effect on the bottleneck.

- Keep end-to-end timing for pacing. Give dynamic resolution a separate completed scene duration and a frame serial. Count each serial once, discard partial or stale samples, and keep display waits out. Reuse the [existing timestamp handling](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L8129-L8147). Apple documents [when command-buffer timestamps become valid](https://developer.apple.com/documentation/metal/mtlcommandbuffer/gpustarttime).
- Build tiers within device limits and include the exact cap. The [launcher](../src/launcher_options.h#L568-L593) offers 100%, 67%, 58% and 50%. The controller uses 55%, 65%, 75%, 85% and 100%. Both lower presets map to the bottom index. At 67% a step down goes to 55%, then recovery stops at 65%. Show fixed scale when no lower supported tier exists.
- Test repeated samples, CPU-only stalls, sustained GPU overload, recovery, all four caps and a resize mid-flight. Measure transition spikes separately because [resizing replaces targets](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L6737-L6775). Reserve alternate targets only if their memory cost is justified.

### 5. Correct the frame generation queue order

**High-confidence code finding, display validation pending.** [Show](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L9922-L10010) submits the scene early, then explicitly enqueues the real presentation buffer. The interpolator’s buffer is created and committed afterwards on the same queue. The earlier buffer copies current color over previous color. [Metal schedules in enqueue order](https://developer.apple.com/documentation/metal/mtlcommandbuffer), so the history copy can execute before interpolation reads the old image. The newer minimum-duration change affects scheduling of display time and leaves this queue reservation in place.

Keep early scene submission. Encode interpolation before overwriting history, and reserve the real presentation buffer after the interpolation work. First verify ordering with separate frame IDs in current and previous color. Then rotate the existing equal-format history textures where safe, retaining per-frame handles through GPU completion. Exercise camera cuts, HUD, skips, resizing, occlusion and two or three drawables. The current [display callback](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L10065-L10078) reports real frames. Add the [documented generated-frame event](../vendor/x86recomp/src/runtime/gfx/frame_log.h#L39-L46) and account for the interpolation command buffer in timing. Test in a visible window on a supported GPU. Report rendered FPS, displayed cadence, repeated frames and input latency separately.

### 6. Honor the denoiser’s resolution when TAA was selected

**Reproduced in the game.** With `RECOMP_UPSCALER=taa`, `RECOMP_RENDER_SCALE=0.58`, `GTAIV_RT=reflections` and `GTAIV_RT_DENOISE=1`, the M5 reported scale **1.00** and **1920×1080 → 1920×1080**. The same hardware accepted a 0.67 request with the MetalFX temporal option active, rendering **1286×724 → 1920×1080**. The latter is a separate configuration check.

[The existing test](../tests/launcher_options_test.mm#L530-L545) exercises exactly the 58% TAA case but stops at an environment variable. [Device initialization](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L830-L853) reads the requested value, then forces TAA and SMAA to 1.0. [StartDenoiser](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L6843-L6856) subsequently clamps that forced value and overwrites the dynamic-resolution cap. At 58%, native resolution has roughly three times the intended input pixels. The total frame cost will not scale by that ratio.

Keep requested scale separate from active scale. Resolve the final mode before creating targets. Apply the denoiser’s hardware bounds to the requested value and restore the native TAA/SMAA scale on fallback. Test actual texture dimensions, active scale, dynamic-resolution cap and fallback for every starting AA choice. Until corrected, select **MetalFX temporal** before enabling the denoiser if reduced resolution is wanted. Verify the actual dimensions in the game log.

## Recover memory and shorten allocation spikes

### 7. Compact the indirect call table

**Exhaustive offline check.** [Dispatch](../vendor/x86recomp/src/runtime/dispatch.cpp#L41-L64) initializes one function pointer per **byte** in the guest code section. [The section map](../symbols/gtaiv/pe_info.txt#L5) gives 9,869,818 bytes. At eight bytes per pointer, that is **75.30 MiB** for the executable alone. Of the 49,903 local generated entries, 45,157 start on a 16-byte boundary and 4,746 do not.

I built a temporary lookup model with one pointer per aligned slot plus sorted 16-byte offset/target pairs for the remainder. I assigned distinct nonzero IDs to all functions and compared every code offset, including invalid entries, against the original mapping. All 9,869,818 matched. Payload fell from 78,958,544 to 5,010,848 bytes, **70.52 MiB less** before container overhead. This is a storage calculation and lookup equivalence check. RSS, cache behavior and execution speed still need measurements.

Implement an exact aligned fast path and benchmark binary search against a small flat hash for unaligned calls. Never round the target down. Share lookup across [DLL checks and both dispatch widths](../vendor/x86recomp/src/runtime/dispatch.cpp#L357-L415). Keep out-of-range, thunk and invalid-target behavior. Test arbitrary code bases, dynamically loaded modules, null holes and instruction pointers near section boundaries. Measure dynamic alignment, lookup cost, memory footprint and frame tails on Mac and mobile. Drop the change if frequent unaligned calls cause a material slowdown.

### 8. Batch guest memory commits

**Isolated M5 microbenchmark.** [The allocator](../vendor/x86recomp/src/runtime/guest_alloc.cpp#L99-L114) holds its mutex and calls the [range primitive](../vendor/x86recomp/src/runtime/guest_memory.cpp#L66-L80) once per fresh 4 KiB guest page. The [default D3D9 shared heap](../vendor/x86recomp/src/runtime/hle/shared_heap.h#L33-L35) reaches that path via [device setup](../vendor/x86recomp/src/runtime/hle/d3d9_resource.cpp#L448-L460) and [heap growth](../vendor/x86recomp/src/runtime/guest_alloc.cpp#L174-L198). On a 16 KiB host page this can protect the same host page four times.

| Fresh range | Current protection calls | Median current | Median one range call |
|---|---:|---:|---:|
| 16 MiB | 4,096 | 1.189 ms | 0.005 ms |
| 256 MiB | 65,536 | 20.156 ms | 0.077 ms |

I compiled the two runtime sources at `-O3 -mcpu=apple-m1`, reserved aligned ranges and alternated the two paths over one warm-up and eleven measured pairs per size. I checked the first and last committed pages, then decommitted outside the timed region without touching page bodies. The second path called `GuestMemory::Commit` directly. It excludes allocator validation, locking and mixed-page handling. The 256 MiB heap normally initializes once. These numbers describe an opportunity during initialization and heap growth, with no implied per-frame saving.

Start with contiguous fresh runs, preserving data and protection on already-committed pages. Propagate failures. In a separate experiment, coalesce [decommit mappings](../vendor/x86recomp/src/runtime/guest_memory.cpp#L94-L109) only for completely unused adjacent host pages. Cover shared host-page neighbors, zero-on-recommit, protection queries, partial failures, file views and lazy memory. Compare allocation p95, lock duration and load transitions. Keep the [tvOS 192 MiB policy](../src/main.cpp#L230-L235) until measured on hardware.

## Reduce visible hitches before chasing average FPS

### 9. Separate startup work, shader misses and streaming

- **Loading redraws.** The port removes a fixed startup sleep, filters loader sleeps and separately removes a draw interval in [options.cpp](../src/options.cpp#L61-L113) and [the loading-screen hook](../src/options.cpp#L213-L216). In the instrumented TAA repeat, 35,645 frames with fewer than ten draws were recorded in the first six seconds of the frame log. Hidden uncapped throughput exaggerates this. Test throttling redundant loading artwork to the display cadence while leaving loader progress, event pumping, watchdogs and the skip-delay fixes intact. Compare time to an interactive game, CPU use, energy and animation smoothness. Avoid a blanket sleep or whole-game cap.
- **Shader compilation.** In the initial TAA pass the draw path reported a 93.4 ms pipeline compile near a 105.3 ms hitch. A 67% MetalFX run logged an 88.8 ms compile near a 94.0 ms hitch. These are temporal associations under load. Cold and warm runs need separate budgets. [The renderer already has archives, recipes and background prebuilding](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L9005-L9320). Track the stable pipeline key, first-use frame, prebuild enqueue and finish times, archive lookup result and blocking time around [synchronous fallback](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L8841-L8859). Prioritize costly early misses by their last observed deadline. Deduplicate in-flight work before adding concurrency. Preserve full visual correctness on a miss. Apple describes [archive-miss testing](https://developer.apple.com/videos/play/wwdc2023/10124/) and [compilation scheduling](https://developer.apple.com/documentation/metal/using-the-metal-4-compilation-api).
- **Ray tracing startup.** [SetRayTracing](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L2123-L2300) constructs multiple effect pipelines. [Reflection](../vendor/x86recomp/src/runtime/gfx/rt_reflection.mm#L1603-L1642), [fog](../vendor/x86recomp/src/runtime/gfx/rt_fog.mm#L119-L146) and [many-light](../vendor/x86recomp/src/runtime/gfx/rt_many_lights.mm#L723-L754) setup compile source. Time each constructor and cache hit separately. Test precompiling fixed library source for the supported deployment targets and asynchronously preparing only enabled variants. Keep a runtime fallback for device-dependent variants. The first RT run overlapped a build, so it cannot establish an absolute cold penalty.
- **Texture bursts.** Log bytes and elapsed time by decode, staging, upload and first use. Test driving across district boundaries with caches warm. Only defer work proven unused by the current frame. Keep first-use, lock, readback, update and reset ordering. For Apple TV, measure the [decoded texture memory problem](known-issues.md#L6-L7) and peak residency by mip before changing quality or budgets. No device result is inferred from the Mac.

### 10. Attribute GPU time before changing shaders

[Pass reporting](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L10463-L10480) measures consecutive end timestamps. Intervening untimed work is charged to the next label. In the follow-up denoised RT log, all “depth copy” entries averaged 7.64 ms per frame. Of that, 6.07 ms per frame occurred immediately after “denoise mask”. [The denoiser](../vendor/x86recomp/src/runtime/gfx/rt_denoise.mm#L373-L425) encodes MetalFX between timed operations. The label alone cannot establish that depth copying consumed those milliseconds. Correlate the same frame with a GPU capture or [Metal encoder timeline](https://developer.apple.com/documentation/xcode/monitoring-your-metal-apps-graphics-performance). Measure again without profiler overhead.

Then try these bounded changes, one at a time.

| Candidate | Why it might help | Guardrail |
|---|---|---|
| Gate optional RT statistics | [Reflection tracing](../vendor/x86recomp/src/runtime/gfx/rt_reflection.mm#L596-L610) emits eight SIMD-group atomic updates. [Readback](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L8023-L8048) uses several only for detailed stats. | Keep all history, work-list and feedback counts. Verify identical output with reporting off and complete counts with it on. |
| Resolve only selected RT material slots | [The draw path](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L3727-L3835) inspects up to 16 slots before the [alpha and albedo selectors](../vendor/x86recomp/src/runtime/gfx/rt_alpha.mm#L138-L220) choose individual slots. | Cache immutable type at creation. Reuse only within a draw for mutable texture properties. Check foliage and cutout silhouettes. |
| Rotate temporal color history | [Temporal MetalFX](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L6435-L6441) copies a full internal color image for the reactive mask. | Swap existing textures on complete overwrites only. Preserve partial loads, in-flight lifetimes and history resets. Measure bandwidth and tail latency. |
| Mark retained instances already selected for removal | [The replacement loop](../vendor/x86recomp/src/runtime/gfx/rt_scene.mm#L2911-L2935) searches the growing victim list. With V distinct entries, membership alone can require V(V−1)/2 comparisons. | Preserve drop order. Benchmark a burst of LOD changes against the existing [steady-state bookkeeping test](../vendor/x86recomp/tests/rt_scene_test.mm#L2680-L2712). |

## CPU, streaming and audio experiments

Run these experiments after profiling a busy route. Median render recording time and GPU time overlap. Never add them together to predict a frame rate.

### 11. Measure the main thread’s actual work

[The port already helps with queued jobs](../src/jobs.cpp#L54-L113) and [physics](../src/options.cpp#L116-L166). Its own [notes](../src/options.cpp#L23-L26) report no throughput gain from four or five workers with main-thread help. Six physics contexts include the main thread. Leave worker count alone initially.

[Job timing](../src/perf.cpp#L275-L292) starts after helping and sampling the job slots. It excludes useful work and lets workers progress before the timer starts. Log total join wall time, time helping, jobs executed, failed semaphore claims, lock wait and residual sleep by caller. Keep sampling sparse. Separate the main thread’s wait for render (FB8) from the render thread’s wait for main (FB4), audio, particle joins, overflows and intentional pacing. Add main-thread events to the [existing frame log format](../vendor/x86recomp/src/runtime/gfx/frame_log.h#L14-L57).

If queue contention is material, move job membership checks outside the critical section for validated wide waits and batch handle lookups under one lock. Release it before sleeping. Preserve FIFO head selection, semaphore accounting, event order, close races and stack limits. Exercise ring wrap, mixed pools, 1/3/25/50/64/65-job waits, timeouts and helpers disabled. A physics-heavy collision replay is the right test for reducing per-pair dispatch in [the SList handlers](../vendor/x86recomp/src/runtime/hle/kernel32.cpp). Keep atomic depth and sequence semantics.

### 12. Get more from the existing native functions

[The manifest](../manifest/native.list) contains 427 entries. [The build](../CMakeLists.txt#L36-L68) places their wrappers in `src/native.cpp` on the executable target. The generated units receive [CPU targeting, ThinLTO and optional profile flags](../vendor/x86recomp/CMakeLists.txt#L491-L535). The executable gets a link flag. Inspection of the generated compile commands confirmed the native unit had neither `-flto=thin` nor `-mcpu`. The local generated source contains 14,301 direct call occurrences naming 351 native-list addresses. These are static opportunities, with no execution frequency implied.

1. Trial matching CPU and ThinLTO compile flags on the native unit alone. Extend [Builder recipe substitution](../builder/make_recipe.py#L69-L90) to the same units. Check actual cross-module imports, text size, load time, link time and hot-scene p99. Preserve [FP contraction and fallback control](../src/native.cpp#L22-L40). [Clang’s ThinLTO design](https://clang.llvm.org/docs/ThinLTO.html) explains the need for bitcode at compile time.
2. Inspect optimized assembly around [the native register copies](../src/native.h#L63-L71). The local lift has 152 native snippets without XMM operands in instruction comments. Where copies survive optimization, extend [the generator](../tools/x86n.py#L1052-L1063) with conservative register masks like [the lifter’s](../vendor/x86recomp/tools/lifter/emit.cpp#L3409-L3418). Preserve high lanes and callee mutations. Differential-test registers, guest memory, x87, stack and fallback by address.
3. Test profile-guided optimization separately. [The training script](../tools/pgo.sh#L9-L22) assumes a private run directory, ignores the training exit status and reuses the release tree. The local release and kit cache entries were empty. Use isolated generate/use directories, require placement, clean profile flush and nonzero counters. Train on streets, traffic, combat and interiors. Validate on a held-out route, record compiler and lift hashes and surface stale-profile warnings. See [Clang’s instrumentation workflow](https://clang.llvm.org/docs/UsersManual.html#profile-guided-optimization).

### 13. Shorten file and handle operations

- [Five file wrappers](../src/paul.cpp#L25-L63) repeatedly resolve fixed names through [a locked slot scan](../vendor/x86recomp/src/runtime/hle/hle.cpp#L90-L103). Cache one address per wrapper after runtime initialization, scoped to the process. A single static in the common function would route unrelated imports to the same destination. Measure small reads, seeks and open counts with cold and warm storage. Preserve guest errors, offsets and event delivery.
- [Handle creation and close](../vendor/x86recomp/src/runtime/hle/kernel32_file.cpp#L357-L385) append slots and reset references. Track live, issued and retained capacity through long sessions. Release the last reference outside the shared lock. If metadata grows materially, reclaim empty blocks while preserving stale-handle rejection. Stress duplicate, close, wait and reopen races. No open-descriptor leak was demonstrated.
- [Language](../src/language.cpp#L255-L266) and [title artwork](../src/title_artwork.h#L7-L31) checks can reject unrelated basenames using slash-aware case-insensitive views before allocating folded paths. Keep [redirect precedence](../src/main.cpp#L108-L136), Unicode paths, episode fallback and mod changes. Count allocations and filesystem calls before attempting asynchronous I/O.

### 14. Protect audio deadlines

[The mixer](../vendor/x86recomp/src/runtime/audio/mixer.cpp#L924-L931) already has a 1:1 fast path. [DirectSound](../vendor/x86recomp/src/runtime/hle/dsound.cpp#L167-L203) still checks notification positions per frame. Split existing reads at wraparound and sorted notification boundaries. If 1:1 six-channel playback is common, specialize [MixBed](../vendor/x86recomp/src/runtime/audio/mixer.cpp#L1198-L1245) for zero fractional phase. Preserve interpolation fallback, ramps, cursor semantics, duplicate events and loop/stop order. Test 44.1 and 48 kHz, both latency modes and spatial on/off with sample comparisons. Measure p99 mixer time, underruns and stale blocks with `GTAIV_AUDIO_LOG=1`, then retest without diagnostics. Muted game runs provide no evidence of an audible issue.

## Build and test turnaround

### 15. Invalidate only the affected stage

[Builder](../builder/Sources/Engine.swift#L497-L515) hashes the whole kit into a single key. [A mismatch](../builder/Sources/BuildCache.swift#L73-L87) clears translated code, objects, the link cache and the binary. The benchmark build’s Ninja log recorded 108.5 s from starting the final link through post-build packaging. This includes competing work. Avoid unnecessary links first.

Use separate content keys for lift, native translation, compilation, link and packaging. Include the compiler, resolved CPU model and SDK version in the relevant keys, plus depfiles for transitive includes. [Lift completion](../builder/Sources/BuildCache.swift#L94-L101) currently accepts any generated C++ or header alongside its marker. [Object reuse](../builder/Sources/BuildCache.swift#L109-L122) can accept an object when a source is missing. Validate all expected outputs before reuse. Publish completed files by atomic rename and write the stage marker last. Extend [cache checks](../builder/Checks/BuildCacheCheck.swift) with interrupted output, one missing unit, a changed include and a framework-only update.

[The translator](../tools/x86n.py#L13-L32) starts an objdump process for each function. Both [the CLI](../tools/lift.sh#L26-L35) and [Builder](../builder/Sources/Engine.swift#L569-L592) start Python per function. Benchmark persistent workers with a shared parsed jump table, grouped disassembly where boundaries allow, deterministic output and cancellation. Check all 427 outputs byte-for-byte. Keep Builder’s existing CPU tuning and precompiled header. [The installer](../install.sh#L51-L69) should build the lifter target first and avoid rewriting identical generated files, especially on repeat runs.

### 16. Keep full tests and add a fast local loop

In the snapshot suite [lift_flags](../vendor/x86recomp/tests/lift_flags_test.cpp#L146-L166) ran 380,000 trials in 171.24 s. [rt_shadow](../vendor/x86recomp/tests/rt_shadow_test.mm) took 48.54 s. Together they took about two thirds of the 329.24 s serial run, with concurrent activity. The flags test already accepts a trial count. Register a short deterministic smoke variant and label the full oracle and GPU stress cases for CI. Keep full checks required for releases and relevant runtime changes. [The Builder check script](../builder/check_builder.sh#L8-L33) recompiles common Swift sources for each check. Measure a shared module and keep separate entry points.

## Reproduce the measurements

Game tests used the port and runtime snapshots at `d5e5ab7` and `49a232d`. I built temporary Git archives with the existing local generated files and cached dependency sources. I used Ninja, RelWithDebInfo, `-O2 -g0` for C++ and Objective-C++ without disabling assertions, `RECOMP_HOST_CPU=apple-m1`, ThinLTO and host SSE enabled, no PGO. I checked the executable hash. I used a separately signed temporary app copy under a different bundle ID, a temporary home and data folder, and a copied IV save. No launcher presets or personal mod directory were imported. The existing generated files were reused without regenerating them. This is one machine and one short scene.

The [shader benchmark script](../tools/shader_bench.sh#L16-L47) supplied the isolation pattern, save slot, resolution and scene. Its external farm and default USB paths were unavailable, so I used a temporary direct-process harness. For a comparable local run, run from an isolated app copy with a unique bundle ID, a copied save at [the test slot](../tools/shader_bench.sh#L172-L178) and separate writable paths. Repeat with the mode switches in the table above. This example assumes `APP`, `GAME` and a fresh prepared `WORK` directory are set.

```sh
env CFFIXED_USER_HOME="$WORK/home" HOME="$WORK/home" XDG_DATA_HOME="$WORK/data" \
  GTAIV_HIDDEN=1 GTAIV_BACKGROUND=1 RECOMP_AUDIO_MUTE=1 GTAIV_SAVE_SYNC=0 \
  GTAIV_GFX=metal GTAIV_VSYNC=0 GTAIV_SKIP_INTRO=1 GTAIV_CONTINUE=1 \
  GTAIV_BENCH=-421.9,1494,18.9,90,13,1 GTAIV_LOAD_LOG=1 GTAIV_PLAY_LOG=0 \
  GTAIV_PERF=0 GTAIV_HITCH=50 GTAIV_FPS_REPORT=3 GTAIV_GPU_MEMORY=1 \
  RECOMP_FRAME_LOG="$WORK/frames.txt" RECOMP_SHARPNESS=0.9 \
  RECOMP_UPSCALER=taa RECOMP_RENDER_SCALE=1 GTAIV_RT=off \
  "$APP/Contents/MacOS/gtaiv" --no-launcher --game-dir "$GAME" -- \
    -width 1920 -height 1080 >"$WORK/game.log" 2>&1
```

For the other rows use `RECOMP_UPSCALER=metalfx RECOMP_RENDER_SCALE=0.67`, then add `GTAIV_RT=reflections`, then also `GTAIV_RT_DENOISE=1`. Keep DRS and interpolation off. Stop each process 36 seconds after the placement marker. Count only the last 12 seconds of logged Present records. This minimal Python fragment reproduces the interval columns from one [frame log](../vendor/x86recomp/src/runtime/gfx/frame_log.h#L14-L31).

```python
import sys
with open(sys.argv[1]) as source:
    frames = [line.split() for line in source if line.startswith("p ")]
end = float(frames[-1][2])
ms = sorted(float(f[3]) for f in frames if float(f[2]) > end - 12)
print(len(ms), *(ms[int(p * (len(ms) - 1) + 0.5)] for p in (.5, .95, .99, 1)))
```

### Benchmark quality gates

- [The report](../tools/shader_bench_report.py#L132-L158) derives first scene from loading-screen dismissal and starts counting after placement. [The renderer](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L9177-L9191) uses a different heuristic of 100 depth-writing draws. In the final TAA run the respective log values were 6.83 s and 23.77 s. They have different clock origins and meanings. [Placement](../src/bench.cpp#L195-L249) can precede or follow the graphics marker. Log phase transitions with one monotonic clock and frame serial. Keep cold load, placement, streaming and steady intervals distinct. Avoid treating the worst interval p99 or the p1 of short FPS reports as a run-level percentile.
- Add a local mode alongside the farm runner. Capture the save digest, settings, game revision, loaded library identifiers, display, thermal state, cache condition, frame counts and dropped log events. Verify a comparable draw distribution, resolution and scene. Reject incomplete runs. Keep test settings, cache and saves isolated.
- For a release decision, alternate the baseline and candidate at least three times each over 120 seconds of measured play per route. Include a fixed street, moving traffic, district transitions, night rain, a subway and an interior. Compare each run’s median, p95, p99, maximum, hitches over 33 and 50 ms, and peak memory. Retain per-run spread. Disable expensive counters for confirmation. Test devices under sustained load as well as during launch.
- Use a visible run with normal audio for input, display and mixer tests. [Hidden windows skip Show](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L9902-L9913). Distinguish simulation, GPU completion, actual display cadence and input latency. [Apple’s HUD metrics](https://developer.apple.com/documentation/xcode/understanding-metal-performance-hud-metrics) describe the different clocks.
