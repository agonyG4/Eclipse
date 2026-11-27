# Unified shell resource measurement

`Shell/Session/tools/measure-shell-resources.sh` records a reproducible process-level
sample for the unified shell. It reports RSS, PSS, private clean/dirty memory,
thread count, file-descriptor count, CPU percentage over the requested sample
interval, and the observed number of shared Typhon shell connections.

Run it against a live shell process, for example:

```sh
Shell/Session/tools/measure-shell-resources.sh --pid "$ASTREA_SHELL_PID" \
    --interval 1 --repeat 5 --typhon-connections 1
```

The Typhon connection count is supplied from the runtime observation because a
generic Wayland file descriptor cannot distinguish the shared shell transport
from unrelated display connections. A valid M7-D run has one shared shell
connection, not one connection per Dock, Alt-Tab, or Spotlight surface.

Record the command, build profile, compositor setup, and all output when
comparing a future shell build. Historical resident-daemon measurements are
not available in this checkout, so this harness does not invent a baseline.

## Process-local allocator experiments

The shell supports opt-in allocator settings for controlled A/B runs. Keep the
same compositor, output, icon theme, applications, and interaction sequence.
Restart the shell between trials, wait for startup and idle retirement, then
record the resource sampler and `tools/stress-start-menu-memory.py`.

- Baseline: neither experimental variable set.
- Arena limit: `ASTREA_SHELL_MALLOC_ARENAS=2` (glibc only; set before shell startup).
- No THP: `ASTREA_SHELL_DISABLE_THP=1` (Linux process only; no sysctl changes).
- Alternative allocator (if installed): set `LD_PRELOAD=/usr/lib/libjemalloc.so.2`
  and `MALLOC_CONF=dirty_decay_ms:1000,muzzy_decay_ms:1000` in the shell's
  launch environment only. Do not combine allocator variants for the first run.

For glibc, an alternative to the shell arena setting is the standard
`MALLOC_ARENA_MAX=2` environment variable, which applies before main().
The settings are deliberately not defaults: smaller arenas can increase
allocator contention, and THP changes can affect latency. Compare PSS,
anonymous memory, CPU and frame latency before selecting a production policy.
