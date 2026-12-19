# Performance baseline — pure core (partial P14)

Status: **partial**. This is what could be measured without the pinned toolchain. It covers the
modules that need neither Qt nor a socket. Everything that needs the application — listener,
workers, event path, Qt models, idle CPU, resident set — is still unmeasured and is listed in
§7 so it does not get forgotten.

Measured 2026-12-19 on branch `arena/19aa528f-9ns` at `0d01334`, with **GCC 12.2.0, `-std=c++23
-O2`, Linux x86-64**. The repository pins GCC 16.2.x for shipping builds; see §1 for what that
does and does not change about these numbers.

---

## 1. What these numbers are, and are not

**Are:** CPU time and heap traffic per operation for the wire codec, cache-key construction, the
reply cache and rule matching, measured with two independent counters (wall clock over many
iterations, and a global allocation counter replaced in that binary only).

**Are not:** application latency or throughput. There is no socket, no scheduler, no Qt event loop
and no thread contention here. A running resolver adds the listener, four worker threads, the queue,
the event path and Qt on top, so real per-query cost is higher.

**Compiler difference:** GCC 12.2 versus the pinned 16.2 will move these numbers by some percent,
and the C++ standard mode here is C++23 rather than the pinned C++26. Treat every figure as an
order-of-magnitude and a *relative* baseline — the deltas between before and after are measured with
the same compiler, which is what makes them usable.

Reproduce:

```bash
scripts/perf/run-pure-core.sh            # the tables below
scripts/perf/run-matchpattern-oracle.sh  # the equivalence proof in §5
```

Both scripts build into `build/perf/` and never write into the tree. They need only `g++`, `curl`
and `tar`; the nlohmann-json single header is fetched once into the build directory if the system
does not provide one.

---

## 2. Wire encode and decode

| operation | ns/op | allocs/op | bytes/op |
|---|---:|---:|---:|
| `makeQuery` (A, 29 bytes) | 114.7 | 3.00 | 84 |
| `parseQuery` | 32.6 | 0.00 | 0 |
| `parseQuery` with EDNS OPT | 32.0 | 0.00 | 0 |
| `queryContext` (flags + OPT hash) | 6.6 | 0.00 | 0 |

`parseQuery` is already allocation-free and cheap. `makeQuery` costs three allocations — one for the
vector, and two because the name is assembled through intermediate strings. On the query path this
runs once per upstream exchange (id rewrite and re-encode), not once per client query.

---

## 3. Message parse — two allocations per record

| operation | ns/op | allocs/op | bytes/op |
|---|---:|---:|---:|
| `parseMessage`, 1 A answer (49 B) | 341 | 2 | 8 |
| `parseMessage`, 8 A answers (161 B) | 2,083 | 16 | 65 |
| `parseMessage`, 32 A answers (545 B) | 8,521 | 64 | 262 |

Allocations scale linearly with record count: each record materialises a `std::string` name and a
`dns::Bytes` rdata. A 32-answer reply therefore costs 64 heap operations before any policy decision
is made.

This matters more than the microsecond suggests, because `parseMessage` is reached from **three**
places per query: reply validation, cache storage, and DNSSEC provenance re-evaluation.

**Implication for P19:** the plan's claim that parsing materialises a string per record is now a
number, not a suspicion. The zero-copy view parsing in P19 targets exactly these 64 allocations.

---

## 4. Cache — a hit costs 15 allocations and 872 bytes

| operation | ns/op | allocs/op | bytes/op |
|---|---:|---:|---:|
| `cacheKey` (concat + context hash) | 565 | 5 | 757 |
| `cache put` (replace existing key) | 1,534 | 15 | 872 |
| `cache get` (**hit**, 4-answer reply) | 1,512 | 15 | 872 |
| cache fill to 4,096 entries (total) | — | 82,276 | 1,653,084 B |

Three findings:

1. **The key alone costs 5 allocations and 757 bytes** — half the byte cost of a whole cache hit. It
   is a concatenated string, rebuilt per query, then hashed again.
2. **A cache hit is not cheap**: 1.5 µs and 15 allocations, because serving a hit re-parses the
   stored reply to re-evaluate DNSSEC provenance (expiring RRSIGs) and then copies the answer out.
   A "cache hit" is supposed to be the cheapest path in the system.
3. **Memory:** 4,096 entries with 4-answer replies (161 B each) occupy **1.65 MB — about 403 bytes
   per entry**, roughly 2.5× the payload, because the key is stored twice (map key plus the
   insertion-order deque) and every node carries container overhead.

**Implication for P20:** all three of the plan's cache targets (sharded hit path, single key copy,
byte-capped footprint) are justified by measurement. The 403 B/entry figure is the number the P17
census needs.

---

## 5. Rule matching — a miss is O(rules) with two allocations per wildcard

Before the change described here:

| operation | ns/op | allocs/op | bytes/op |
|---|---:|---:|---:|
| `find` hit (10 rules) | 183.7 | 4 | 73 |
| `find` miss (10 rules) | 367.2 | 8 | 155 |
| `find` hit (1,000 rules) | 185.1 | 4 | 73 |
| `find` miss (1,000 rules) | 22,511 | 502 | 10,238 |
| `find` hit (10,000 rules) | 183.7 | 4 | 73 |
| `find` miss (**10,000 rules**) | **245,253** | **5,002** | **106,988** |

A query that matches no rule walks every rule, and every `*.` wildcard rule allocated two
`std::string` temporaries on the way (`pattern.substr(1)` and `pattern.substr(2)`). With a 10k-rule
blocklist that is **245 µs of CPU and 107 KB of heap per unmatched query**, on the resolver threads.

### The change that was made

`Rules::matchPattern` now compares `std::string_view`s instead of building those two temporaries;
the now-unused `endsWith` helper was deleted. Nothing else in the matcher changed — same evaluation
order, same first-match rule, same wildcards, same hosts-file path.

After:

| operation | ns/op | allocs/op | bytes/op | Δ time | Δ allocs |
|---|---:|---:|---:|---:|---:|
| `find` hit (10 rules) | 122.2 | 2 | 36 | −33% | 4 → 2 |
| `find` miss (10 rules) | 168.4 | 2 | 44 | −54% | 8 → 2 |
| `find` hit (1,000 rules) | 123.2 | 2 | 36 | −33% | 4 → 2 |
| `find` miss (1,000 rules) | 5,441 | 2 | 44 | −76% | 502 → 2 |
| `find` hit (10,000 rules) | 120.2 | 2 | 36 | −35% | 4 → 2 |
| `find` miss (10,000 rules) | 136,872 | 2 | 44 | −44% | **5,002 → 2** |

### Why this is safe to keep

- The wildcard branch compares the same bytes: `view.compare(pos, count, view)` against the tail is
  exactly `endsWith(text, suffix)`, and the `size()` guard is unchanged, so no index can underflow.
- **Differential oracle:** `tools/perf/matchpattern_oracle.cpp` keeps the previous implementation
  verbatim and compares 620,604 inputs — fixed edge cases (`""`, `"*"`, `"*."`, `"**"`, `"*.*"`,
  upper case, trailing dots), every suffix of 20,000 generated domain names, 400,000 random pairs,
  and the shapes around the two-character guard. **0 mismatches.** Run it with
  `scripts/perf/run-matchpattern-oracle.sh`.
- Compiled with `-Wall -Wextra`: no new warnings; the unused helper was removed rather than left as
  dead code.

### What this does **not** fix

The scan is still linear in rule count, so a 10k-rule miss is still 137 µs — the allocation storm is
gone, the algorithmic cost is not. P23's compiled matcher (reversed-label suffix structure, exact-name
set, type bitset, lock-free snapshot) is still required; it now starts from a clean baseline instead
of one where every measurement was dominated by `malloc`.

---

## 6. Configuration-time cost

| operation | time | allocs | retained |
|---|---:|---:|---:|
| `Rules` construction, 10,000 rules | 4.29 ms | 60,001 | 5.7 MB |

Startup cost is acceptable, retained memory is not: 5.7 MB for 10k rules is ~570 bytes per rule,
before any hosts-file sets are loaded. P23 must state the snapshot's bytes per rule and fit the P17
budget; P17 must account for this figure.

---

## 7. Still unmeasured (needs the application build)

Everything below requires Qt and a socket, so it remains blocked by the toolchain gate in
`execution-log.md`:

| P14 requirement | Why it needs the app |
|---|---|
| Idle CPU and wakeups/second, app and daemon | Qt event loop, timers, service poll |
| Per-query CPU on the four paths | listener, worker queue, event sink |
| Saturated throughput and p99 latency | four workers, socket syscalls |
| Resident set at 0/10k/100k/1M queries | Qt widget tree, models, cache, log |
| 5,000-row query-log footprint | `QueryLogModel`, `QString` copies |
| Cache footprint at 4,096 entries *in the app* | includes DNSSEC state and Qt allocator |
| 24-hour growth | requires a running resolver |
| Forward-proxy cost at 128 clients | thread-per-client design |

The pure-core half of the census is done; the application half is the reason the environment is the
blocking item, not the analysis.

---

## 8. Reviewer checklist for this file

1. Re-run `scripts/perf/run-pure-core.sh` and confirm the same order of magnitude on your host.
2. Confirm the oracle still passes after any edit to `matchPattern`.
3. Do not quote these numbers as application latency. §1 says why, and someone will eventually try.
4. When the pinned toolchain is available, move these rows into the real P14 harness and replace
   this file's tables rather than appending a second set; two baselines is how measurements rot.
