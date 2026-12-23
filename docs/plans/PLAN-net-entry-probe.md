# PLAN-net-entry-probe: measure the entry coder's contexts and cut the training data

Status: ready
Branch: feature/netcode-review
Pair: none. This is a brief for the `prober`; no coder, tester or reviewer reads it. The orchestrator deletes it once its results stand in `PLAN-net-entry-coder.md`.
Backlog source: none; first step of piece NR-6 of `docs/plans/PLAN-RUNWAY-netcode-review.md`.

Probe id: `net-entry-coder-1`. Output directory: `/ai/unbound/probes/net-entry-coder-1/`.

## Question

1. Does the coder of `PLAN-net-entry-coder.md`, with its small set of contexts, reach the size of the report's prototype?
2. The two training files ("corpora") that plan commits. Recordings are not in git, and a build reads only recordings of its own version. The report's recordings can only be read by a build of their day, so they are cut into a neutral format once, here.

## Where and when

- Worktree at commit `e553d1e7d` (snapshot version 86), not at `HEAD`. The report built its probes there. The agent record has the same fields there and at `a079d1267`: `sync/serialization.cpp` differs only in the explosion record.
- Only after the orchestrator says the machine is free. It is the only Bazel server while it runs. Copy the branch worktree's `.bazelrc.local` in first.
- Expected time: the build dominates; then about 1 minute of C++ and a few minutes of Python.

## Files

1. Apply `/ai/unbound/probes/netcode-review-1/replay-build-e553d1e7d.patch`. Keep only its `net_probe` target; delete `pred_probe` and `base_probe`.
2. Copy `net_probe.cpp` from `/ai/unbound/probes/netcode-review-1/` to `src/unbound/replay/`.
3. Add to `src/unbound/replay/BUILD.bazel`:

```python
cc_binary(
    name = "corpus_probe",
    srcs = ["corpus_probe.cpp"],
    deps = [
        ":codec",
        ":playback",
        "//src/unbound/sync:serialization",
        "//src/unbound/sync:snapshot_records",
        "//src/unbound/sync:varint",
        "//unbound/common:units",
    ],
)
```

4. `src/unbound/replay/corpus_probe.cpp`:

```cpp
// throwaway probe: FILE OUT start_s dur_s -> agent corpus, one frame per 50 ms
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/common/units.hpp"
using namespace unbound;
constexpr std::size_t k_n = 126;
static std::vector<std::string> names() {
    std::vector<std::string> n;
    auto one = [&](char const* s) { n.push_back(s); };
    auto many = [&](std::string const& s, int c) { for (int i = 0; i < c; ++i) n.push_back(s + "_" + std::to_string(i)); };
    auto axes = [&](std::string const& s) { for (char const* a : {"_x", "_y", "_z"}) n.push_back(s + a); };
    for (auto s : {"form", "agent_id", "shots", "suit", "team"}) one(s);
    many("loadout", 6);
    axes("position"); axes("prev_position"); axes("velocity");
    one("grounded"); axes("ski_normal"); one("ski_lock_drain"); one("jet_drain");
    one("jetting"); axes("jet_dir"); one("skiing"); axes("ski_heading");
    for (auto s : {"ski_locked", "attach_work", "jump_cooldown", "energy", "armor", "shield", "has_last_damage", "last_damage",
                   "spawn_hold", "overcharge", "hold_until_release", "current_slot", "has_switched_at", "switched_at"}) one(s);
    many("cooldown", 6); many("magazine", 6); many("reload", 6);
    for (auto s : {"spin", "arm_charge", "arm_cooldown", "arm_item", "arm_weapon", "items_ready", "arm_refill",
                   "grapple_phase", "grapple_target", "grapple_target_id", "grapple_length"}) one(s);
    axes("grapple_anchor"); axes("hook_velocity"); one("grapple_remaining"); one("pivot_count");
    for (std::string p : {"pivot0", "pivot1"}) {
        for (auto s : {"_kind", "_structure", "_feature", "_winding", "_wrapped"}) n.push_back(p + s);
        axes(p + "_far"); axes(p + "_owner");
    }
    for (auto s : {"melee_swing", "melee_cooldown", "swing_yaw", "swing_pitch", "melee_deployed", "has_deployed_at", "deployed_at",
                   "view_yaw", "view_pitch", "has_aim"}) one(s);
    axes("aim");
    for (auto s : {"laser_on", "held", "guided", "laser_warmup", "has_laser_mark", "laser_mark"}) one(s);
    return n;
}
static std::int64_t fv(std::vector<std::byte> const& b, WireField f) {
    std::uint64_t v = 0;
    for (unsigned i = 0; i < f.width; ++i) v |= std::uint64_t(std::to_integer<unsigned>(b[f.offset + i])) << (8 * i);
    if (f.width < 8 && (v >> (8 * f.width - 1))) v |= ~std::uint64_t{0} << (8 * f.width);
    return (std::int64_t)v;
}
static std::vector<std::int64_t> image(std::vector<std::byte> const& b, AgentRecordLayout const& l) {
    std::vector<std::int64_t> o;
    std::size_t at = 0;
    auto take = [&](int n) { while (n-- > 0) o.push_back(fv(b, l.fields.at(at++))); };
    auto skip = [&](int n) { o.insert(o.end(), (std::size_t)n, 0); };
    auto opt = [&](int n) { take(1); if (o.back() != 0) take(n); else skip(n); };
    take(11 + 9 + 17 + 3); opt(1); take(3); take(1); opt(1); take(19 + 6 + 12);
    int const pivots = (int)o.back();
    take(11 * pivots); skip(11 * (2 - pivots));
    take(5); opt(1); take(2); opt(3); take(4); opt(1);
    if (at != l.fields.size() || o.size() != k_n) { std::printf("LAYOUT MISMATCH %zu/%zu -> %zu\n", at, l.fields.size(), o.size()); std::exit(1); }
    return o;
}
int main(int, char** argv) {
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<char> raw{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(raw.size());
    std::memcpy(bytes.data(), raw.data(), raw.size());
    replay::ReplayReader reader(replay::decodeReplay(bytes));
    std::string text = "unbound agent corpus 1\n";
    auto const n = names();
    if (n.size() != k_n) { std::printf("NAMES %zu\n", n.size()); return 1; }
    for (std::size_t i = 0; i < n.size(); ++i) text += n[i] + (i + 1 == n.size() ? "\n" : " ");
    std::vector<std::byte> out;
    for (char c : text) out.push_back(std::byte(c));
    auto const sec = SnapshotSections::k_full | SnapshotSections::k_loadouts | SnapshotSections::k_per_viewer | SnapshotSections::k_expiry_ticks;
    std::int64_t const from = toNanos(reader.start()) + (std::int64_t)(atof(argv[3]) * 1e9);
    std::int64_t const to = std::min(toNanos(reader.end()), from + (std::int64_t)(atof(argv[4]) * 1e9));
    std::map<std::uint64_t, std::vector<std::int64_t>> last;
    std::size_t frames = 0, records = 0;
    for (std::int64_t t = from; t <= to; t += 50'000'000) {
        WorldState const w = reader.worldAt(fromNanos(t));
        appendVarint(out, (std::uint64_t)toNanos(w.tick));
        appendVarint(out, w.agents.size());
        ++frames;
        for (auto const& a : w.agents) {
            auto const r = ownerAgentRecord(w, sec, a.spawn.agent_id);
            auto const l = agentRecordLayout(sec, r->bytes);
            if (!l) { std::printf("NO LAYOUT\n"); return 1; }
            auto const v = image(r->bytes, *l);
            auto& p = last.try_emplace(r->key, std::vector<std::int64_t>(k_n, 0)).first->second;
            appendVarint(out, r->key);
            ++records;
            for (std::size_t i = 0; i < k_n;) {
                std::size_t run = 0;
                while (i + run < k_n && v[i + run] == p[i + run]) ++run;
                appendVarint(out, run);
                i += run;
                if (i < k_n) { appendZigzagVarint(out, (std::int64_t)((std::uint64_t)v[i] - (std::uint64_t)p[i])); ++i; }
            }
            p = v;
        }
    }
    std::ofstream(argv[2], std::ios::binary).write(reinterpret_cast<char const*>(out.data()), (std::streamsize)out.size());
    std::printf("corpus: %zu frames, %zu records, %zu bytes\n", frames, records, out.size());
}
```

5. `model.py`, next to the output files:

```python
import sys, math
from collections import defaultdict
HALF, THIRD = 5_000_000, 1_666_667
FINE = '--fine' in sys.argv
files = [a for a in sys.argv[1:] if not a.startswith('--')]

def load(path):
    d = open(path, 'rb').read(); a = d.index(b'\n') + 1; b = d.index(b'\n', a)
    names = d[a:b].decode().split(' '); p = b + 1; k = len(names)
    def uv():
        nonlocal p
        v = s = 0
        while True:
            c = d[p]; p += 1; v |= (c & 127) << s; s += 7
            if c < 128: return v
    frames, last = [], {}
    while p < len(d):
        tick = uv(); agents = {}
        for _ in range(uv()):
            i = uv(); v = list(last.get(i, [0] * k)); q = 0
            while q < k:
                q += uv()
                if q < k:
                    z = uv(); x = (v[q] + ((z >> 1) ^ -(z & 1))) & (2**64 - 1)
                    v[q] = x - 2**64 if x >> 63 else x; q += 1
            last[i] = v; agents[i] = dict(zip(names, v))
        frames.append((tick, agents))
    return frames

class Model:
    def __init__(self):
        self.n = defaultdict(lambda: [0, 0]); self.f = defaultdict(lambda: [0, 0])
        self.p = {}; self.train = True; self.cost = 0.0; self.by = defaultdict(float)
    def bit(self, key, i, v):
        v = 1 if v else 0
        if self.train: self.n[key, i][v] += 1; self.f[key[0], i][v] += 1; return
        if (key, i) not in self.p:
            a0, a1 = (63, 1) if i == 0 else (1, 1)
            F = self.f.get((key[0], i), [0, 0]); n = self.n.get((key, i), [0, 0])
            q = 4096 * (F[0] + a0) // (F[0] + F[1] + a0 + a1); lo = 64 if key[0] == 'same' else 4
            self.p[key, i] = min(4096 - lo, max(lo, (4096 * n[0] + 16 * q) // (n[0] + n[1] + 16)))
        p = self.p[key, i]; c = -math.log2((4096 - p if v else p) / 4096); self.cost += c; self.by[key[0]] += c
    def raw(self, key, k): self.cost += k; self.by[key[0]] += k
    def tree(self, key, leaf):
        i = 1
        for s in (3, 2, 1, 0): b = leaf >> s & 1; self.bit(key, i, b); i = 2 * i + b
    def num(self, key, d):
        z = d << 1 if d >= 0 else (-d << 1) - 1
        self.bit(key, 0, z != 0)
        if z == 0: return 0
        L = z.bit_length(); self.tree(key, min(L - 1, 15)); self.raw(key, L - 1 if L <= 15 else L + 5)
        return min(L, 16)
    def timed(self, key, same, v, ref):
        self.bit(key, 0, not same)
        if same: return
        q, ph = divmod(v, HALF); L = (q + 1).bit_length()
        if v < 0 or L > 15: self.tree(key, 15); self.raw(key, 64); return
        self.tree(key, L - 1); self.raw(key, L - 1); self.bit(('phase', 0), 0, ph != 0)
        if ph:
            self.bit(('phase', 1), 0, ph != ref)
            if ph != ref: self.raw(('phase',), 23)

def bucket(k):
    if FINE: return min(k, 15)
    return 0 if k == 0 else min(7, max(1, k // 2))
def trunc(a, b): q = abs(a) // b; return q if a >= 0 else -q
AX = ('_x', '_y', '_z')

def walk(m, B, T, bt, tt):
    same = B == T
    m.bit(('same',), 0, not same)
    if same: return
    el = max(tt - bt, 0); k = el // 10_000_000
    def left(f, kb, kt):
        vb = 0 if B[f] == 0 else (B[f] - bt) // kb
        return vb, 0 if T[f] == 0 else (T[f] - tt) // kt
    def gone(f, kb=1, kt=1): vb, vt = left(f, kb, kt); return vt == max(0, vb - el // kt)
    def count(key, f, kb=1, kt=1): vb, vt = left(f, kb, kt); m.timed(key, gone(f, kb, kt), vt, vb % HALF or THIRD)
    def stamp(key, f): m.timed(key, T[f] == B[f], tt - T[f], THIRD)
    def dur(key, f): m.timed(key, T[f] == B[f], T[f], B[f] % HALF or THIRD)
    def flag(f): m.bit((f, B[f]), 0, T[f] != B[f])
    def n(f, *c): return m.num((f,) + c, T[f] - B[f])
    mb = B['grounded'] | B['jetting'] << 1 | B['skiing'] << 2
    g, j, s = T['grounded'], T['jetting'], T['skiing']
    m.bit(('grounded', mb), 0, g); m.bit(('jetting', mb, g), 0, j); m.bit(('skiing', mb, g, j), 0, s)
    m.bit(('ski_locked', B['ski_locked'], s), 0, T['ski_locked'])
    mo = g | j << 1 | s << 2
    a = m.num(('vel_x', mo), T['velocity_x'] - B['velocity_x'])
    b = m.num(('vel_y', mo, bucket(a)), T['velocity_y'] - B['velocity_y'])
    m.num(('vel_z', mo, bucket(max(a, b))), T['velocity_z'] - B['velocity_z'])
    l = [a]
    for x in AX:
        q = trunc((k - 1) * B['velocity' + x] + (k + 1) * T['velocity' + x], 200) if k else 0
        l.append(m.num(('pos' + x, mo, bucket(max(l[1:]) if x == '_z' else l[-1])), T['position' + x] - B['position' + x] - q))
    for f, on, keep in (('ski_normal', 'skiing', 0), ('jet_dir', 'jetting', 0), ('ski_heading', 'skiing', 1)):
        st = 0 if not T[on] else 1 if B[on] else 2
        p = [B[f + x] if (T[on] or keep) else 0 for x in AX]; t = [T[f + x] for x in AX]
        a = m.num((f + '_x', st), t[0] - p[0]); b = m.num((f + '_y', st, bucket(a)), t[1] - p[1])
        pz = p[2]; moved = 1 if a or b else 0
        if moved:
            r = 10**8 - t[0]**2 - t[1]**2; r = math.isqrt(r) if r > 0 else 0
            if r >= 1000: pz = -r if p[2] < 0 else r
        m.num((f + '_z', st, moved), t[2] - pz)
    n('attach_work'); count(('jump_cooldown',), 'jump_cooldown'); n('energy', mo)
    flag('has_last_damage'); hurt = T['last_damage'] != B['last_damage']
    if T['has_last_damage']: stamp(('last_damage',), 'last_damage')
    n('armor', hurt); n('shield', hurt)
    count(('spawn_hold',), 'spawn_hold'); count(('overcharge',), 'overcharge'); n('shots')
    d = (T['view_yaw'] - B['view_yaw'] + 32768) % 65536 - 32768
    a = m.num(('view_yaw',), d); n('view_pitch', bucket(a))
    m.bit(('held_changed', mo == mb), 0, T['held'] != B['held'])
    if T['held'] != B['held']:
        for i in range(11): m.bit(('held', i), 0, (T['held'] ^ B['held']) >> i & 1)
    flag('laser_on'); flag('guided'); dur(('laser_warmup',), 'laser_warmup'); flag('has_laser_mark')
    if T['has_laser_mark']: n('laser_mark')
    def gate(name, changed, body, *c):
        m.bit((name,) + c, 0, changed)
        if changed: body()
    def differ(fs): return any(T[f] != B[f] for f in fs)
    ident = ['agent_id', 'suit', 'team']
    gate('g_identity', differ(ident + ['hold_until_release']), lambda: ([n(f) for f in ident], flag('hold_until_release')))
    cb, ct = B['current_slot'], T['current_slot']; rate = lambda c, i: 1 if i == c else 2
    mags = ['magazine_%d' % i for i in range(6)]
    def slots():
        n('current_slot'); flag('has_switched_at')
        if T['has_switched_at']: stamp(('switched_at',), 'switched_at')
        for i in range(6): m.num(('magazine', i == ct), T[mags[i]] - B[mags[i]])
        for i in range(6): count(('reload', i == ct), 'reload_%d' % i, rate(cb, i), rate(ct, i))
        dur(('spin',), 'spin')
    gate('g_slots', differ(mags + ['current_slot', 'has_switched_at', 'switched_at', 'spin'])
         or not all(gone('reload_%d' % i, rate(cb, i), rate(ct, i)) for i in range(6)), slots)
    for i in range(6): count(('cooldown', i == ct), 'cooldown_%d' % i, rate(cb, i), rate(ct, i))
    def arm():
        dur(('arm_charge',), 'arm_charge'); count(('arm_cooldown',), 'arm_cooldown')
        n('arm_item'); n('arm_weapon'); n('items_ready'); count(('arm_refill',), 'arm_refill')
    gate('g_arm', differ(['arm_charge', 'arm_item', 'arm_weapon', 'items_ready']) or not gone('arm_cooldown') or not gone('arm_refill'), arm)
    pv = [f for f in T if f.startswith('pivot') and f != 'pivot_count']
    gr = ['grapple_phase', 'grapple_target', 'grapple_target_id', 'grapple_length']
    an = ['grapple_anchor' + x for x in AX]; hv = ['hook_velocity' + x for x in AX]
    def grapple():
        for f in gr: n(f)
        for f in an: m.num(('grapple_anchor', f[-1] == 'x'), T[f] - B[f])
        for f in hv: m.num(('hook_velocity',), T[f] - B[f])
        count(('grapple_remaining',), 'grapple_remaining'); n('pivot_count')
        for f in pv:
            if int(f[5]) < T['pivot_count']:
                m.num(('pivot_wrapped' if 'wrapped' in f else 'pivot_point' if 'far' in f or 'owner' in f else 'pivot_meta',), T[f] - B[f])
    gate('g_grapple', differ(gr + an + hv + pv + ['pivot_count']) or not gone('grapple_remaining'), grapple, B['grapple_phase'] != 0)
    def melee():
        count(('melee_swing',), 'melee_swing'); count(('melee_cooldown',), 'melee_cooldown')
        n('swing_yaw'); n('swing_pitch'); flag('melee_deployed'); flag('has_deployed_at')
        if T['has_deployed_at']: stamp(('deployed_at',), 'deployed_at')
    gate('g_melee', differ(['swing_yaw', 'swing_pitch', 'melee_deployed', 'has_deployed_at', 'deployed_at'])
         or not gone('melee_swing') or not gone('melee_cooldown'), melee)

HIDE = {'form', 'ski_lock_drain', 'jet_drain', 'has_aim'} | {f + x for f in ('prev_position', 'aim') for x in AX} | {'loadout_%d' % i for i in range(6)}
def public(v): return {f: x for f, x in v.items() if f not in HIDE}
def pairs(frames, lag):
    for i in range(lag, len(frames)):
        bt, B = frames[i - lag]; tt, T = frames[i]
        if tt - bt != lag * 50_000_000: continue
        for a in T:
            if a in B: yield public(B[a]), public(T[a]), bt, tt
data = [load(f) for f in files]
def run(train, test):
    m = Model()
    for i in train:
        for lag in (2, 3, 4):
            for p in pairs(data[i], lag): walk(m, *p)
    m.train = False; m.by.clear(); total = cnt = 0
    for p in pairs(data[test], 3):
        m.cost = 0.0; walk(m, *p); cnt += 1
        total += 2 if p[0] == p[1] else 1 + math.ceil((m.cost + 0.56) / 8)
    print('train %s test %d: entries %d, %.2f B/entry' % (train, test, cnt, total / cnt))
    print('   ', ', '.join('%s %.2f' % (k, v / 8 / cnt) for k, v in sorted(m.by.items(), key=lambda x: -x[1])[:16]))
run([0], 1); run([1], 0); run([0, 1], 0); run([0, 1], 1)
```

## Commands

Recordings, all in `/ai/unbound/replays/`: U = `20261215-202700-ubd_drop-server-low.replay.ubd`, A = `20261215-204411-arx_novena_ta-server-low.replay.ubd`.
Window: start 300 s, length 120 s, for both. If a corpus has fewer than 8000 records, move that recording's start by +120 s until it does not, and say which start was used.

```sh
bazel build //src/unbound/replay:net_probe //src/unbound/replay:corpus_probe
net_probe U u.bin 300 120 3        ; net_probe A a.bin 300 120 3
corpus_probe U ubd_drop.agents.ubd 300 120 ; corpus_probe A arx_novena_ta.agents.ubd 300 120
python3 an.py u.bin a.bin 3 ; python3 an.py a.bin u.bin 3      # an.py copied from netcode-review-1
python3 model.py ubd_drop.agents.ubd arx_novena_ta.agents.ubd
python3 model.py ubd_drop.agents.ubd arx_novena_ta.agents.ubd --fine
```

`an.py X Y` trains on X and tests on Y.

## Sanity lines

- `an.py`: "with byte flush+key" divided by "current B/entry" is 0.518 on `ubd_drop` and 0.516 on `arx_novena_ta` in the report (18.32 / 35.33 and 14.80 / 28.71, `a1.txt` and `a2.txt`). Both must be within 0.03 of that. The report does not say which recordings and windows it used, so the sizes themselves may differ.
- Corpus records and `an.py` entries of one map differ by less than 3 %. (`an.py` leaves out entries whose set of fields changed, about 1 % in the report's runs.)
- Corpus records and the `entries` of `model.py`'s test on that map differ by less than 1 %. More means that recorded ticks are not 50 ms apart and `model.py` skipped pairs.
- No program prints LAYOUT MISMATCH, NAMES or NO LAYOUT.

If a line fails, no number goes into the plan; the planner gets the output.

## What comes back

- The two `an.py` totals, the eight `model.py` size lines with their field lines, the two `net_probe` lines "pub entry", the two corpus lines.
- The two corpus files, kept in the output directory. The coder copies them from there.

## Decision, fixed before the run

For each map, "current" is `net_probe`'s "pub entry": like `model.py` it counts every entry with a base, while `an.py` leaves some out.
r = (`model.py`, trained on the other map only) / current.

| Result | What follows |
|---|---|
| r at most 0.545 on both maps (the prototype's ratio plus 5 %) | `PLAN-net-entry-coder.md` stands. The orchestrator writes the four coarse sizes and the two "current" sizes into its table "Expected sizes". |
| not that, but `--fine` gives at most 0.545 on both | The coder takes 16 length buckets instead of 8 and `k_agent_model_max_bytes` = 32768 (that plan's Design allows both). The `--fine` sizes go into the table. |
| neither, but both at most 0.60 | 8 buckets. The plan's ratio criterion becomes the larger measured r plus 0.01. The runway's 25 KB/s estimate moves by the difference. |
| above 0.60 on a map | `RELAY BLOCKED`; the planner decides. |

A corpus above 1.5 MB: cut both to a 60 s window and run everything again; the 8000 records above then become 4000.
