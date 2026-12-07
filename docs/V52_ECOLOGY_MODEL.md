# V5.2 ecology model (parallel feature)

This component consumes normalized environmental inputs from the weather/environment
renderer being developed separately. It does not duplicate weather fetching, wind,
wetness, puddle rendering, asset loading, or the existing pet route engine.

## Behavior

- Butterflies: warm daylight, dry, little wind.
- Dragonflies: warm daylight and wet courtyard after rain, low wind.
- Fireflies: warm night, light wind, more with some moisture.
- Snails: moist ground, light/moderate rain; retreat in thunder, heavy rain,
  strong wind or frost.
- Existing pets: outdoor / seek cover / prefer indoors advice only. Escalation
  immediate, return to calmer behavior after five seconds. Do not teleport or
  replace existing routes. A pet controller should choose a safe existing perch.

These are artistic policy thresholds, not species biology or exact meteorology.
No assumption that a permanent pond exists. The renderer may use a damp flowerbed
or rain puddle when placing dragonflies/snails. Unknown weather uses neutral
defaults; caller can supply a cached or manual effective environment instead.

## Integration

Add lw_ecology to the consuming UI component's requirements and include the
source in host builds if needed. Keep one lw_ecology_t per world, initialize once,
and call lw_ecology_step with elapsed whole seconds. Do not initialize on every
page open. Input rain/wind/wetness in 0..1000 and temperature in 0.1 C; normalize
the environment model's own units before calling. Read present as a budget for
each species; create at most that many visual actors, using phase_seed for stable
placement/phase variation. Reuse existing firefly visuals rather than creating
two competing firefly layers. Avoid creating actors off-screen; spawn/fade at
safe anchors when their budgets change. Cap sprite and render budgets separately.
No LVGL or asset work belongs in this pure model.

Only new paths are introduced, so this branch can be merged alongside the
V5.2 weather art/renderer without overwriting its source. No firmware boot/UI
integration, sprite generation or board flash is included. Run
`LW_SANITIZE=1 bash tools/run_ecology_tests.sh` locally or see Ecology model CI.
