# 2026-12-24: the splash's test holds on a slow browser (GUI-54 A2)

- **What:** the splash part of `tools/labharness/gui3_browser_check.mjs` rewritten: it holds the splash's own timer where a press or
  hello must remove it, reads the timer cases as an order of timers in the page, adds a control for a splash that never hears the
  press, and takes `--splash N` to run alone with the CPU slowed N times. No page file changes.
- **Why:** the lead session's report of 2026-12-24: red on main at 96be35ad when the browser is slow, with no page fault.
- **Evidence, before:** main's own splash part, run alone: green at 1x, 5 red lines at 4x and at 10x. With the splash planted to ignore
  presses, at 1x, its reduced-motion case still passed.
- **Evidence, after:** green at 1x, 4x, 10x and 20x. Ten faults planted in copies of the page, each red: ignores a press (at 1x and
  10x), fades under reduced motion, a 5 s timer, a 1 s timer (at 10x), a press that reaches the page, hello ignored, hello always
  dismissing, art never painted, no splash.
- **Not verified:** the slowdown is Chrome's own CPU throttle, not a loaded machine. The plug-in's WebKit view is not run here.
- **Verify:** `./verify fast` (result and hash in the PR).
