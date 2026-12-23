# Liberty Pro Max optimization follow-up

19 December 2026 · Port `a4489ac` · x86recomp `2241b71` · Apple M5, 16 GB, macOS 27.3

**Start with shader creation on the drawing thread and MetalFX denoiser resizing.** In one frame, 13 shader jobs accounted for 7.84 of 7.85 seconds of CPU recording. Three resolution changes in another launch occupied 4.22 seconds of recording time. Both issues persisted with warmer caches at reduced severity.

The [first audit](optimization-audit.md) describes earlier commits. The [current pin](../X86RECOMP#L1) matched the local runtime and advertised branch tip when checked. I built both projects from Git archives, regenerated the game code and ran the Mac app. The launcher built, the post-hitch pacer tests passed and the denoiser honored the requested 58% scale.

## What to tackle next

| Order | Work | Evidence and acceptance test |
|---|---|---|
| 1 | Fix local benchmark control and pipeline parsing | Two independent reproductions below. A local job must end on time and the summary must count both log formats. |
| 2 | Prioritize first-use shaders and prepare a fallback | One frame spent 7.84 s running 13 shader jobs. A partial cache still left three stalls over a second each. Track the worst frame and total blocking time on new routes. |
| 3 | Move denoiser creation off the frame path | Three tier changes cost over four seconds of CPU recording time in one startup. Replay the same steps from cold and warm caches, logging resize and creation times separately. |
| 4 | Limit redundant loading redraws | A second loop submits thousands of frames with no draws. Compare energy, clear behavior and time to control. |
| 5 | Make retraining and packaging reliable | Replacing a profile in place can reuse old objects. A missing library can survive a successful bundle build. |
| 6 | Share work within the denoiser mask and test frame interpolation after cuts | A measured GPU experiment and a separate history issue. Check visual stability on a physical display before shipping either change. |
| 7 | Narrow Builder invalidation to affected translation units | One renderer implementation edit invalidated the whole compile stage in a fixture. |

## Two ways the benchmark can mislead

### Local runs can ignore both deadlines

In [local mode](../tools/shader_bench.sh#L281-L326), the background shell replaces itself with the game. The script stores that process ID as `FARM_PID`, then [searches its children](../tools/shader_bench.sh#L188-L223) for the game. The unsuccessful lookup skips the checks for placement and timeout. The stop path also assumes a parent and a child.

I ran the unmodified script with a temporary signed app whose executable printed the placement message immediately and exited successfully after six seconds. With `--local --play 1 --start-timeout 2`, the runner missed the marker, waited for the fixture to exit and returned 1. The executable's parent was the runner. A game that stays open can keep the loop running indefinitely.

Use the directly launched PID in local mode and start the clock at launch. Keep the parent check for farm mode. Test successful placement, missing marker, early exit, interruption, cleanup and two consecutive runs. Keep a start deadline even when PID discovery fails. I used a separate direct-process harness for all game runs below.

### The report misses the current pipeline log format

[The runtime](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L8912-L8932) now places a key and frame number between the pipeline number and the words `compiled in`. [The parser](../tools/shader_bench_report.py#L37-L50) and [its passing tests](../tests/test_shader_bench_report.py#L24-L50) expect the older format. The runtime logs draw-time pipeline builds that exceed 2 ms. Archive hits, aggregate performance counters and separate [stand-in logs](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L8994-L9008) have different meanings.

| Actual log | Keyed lines | At least 20 ms | Longest | Parser count |
|---|---:|---:|---:|---:|
| New test cache, native TAA | 116 | 54 | 191.6 ms | 0 |
| Next TAA launch | 14 | 11 | 94.2 ms | 0 |
| MetalFX temporal at 67%, 120 FPS target | 10 | 7 | 53.0 ms | 0 |

Preserve old logs and store the extra fields. This independent check reads one log from the command line.

```python
import re, sys
pattern = re.compile(
    r"gfx: pipeline (\d+)(?: \(key ([0-9a-fA-F]+), frame (\d+)\))? compiled in ([\d.]+) ms"
)
with open(sys.argv[1], errors="replace") as source:
    hits = [m.groups() for line in source if (m := pattern.search(line))]
ms = [float(row[3]) for row in hits]
print(len(ms), sum(x >= 20 for x in ms), max(ms, default=None))
```

**Prioritize groups of misses.** In the MetalFX run, four lines tagged 29033 totaled 77.7 ms beside an 83.416 ms Present interval. Three tagged 29413 totaled 49.2 ms beside 55.474 ms. GPU busy time was 4.809 and 4.725 ms respectively. A per-pipeline threshold of 20 ms would hide 29.1 ms of the second group. Rank repeated groups by cumulative time, frequency and first use. Feed that ranking to [work queued ahead](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L9336-L9352) once shader dependencies are available.

For exact attribution, pass the originating serial to the encoder. The log reads a shared [recording serial](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L8128-L8141) which may already have advanced. [The hitch reporter](../vendor/x86recomp/src/runtime/hle/present.cpp#L126-L160) counts calls independently. It printed 29032 and 29412 for those two events. Do not apply a fixed offset. Log a common serial and monotonic time for placement, load completion and first scene too. The [report](../tools/shader_bench_report.py#L132-L158) still presents loading-screen dismissal as first scene.

## Why the first draw can freeze for seconds

**The existing fallback arrives too late to cover shader creation.** Even with dynamic resolution off, the original app spent 1.12, 1.17 and 1.19 seconds recording frames 41245, 41260 and 41284 in one run. GPU busy time was 25–28 ms. The nearby messages about temporary replacement pipelines explained only tens of milliseconds apiece.

I added timers to a temporary build around [the first-draw lookup and completion](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L3005-L3027). For each lookup taking over 5 ms including completion, I recorded the serial, shader hash, execution mode, ray-query patch flag, lookup time, completion time and the shader's translation and library counters. The [job implementation](../vendor/x86recomp/src/runtime/gfx/shader_jobs.h#L85-L105) distinguishes ready results, jobs joined on another thread and jobs run by the caller.

These are individual frames from two diagnostic runs with fixed 58% scale, reflections, denoising and aggregate counters on. They correspond to `training` and `partial_cache` in the [job records](optimization-shader-jobs.csv). Times are milliseconds. Job time is the sum of logged `Get` calls. The patched column is the subset for jobs that produced a shader with ray queries.

| Cache | Serial | Present | CPU recording | GPU busy | Jobs | Job time | Patched |
|---|---:|---:|---:|---:|---:|---:|---:|
| Fresh | 39122 | 9,208.2 | 9,207.4 | 40.3 | 62 | 7,201.4 | 1,040.9 |
| Fresh | 39234 | 10,263.0 | 7,597.7 | 38.1 | 24 | 7,554.1 | 5,782.7 |
| Fresh | 39237 | 7,974.1 | 7,852.9 | 44.4 | 13 | 7,839.4 | 6,592.0 |
| Reused | 41698 | 1,281.1 | 1,274.6 | 25.8 | 1 | 1,269.2 | 1,269.2 |
| Reused | 41826 | 1,310.6 | 1,302.4 | 25.5 | 1 | 1,296.9 | 1,296.9 |
| Reused | 42025 | 1,387.3 | 1,380.2 | 24.6 | 3 | 1,374.5 | 1,144.6 |

All 125 logged jobs in these two runs **ran on the caller**. Frame 39237 spent 7,772 ms in the [Metal library stage](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L2845-L2908) and 67 ms translating inside those calls. That stage includes source preparation and multiple library requests. A macOS stack sample also showed `RecordDraw → EnsureShader → OnceJobs::Get → CompileShader → RtForwardCompile → newLibraryWithSource`. The existing [stand-in pipeline](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L8898-L8905) is requested **after** [the draw needs a shader function](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L3208-L3225). It cannot hide these earlier waits.

The fresh run used a new app ID and home, with an 18-second stack sample starting at first scene. The app received a close request and the harness forced it to exit after a six-second grace period. Only completed records are used. The next launch reused 253 translations and an archive reporting 91 pipelines, ran without sampling and exited normally. Cache contents were partial. These are diagnostic examples, unsuitable for estimating the probability of a stall. Also exclude [the benchmark's forced scene load and teleport](../src/bench.cpp#L216-L228) when measuring normal driving. The whole gap around placement cannot be assigned to compilation.

### A scheduling experiment that moved the stalls

I recorded when jobs were registered in another fresh run. All 12 slow ray-query jobs were registered on frame 1, **16.7 to 49.7 seconds** before their blocking calls. That elapsed time includes other stalls, so only part of it is available for background compilation. The [initial queue](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L3030-L3038) uses creation order. [New shaders](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L2719-L2727) and [variants created at draw time](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L7242-L7279) can follow different paths.

I tested one change in a separate copy. I took the 120 distinct shader hashes from the first diagnostic run in order of logged use. At the first `AdoptFinished`, I sorted `waiters_.KeysInOrder()` by position in that list, preserving the creation order of unlisted keys at the end. I then called `Prefetch` as before, with the same three Mac workers. This moved 118 of 600 waiting jobs to the front. Two had already run. The comparison used separate new app IDs and homes, identical timers, aggregate counters on and the same street. The runs are labeled `creation_order` and `first_use_order` in the data. Both runs exited normally.

| Whole launch through 30 s after placement | Creation order | Prior misses first |
|---|---:|---:|
| Logged jobs over 5 ms | 115 | 53 |
| Time in jobs on the priority list | 21.01 s | 0.12 s |
| Time in all other logged jobs | 3.98 s | 19.62 s |
| Total logged lookup time | 24.99 s | 19.74 s |
| First scene after launch | 39.47 s | 36.59 s |
| Worst Present interval | 10.38 s | 8.48 s |
| Intervals over one second | 5 | 9 |

**Do not ship a list of misses alone.** It reduced blocking on the targeted shaders, but 51 other jobs now crossed the threshold. Ray-query jobs alone still cost 14.42 s in the trial and 14.09 s in the baseline. This was one pair on a variable scene with different numbers of completed frames. A shorter worst frame can coexist with more interruptions.

[The 293 individual shader records](optimization-shader-jobs.csv) include the two diagnostic launches and both scheduling runs. Filter `run=training` in file order to reproduce the list. Treat hashes as hexadecimal text. `get_ms` is blocking wall time. Translation and library times describe the underlying job and can overlap earlier work if joined. Registration and lead times were collected only in the last two runs.

**Next experiment.** Capture first use for *all* drawn shaders, including those ready before the draw. Rank jobs by deadline and measured cost across several scenes. Keep spare capacity for unexpected shaders. For a ray-query shader that cannot meet its deadline, try preparing its existing plain function first and [publishing the full function](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L2967-L2992) at a frame boundary. Keep pipeline keys distinct and check for temporary missing reflections. Test on an unseen route with fresh and reused caches. Require improvements in time to control, time blocked, count of long pauses and longest pause before changing defaults.

A separate warm night sample with `GTAIV_PERF=1` and the last two bench parameters set to `23,3` suggests a different steady limit. In its last 152-frame report the renderer waited 8.63 ms per frame for a frame slot. The 32-job group at `0095FAF5` averaged 0.46 ms helping and 0.16 ms waiting. These waits can overlap. Measure GPU work and queue depth before adding general job workers.

## Dynamic resolution can pause the game for seconds

With TAA selected, reflections and denoising enabled and scale set to 58%, the renderer now reports **1114×626 → 1920×1080**. [StartDenoiser](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L6871-L6896) correctly uses the requested scale. The [initial dynamic resolution scaling (DRS) message](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L866-L880) still advertised six tiers from 50% to 100%. After the denoiser took over, the real tiers were 58%, 50%, 42% and one third. Move that message after final mode selection and report the active range after fallback.

The first run with a 120 FPS target stepped down three times **before player placement**. Each new size was immediately followed by a large hitch. I joined the [Present, CPU and GPU records](../vendor/x86recomp/src/runtime/gfx/frame_log.h#L14-L31) by serial. All times below are milliseconds.

| New input size | Serial | Present interval | CPU recording | GPU busy |
|---|---:|---:|---:|---:|
| 960×540 | 39996 | 1,539.86 | 1,530.07 | 24.94 |
| 806×454 | 40009 | 1,785.55 | 1,777.57 | 21.51 |
| 640×360 | 40022 | 915.75 | 907.41 | 17.95 |

A second run with a warmer cache followed the same steps. CPU recording fell to **90.87, 77.76 and 68.52 ms**. Each still exceeds four 60 Hz frame budgets. The first run was an early encounter with these sizes in the test cache. It does not predict the cost of every resize.

[The controller](../vendor/x86recomp/src/runtime/gfx/drs_control.h#L57-L95) can descend after 12 over-budget samples. [The resize](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L6753-L6808) replaces targets. On the next lighting pass, [DenoiseGuides](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L6951-L6964) calls [RtDenoiser::Ensure](../vendor/x86recomp/src/runtime/gfx/rt_denoise.mm#L293-L361). It retains only the current size and requests synchronous initialization of MetalFX.

**Isolated confirmation.** I linked a small Objective-C++ driver to the built graphics library, created one denoiser and called `Ensure` with RGBA16Float, hit distances enabled and 1920×1080 output. Each row is one call per sweep, timed on the host without encoding a frame. Between size changes an immediate repeat of the same dimensions took under 1 µs.

| Input | First sweep | Second sweep in same process |
|---|---:|---:|
| 1114×626 | 1,042.61 ms | 84.07 ms |
| 960×540 | 1,178.41 ms | 78.61 ms |
| 806×454 | 1,383.91 ms | 71.71 ms |
| 640×360 | 713.52 ms | 63.38 ms |

This measures creation, texture allocation and object retirement together. It cannot assign every millisecond in the game to compilation. A separate exploratory build allowing background initialization still had first-sweep calls over a second at 2400×1350. That different resolution prevents a direct comparison. [Apple describes the startup and early-frame tradeoff](https://developer.apple.com/documentation/metalfx/mtlfxtemporaldenoisedscalerdescriptor/requiressynchronousinitialization).

**First experiment.** Keep rendering at the last usable scale while a worker prepares one adjacent tier. Publish the complete resources together at a frame boundary. Reset temporal history, ignore samples from older generations, and retire old resources after GPU completion. Rate-limit further transitions until the new tier produces representative samples. Keep a fixed scale under memory pressure.

The [eleven explicit guide and history textures](../vendor/x86recomp/src/runtime/gfx/rt_denoise.mm#L346-L361) alone total 53 nominal bytes per input pixel, about 35.25 MiB at 58% and 26.20 MiB at 50%, before alignment, output and MetalFX internals. Budget the measured peak. For ordinary temporal upscaling, separately evaluate [MetalFX dynamic input dimensions](https://developer.apple.com/documentation/metalfx/mtlfxtemporalscalerdescriptor/isinputcontentpropertiesenabled) in [EnsureScaler](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L5859-L5905).

## A second loading loop still submits empty frames

The [loading redraw cap](../src/options.cpp#L213-L224) works. With a common warmed home directory, I launched the same TAA scene four times, changing only `GTAIV_FAST_LOADING_REDRAW` between its default and 1. A light frame here has fewer than ten draws. The early window uses frame-log time below six seconds. The later column counts the dominant repeated record after that window, with zero draws, one pass and five recorded operations.

| Run in order | Early light frames | Later repeated records | Seconds between first and last such record | Placement after launch |
|---|---:|---:|---:|---:|
| Default A | 366 | 26,752 | 2.002 | 14.89 s |
| Uncapped A | 41,258 | 28,320 | 2.001 | 15.49 s |
| Uncapped B | 48,533 | 30,843 | 2.002 | 14.16 s |
| Default B | 369 | 16,702 | 2.001 | 13.74 s |

In the two default runs those repeated records accounted for about 313 and 159 ms of summed GPU busy time. The app was hidden with VSync off throughout. The display normally limits submission, and a zero-draw pass can still clear an image. The two-second interval appears time-based. Reducing its work may save energy without making the player interactive any sooner.

A separate one-second macOS stack sample triggered at loading-screen dismissal showed the main thread in [Frontend_StartGame](../src/options.cpp#L375-L385). On a guest thread, 327 of 341 samples went through `008A2EF0 → 008A1D10 → 00855640 → 005B6300 → 00407CD0` into [D3D9 swap-chain Present](../vendor/x86recomp/src/runtime/hle/d3d9.cpp#L847-L853). Of those, 317 were waiting on the condition variable in [WaitForFrameSlot](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L11350-L11364). These are stack samples including blocked time. They do not show 93% CPU utilization.

**Experiment.** Tag this transition at its producer. Count unchanged clear-only submissions after the first visible clear and cap their redraw frequency there. Preserve [event pumping, screenshots and watchdog progress](../vendor/x86recomp/src/runtime/hle/present.cpp#L101-L149), handle changes to clear color, overlays and window state immediately, and leave streaming and timers running. Test title, Continue, save selection, fades, alt-tab and closing during load. Compare wall time to control, CPU time and energy on a visible run. A blanket delay in Present could slow normal gameplay.

## A narrower Metal optimization with measured savings

The new [depth comparison](../vendor/x86recomp/src/runtime/gfx/rt_denoise.mm#L75-L130) reprojects a pixel and reads a 3×3 neighborhood in previous depth. The mask can do this again for all four immediate neighbors. Adjacent threads recompute most of the same values.

I compiled a temporary variant. A 16×8 group computes an 18×10 tile including a one-pixel border, using 720 bytes of shared floats. With history valid, this takes 180 evaluations per full group versus up to 640 on the original path. Existing early exits mean the saving varies. I preserved the original order of neighbor checks and the 0.99 cutoff. The history copies, albedo tests, hit output and moved-pixel counter were unchanged.

### GPU checks

I compiled the original kernel from the reviewed source and the trial version with Metal on this Mac. The reactive R8 output and R16Float hit output matched byte for byte, and the moved-pixel count matched, in all six checks. Each figure is the median of 22 command buffers per version, eight dispatches per buffer, interleaved in original, trial, trial, original order. Times are per dispatch from GPU start/end, excluding texture uploads and readback.

| Synthetic input | Current | Shared tile |
|---|---:|---:|
| 1114×626, static gradient | 447 µs | 215 µs |
| 1114×626, moving patches | 713 µs | 366 µs |
| 1114×626, reversed depth with shifted projection | 381 µs | 200 µs |
| 1920×1080, static gradient | 1,319 µs | 624 µs |
| 1920×1080, moving patches | 1,171 µs | 600 µs |
| 1920×1080, reversed depth with shifted projection | 1,129 µs | 589 µs |

The smaller input tests partial edge groups. The synthetic changes are deliberately broad and do not model a traffic distribution. [The existing test](../vendor/x86recomp/tests/rt_denoise_test.mm#L372-L403) covers a 10×10 region whose depth changed within a frame. Its [default arguments](../vendor/x86recomp/src/runtime/gfx/rt_denoise.h#L168-L170) leave the new previous-depth path disabled. Extend it with history, reversed depth, reset, off-screen reprojection and odd dimensions.

### Four runs in the game

I replaced only the graphics library in a second temporary signed app. I verified which library loaded, then compared the original and trial in the order below. Each row covers the final 12 seconds at fixed 58% scale with reflections and denoising. Mask, MetalFX denoise and Present are medians. All times are milliseconds. The last column counts intervals longer than 16.667 ms.

| Run | Frames | Median draws / TLAS instances | Mask | MetalFX denoise | Present | Present p99 | Worst | Over budget |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Original A | 788 | 3,096 / 5,254 | 0.464 | 6.700 | 13.367 | 14.989 | 1,429.466 | 3 |
| Tile A | 737 | 3,124 / 5,266 | 0.239 | 6.719 | 13.137 | 17.503 | 1,393.264 | 9 |
| Tile B | 775 | 3,123 / 4,470 | 0.240 | 7.266 | 13.750 | 17.374 | 1,252.265 | 17 |
| Original B | 908 | 3,132 / 4,462 | 0.465 | 6.509 | 13.234 | 14.515 | 16.364 | 0 |

**The mask saved 0.225 ms in each pair, about 48%.** Median Present improved in one pair and worsened in the other. Both trial runs had worse p99. The first trial had library-load tracing on and a much longer startup. The number of instances in the ray-tracing scene changed between pairs. These short runs support a local GPU saving. They cannot establish an overall frame-rate gain or attribute the longer tail to the shader. The worst intervals matter even when fewer than 1% of frames stall.

The [new MetalFX marker](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L7050-L7055) measures a much larger 6.5–7.3 ms using a [one-texel copy](../vendor/x86recomp/src/runtime/gfx/gpu_timer.h#L79-L98). [The counters](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L10545-L10571) measure between pass ends, so that interval can include the [two preceding history copies](../vendor/x86recomp/src/runtime/gfx/rt_denoise.mm#L447-L452). Time those copies separately before trying to swap history buffers. Check resource lifetimes across frames in flight. No separate depth-copy cost showed up in these windows with the clear optimizations enabled.

Keep the trial behind a switch until image comparisons cover motion, disocclusion, fences, reflections, cuts and resets. Retest on longer alternating routes with matched caches, visible frame pacing, logging off and a second GPU. Include sustained mobile power and memory use before enabling it there.

### Image comparison of the shared-tile mask (December 23)

The tiled mask is on by default since `e2c0ead`. Both kernels were run on the same inputs through `EncodeMasks`, and every pixel was compared.

**The logic is the same; the last bit was not.** Picture borders, partial edge groups, tile edges, neighbor order and the history copies all agree. But the two kernels are compiled separately with fast math, and each summed the reprojection's matrix product in a different order. The earlier checks used only identity and shift matrices, where the order does not matter, so they matched byte for byte. With a real camera matrix they do not.

| Comparison, installed kernels | Pixels compared | Pixels that differ |
|---|---:|---:|
| Game at 1920×1080 and 58%, camera still, 72 frames | 50 million | 0 |
| Same, camera turning and walking, 2,326 frames | 1,622 million | 63,796 (0.004%, about 27 a frame) |
| Synthetic street, 10 sizes, both depth directions | 269 million | 256,181 (0.1%) |

In the game 95% of the differing pixels are one step of 255 apart; 50 in the whole run were 0 in one mask and 1 in the other. Hit distances never differ. Against double-precision arithmetic both kernels are equally close (0.10% of the pixels one step off). **This is rounding, not a defect, and no reason to turn the tiled mask off.**

**Repair.** The product is now written as one fixed chain of `fma`, a single statement in the function both kernels share. The two masks are then identical in every comparison: 1,155 million synthetic pixels at the game's sizes, odd sizes and every size from 1×1 to 40×40, and all 2,398 game frames. It costs no GPU time. Safe math would also do it, but takes a quarter more time. Fast math stays on, so the test guards the result, not the language: `rt_denoise_test` now covers a camera matrix, tile remainders, frames in a row, a cut and changed albedo. The earlier test passed on the kernels that differed.

GPU time of the mask alone at 1114×626, medians: 367 µs before, 216 µs tiled with the camera moving; 462 and 232 µs standing still. If every pixel's depth changed after the lighting, the tiled mask is slower (148 against 111 µs), because it always fills the tile.

None of this runs with ray tracing off. Other GPU families, iPhone and iPad were not tested.

### Reproduce the trial

In an isolated copy of [the mask kernel](../vendor/x86recomp/src/runtime/gfx/rt_denoise.mm#L103-L130), insert this before the bounds check. All lanes must reach the barrier under the same uniform flag.

```metal
threadgroup float grid[180];
const uint tid = (gid.y % 8u) * 16u + gid.x % 16u;
const int2 origin = int2(gid.x / 16u * 16u, gid.y / 8u * 8u) - 1;
if (p.flags & 4u) {
  for (uint h = tid; h < 180; h += 128)
    grid[h] = rt_dn_depth_disocc(depth_lit, prev_depth, p,
                                origin + int2(h % 18u, h / 18u), int2(p.size));
  threadgroup_barrier(mem_flags::mem_threadgroup);
}
```

Replace only the five calls computing `dr` inside the existing branch with the following reads.

```metal
const uint n = (gid.y % 8u + 1) * 18 + (gid.x % 16u) + 1;
float dr = grid[n];
if (dr < 0.99) dr = max(dr, grid[n + 1]);
if (dr < 0.99) dr = max(dr, grid[n - 1]);
if (dr < 0.99) dr = max(dr, grid[n + 18]);
if (dr < 0.99) dr = max(dr, grid[n - 18]);
```

In [EncodeMasks](../vendor/x86recomp/src/runtime/gfx/rt_denoise.mm#L429-L451) dispatch **full groups** with `dispatchThreadgroups:MTLSizeMake((t.w+15)/16, (t.h+7)/8, 1) threadsPerThreadgroup:MTLSizeMake(16, 8, 1)`. This is essential for the fixed stride of 128. [Metal can shrink edge groups](https://developer.apple.com/documentation/metal/calculating-threadgroup-and-grid-sizes) with the existing dispatch method. Leave the guide kernel alone. Do not apply this compute-kernel change to the ordinary temporal scaler's fragment shader without a separate experiment.

## Frame interpolation can reuse the wrong history

The [queue order and generated-frame timestamp](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L10004-L10083) address the earlier sequencing issue. There is still a gap after a camera cut or a missing drawable. Suppose the last interpolation used real frame A. On B the renderer skips interpolation but [still copies B into the previous texture](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L10084-L10093). On C it can pass B as previous with `shouldResetHistory = NO`, even though the last encode used A. [Apple requires the prior encoded color when keeping history](https://developer.apple.com/documentation/metalfx/mtlfxframeinterpolatorbase/shouldresethistory).

Keep a pending reset until the next actual encode, including after recreating the interpolator. Track the serial of the last encoded color and the serial in the previous texture. Test A → cut → C, a missed drawable, consecutive misses, resizing and normal playback. Confirm the generated and real display times on screen. This finding comes from code review. The hidden measurements cannot establish a visible artifact.

Also count [interpolator creations](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L10228-L10264). If coupled creation fails and standalone creation succeeds, the cached scaler pointer is null. Passing the same non-null scaler again misses that cache. If reproduced, cache the fallback decision by requested scaler, dimensions and resource generation.

## Make builds repeatable

### Recover missing bundle contents

The new [bundle target](../CMakeLists.txt#L161-L195) depends on the libraries, yet declares only its stamp as an output. A fixture reproduced a missing app and a missing library. I repeated the library test with the **full temporary app**. After moving out `librecomp_gfx.dylib` and leaving the stamp in place, `ninja gtaiv_bundle` reported no work and `codesign --verify --strict` failed. Moving the stamp aside triggered a successful repair with the expected library UUID.

Declare the executable, plist, expected libraries, signature manifest and optional icon when present as [outputs or byproducts](https://cmake.org/cmake/help/latest/command/add_custom_command.html). Stage and verify before [replacing the installed app](../install.sh#L71-L85). Check missing and corrupted members separately. The repair also signed all 21 libraries. [The script](../macos/refresh_bundle.sh#L12-L35) compares build artifacts to copies that it signs. Compare source digests against a manifest and verify staged outputs. Require a single changed library to refresh just that library and the outer signature, followed by a no-op build.

### Make changed training data force recompilation

[Retraining](../tools/pgo.sh#L63-L82) overwrites the same profile in the same build tree. Both [native](../CMakeLists.txt#L79-L94) and [lifted](../vendor/x86recomp/CMakeLists.txt#L525-L536) compiler options retain the same path. In a one-source Apple Clang 21 ThinLTO fixture, `llvm-profdata` confirmed maximum counts of 11 then 31. The profile was missing from Ninja's dependency list. The second build did no work and kept the old object. Touching the source changed the object.

Use the merged profile digest in its filename and pass it to both sets of flags. Test that identical data reuses objects and changed data rebuilds both kinds. Surface stale-profile warnings and check the recorded compiler and manifest metadata.

Also require a workload completion marker and a successful [counter write](../src/main.cpp#L418-L428). The [training script](../tools/pgo.sh#L19-L70) accepts timeout status 124 and can run without a route file. Its default route was absent here. A sleeping instrumented fixture timed out with a zero-byte profile that the existing count check correctly rejected. In normal non-PGO runs I observed `WM_CLOSE` and `ExitProcess(0)` after requesting termination. A timeout alone cannot establish which workload ran or whether counters were saved. Use an orderly exit after a verified route and reserve the deadline for recovery. I did not run a full game PGO cycle.

### Retain unaffected Builder objects

[Builder packages implementation files under include](../builder/make_builder.sh#L70-L82). [One key](../builder/Sources/Engine.swift#L497-L523) covers the tree, sources and recipe. A miss [clears objects and ThinLTO state](../builder/Sources/BuildCache.swift#L119-L145). A fixture using the real Swift cache helper and runtime changes from `4fdde72` to `2241b71` retained the lift and native stages but discarded **322 of 322 dummy objects**. Changing only `metal_device.mm` also invalidated compilation.

In the existing Ninja kit, only [the launcher](../src/launcher_mac.mm#L47) among 322 game objects listed any of the three changed files as a dependency. Swift precompiled-header dependencies can differ. Record per-source arguments and transitive dependencies, track the precompiled header separately and invalidate conservatively on toolchain changes or missing records. Test implementation-only and shared-header edits independently.

## Earlier improvements verified on this pin

- **Dispatch.** I loaded [the real compact table](../vendor/x86recomp/src/runtime/dispatch_table.h#L29-L91) with distinct pointer identifiers for 49,903 generated addresses, 4,746 unaligned. All [9,869,818 byte offsets](../symbols/gtaiv/pe_info.txt#L5) agreed with the dense reference, including holes. Both out-of-range checks also passed. The payload fell from 78,958,544 to 5,197,056 bytes, saving 70.34 MiB. This counts table storage only. No identifier was called.
- **Guest memory.** I compiled [allocator](../vendor/x86recomp/src/runtime/guest_alloc.cpp#L99-L122) and [memory](../vendor/x86recomp/src/runtime/guest_memory.cpp#L96-L145) sources at `e4f103c` and `2241b71` with `-O3 -mcpu=apple-m1`. For a 16 MiB range, median commit / decommit went from 1,485 / 2,486 µs to 6.0 / 5.1 µs. For 256 MiB, 19,453 / 29,315 µs became 45.7 / 32.6 µs. Each size used 24 samples per revision in alternating order, with one warm-up per process. The aligned read/write ranges started at 1 MiB in a 1 GiB arena. The decommit timer includes checking both endpoints. No guest bytes were touched, so this excludes page faults on first use.
- **Tests.** All 121 distinct registered checks passed across two invocations. These included [post-stall pacing](../tests/main_pacer_test.cpp#L118-L162), dispatch, allocation and denoising. I ran 120 with the game directory available and three test workers, then `game_exe_start` after linking. The 11 standalone Python benchmark-report tests also passed with the older fixtures. The first CTest invocation overlapped compilation. Its duration is unsuitable as a test-speed baseline.

## The December 19 runtime change, measured (December 23)

The runtime commit `e2c0ead` was in daily use before it was measured. With the settings used for play (ray tracing off, MetalFX at 58%, 60 fps limit, low latency) it does not make launching faster. It also had one bug that matters for play: with achievements on, two threads drew the achievement message at the same time.

### Method

- Three builds of the same game: the runtime before the commit (`2241b71`), with it (`e2c0ead`), and with the fixes made on December 23.
- Settings: `RECOMP_UPSCALER=metalfx RECOMP_RENDER_SCALE=0.58 GTAIV_RT=off GTAIV_FPS_LIMIT=60 RECOMP_LOW_LATENCY=1 GTAIV_LOW_LATENCY=1`, achievements on. The window was hidden and vsync off.
- Fresh: the first launch of a copy with its own bundle ID and an empty home folder, so that neither the game nor macOS had compiled shaders. Reused: the next launch of the same copy.
- The builds took turns, and the order was reversed from round to round. Launches ran one at a time, but the Mac was in use.
- The game's own quality settings file was byte-identical in every copy.
- Time frozen is the sum of what each pause lasted beyond 0.1 s, up to about 20 s after the scene was loaded. The benchmark's own scene load is left out.

### Launching

Median of three launches, range in parentheses:

| Launch | Measure | Before | With the commit | With the fixes |
|---|---|---:|---:|---:|
| Fresh | First scene after launch | 20.2 s (19.5-24.4) | 22.9 s (21.9-24.8) | 22.7 s (22.3-23.6) |
| Fresh | Time frozen | 10.3 s (10.2-11.9) | 13.1 s (12.7-14.8) | 11.9 s (11.8-15.3) |
| Fresh | Longest pause | 3.4 s (3.3-3.6) | 4.2 s (3.8-4.6) | 3.7 s (3.7-4.3) |
| Fresh | Pauses over one second | 4 in each | 4 in each | 4 in each |
| Reused | First scene after launch | 12.0 s (10.9-14.8) | 11.5 s (11.4-14.4) | 12.0 s (11.5-12.3) |
| Reused | Time frozen | 0.14 s (0.12-0.17) | 0.12 s (0.00-0.30) | 0.12 s (0.02-0.12) |
| Reused | Longest pause | 0.22 s (0.19-0.23) | 0.19 s (0.10-0.25) | 0.20 s (0.12-0.22) |

The commit does not meet the test this document set for changing a default: time to the first scene, time frozen, number of long pauses and longest pause should improve. On reused caches nothing changed beyond the spread. On fresh caches it froze longer in every round, but the load on the Mac was not the same from launch to launch (twice about 30 with the commit, once 46 and twice under 10 before it), so this does not prove that the commit is the cause.

### Each part

| Part | What was found | Verdict |
|---|---|---|
| Leaving out empty frames | At a 60 fps limit there are only about 125 empty frames in a launch. The commit left out 114 of them over 1.9 s and slept a few milliseconds in all. To do so it asked for the achievement message on a second thread. | Change: pace the frames, do not leave them out |
| Shader order file | With these settings none of the shaders waiting at the first frame were in the file (0 of 600 fresh, 0 of 446 reused): shaders used before are already queued by their pipeline recipes. With ray tracing on it was 26 of 470. The file grew by about 4 KB per launch and was never shortened. | Remove, or keep it bounded |
| Plain fallback for ray-traced shaders | Seen once from start to end: 0.16 s for the plain shader instead of a 2.3 s compile. The plain version then stayed in place for draws without an alpha test. Not used with ray tracing off. | Keep, with the fix |
| Urgent shader lane | All 16 fallbacks found their shader already in the normal queue, so the lane was never used. Not used with ray tracing off. | Change |
| Preparing the denoiser off the frame | Read only. One left over after the denoiser went off was kept until exit. Not used with ray tracing off. | Keep, with the fix |

### The achievement message

The message's pixels are valid until the next request for them, so only one thread may ask. The commit added a second one, the thread that presents, on every frame.

| Test | Before the commit, and fixed | With the commit |
|---|---|---|
| 30 frames through the Metal device: requests from the presenting thread | 0 | 30 |
| Address sanitizer, window and back buffer of different sizes | No report | Double free |
| Thread sanitizer, same and different sizes | No report | Data races |
| 64 messages without a sanitizer: pixels freed while being copied | Not run | 19 times |

The upstream runtime has one caller only and is not affected. The port needs no change.

### What this does not show

- Whole launches with ray tracing on were not compared, nor were the switches for each part or the pauses when dynamic resolution changes size. The verdicts for those parts come from the code and from two launches of a build that logs what they do.
- Energy was not compared for an uncapped frame rate, where a loading screen can send tens of thousands of empty frames.
- The freed pixels were shown in a test program that calls the port's own code, not in the game: a hidden window does not draw the message.
- The five hang reports from play (December 20-22) were not reproduced with these settings: no report in 18 launches, and the longest pause was 4.6 s, below the 5 s that writes one. Two reports of the same kind appeared in a fresh launch with ray tracing on. The main thread waited at the same place while the render thread made the denoiser (first report) and compiled a shader (second report), and the game went on both times. That fits the known wait at the first scene. The exact stack from play, with the render thread waiting for a frame slot, did not appear.

## Reproduction and limits

I used the revisions in the heading, cached dependency sources, Apple Clang 21, CMake, Ninja, `GTAIV_TESTS=ON` and RelWithDebInfo with `-O2 -g0`, assertions enabled, ThinLTO, host SSE, `apple-m1` and no PGO. [Lifting](../tools/lift.sh) the supported game executable regenerated 427 native includes matching the existing copies. No game assets or saves are needed for the small synthetic tests.

For gameplay use [the previous isolated launch example](optimization-audit.md#reproduce-the-measurements) with a separate app ID, temporary home, fresh data directory per run and the same copied IV save in `SGTA405`. Add `GTAIV_MODS=0 RECOMP_SKIP_CLEARED_DEPTH_COPY=1 RECOMP_DEPTH_ONLY_CLEAR=1`. The 1920×1080 street used `GTAIV_BENCH=-421.9,1494,18.9,90,13,1`. For denoising select `RECOMP_UPSCALER=taa RECOMP_RENDER_SCALE=0.58 GTAIV_RT=reflections GTAIV_RT_DENOISE=1`. The dynamic runs added `RECOMP_DRS_TARGET_FPS=120`. For the ordinary MetalFX pipeline-log example I used that same target, `RECOMP_UPSCALER=metalfx RECOMP_RENDER_SCALE=0.67` and RT off.

The harness polled markers every 50 ms and requested exit one second after placement for loading tests, or 19 seconds after the last of loading-screen dismissal, first scene and placement for the four shader-mask comparisons. The two scheduling comparisons used 30 seconds after the same markers. I used the final 12 logged seconds of `p` rows, sorted each metric and took index `floor((N-1) × quantile + 0.5)`, counting from zero. I summed like-named `q` times by serial. All 3,208 comparison frames had mask and denoiser measurements, with no reported drops. Frame logging [enables GPU sampling](../vendor/x86recomp/src/runtime/gfx/metal_device.mm#L943-L955) even with aggregate counters off.

The 19 hidden, muted, VSync-off launches on one Mac included warm-up runs and diagnostic builds. Eighteen exited normally. The first instrumented shader capture required a forced stop during shutdown. Within each app ID the cache warmed progressively. The results describe recorded Present intervals. Display cadence, image quality during gameplay, mobile performance, sustained thermals and audio deadlines remain untested here.
