# surya: is it worth reusing work between draws? (2026-12-12)

Source reading only. Nothing was built or run. Source: `work/m2v-src` at 6f8ac06 (metal2vulkan + vayu bridge patches; the live
bundle also has the capacity-only patch 9001). Profile shares are from the same day's `tsample` of backboardd's busiest thread
(`logs/tsample-120hz-report.txt`): percent of the samples that were running code.

## What one draw does today (`crates/metal2vulkan-runtime/src/render.rs`, `draw_resident`, line 5773; about 1600 lines)

| Step | Where | Share | Done again for every draw? |
|---|---|---|---|
| Checks, draw settings | `draw_resident`, `draw_settings` | 4.2 % + 1.7 % | yes |
| Settle the bind state | `settle_draw` (7615), `refresh_bind_state` (4285) | 8.2 % | yes: every stage table is refreshed and about 20 fields compared, several cloned |
| Build the draw's bytes and tables | `graphics::instantiate` (`metal2vulkan/src/bind/graphics.rs:3275`) | 5.0 % | yes: new `Vec`s for push constants, tables and each field |
| Make the bindings | `binding::bind` (`binding.rs:448`) | 3.7 % | yes: uploads byte tables into a new region, builds the descriptor writes |
| New descriptor set | `render.rs:6745`, `set_zero` + `write_sets` | (inside the above / driver) | yes: allocated and written each time there is a set 0 |
| Resource uses, hazard tracking, recording | `command_uses`, `Recording::record` (8162) | 7.5 % (record) | yes |

## What is already reused

- The bind shape, pipeline plan and variant: kept while no shape-relevant field changes (`live_bind.rs`, `LiveBind::shape`).
- Image views and sampler descriptions: `BindMemo` (`binding.rs:876`).
- Redundant Vulkan binds and push constants are skipped (`render/bound.rs`, used at `render.rs:7843`). But the descriptor set handle is new every
  draw, so the set is bound again every draw.

So the expensive *decisions* are cached; the per-draw *data* is rebuilt from scratch.

## What reuse could save

"If the draw binds exactly what the previous one bound, keep its bytes, regions and descriptor set; only issue the draw call."

- Upper bound, every draw a repeat: settle 8 % + instantiate 5 % + bind 4 %, plus part of record and of the driver: **about 25 to 30 % of the
  thread's CPU** (estimate). 39 ms CPU per frame would become roughly 28 ms.
- That needs settle to be skipped as well, which needs "nothing changed since the last draw" to be tracked in the binding setters, not found
  by comparing afterwards.
- GUESS: exact repeats are rare in a UI compositor, where each layer usually has its own texture, vertex offset or uniforms. Then the real
  saving is a fraction of the upper bound. **Not measured.**
- Even the upper bound does not reach 60 frames/s (needs under 16.7 ms CPU and GPU per frame; the GPU is at about 26 ms).

## Risk

The path handles hazard tracking, residency, render pass splits and many Metal corner cases. A wrongly reused binding shows as wrong
pixels or a lost device, and every attempt costs a bundle build plus an install on the phone.

## How to measure the repeat rate first (not built)

A counting-only patch in `draw_resident`: keep the previous draw's variant, `push_constants`, `descriptor_bytes`, bound resources and offsets
within the pass; count per 1000 draws how many match in full, and how many match except buffer offsets; print the counts. One bundle
build, one install, one scroll. `WorkCounts` (`work_counts.rs:631`) has device counters, but the bundle never reads them.

## Recommendation

Do not build the reuse. The best case is modest, the likely case is smaller, and the risk of visual bugs is real. Measure the repeat rate only
if a gain of this size would be worth it to the owner; go further only if more than about half of all draws repeat in full.
