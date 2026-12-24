"""Check the Rattle worker without the game.

CAMPAIGNS_DIGEST covers the campaigns for SEEDS, SCENES_DIGEST a built level of some of them, FIGHTS_DIGEST what
the enemies do in two of these levels, RUNS_DIGEST how a player gets from the entrance to the portal of two more,
TRIALS_DIGEST all challenges on two levels, and MATCHES_DIGEST two matches against bots. They come from builds that
were compared with the C++ code that the worker has replaced. Change them only on purpose: the same seed then gives
another campaign, or the same game goes on in another way.
"""
import collections
import hashlib
import heapq
import itertools
import math
import random
from pathlib import Path
import struct
import subprocess
import sys

HERE = Path(__file__).resolve().parent
BINARY = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent / "bin/Release/stahl_plan"
PROTOCOL = 14  # as in RattleLink.h
SEEDS = range(200)
CAMPAIGNS_DIGEST = "590fa57e5a52b4e8d39c0ce39456801769f38207d95df76dd185f1667ec52633"
SCENES_DIGEST = "026efa57bfe6cb1140f705a5b36c012389892da97da9d6c33f27070049bad89f"
FIGHTS = (0, 2), (2, 4)  # the seed and the level
FIGHTS_DIGEST = "234f895b9b0d772df46421bffe1e696a44f5fa01c8813de0439d13388c8d9dc9"
RUNS = (3, 2), (4, 7)
RUNS_DIGEST = "a4e53adbd51d4ed12fdbf9c04312994026d49930be7fb0f46293ced2d674bfd0"
TRIALS = (3, 0), (4, 7)
TRIALS_DIGEST = "99e3aa0d8771304e0bd14ced866eda652d891c6ed5429566bba833d63e1f67a0"
LEVELS, SHELLS, KEYCARD, SCRAG, FISH, RESERVOIR, STOREY = 9, 2, 14, 9, 12, 6, 10.4
MATCHES = (0, RESERVOIR, False), (1, 2, True)  # the seed, the level, and whether the fallen turn into mutants
MATCHES_DIGEST = "e5b4a6fdda65b6cec46965ce1c5aa28115231bdb49728e78e271bf627115e89d"
REFUSED = b"\1\0\0\0"

# What the game sends with each order: the feet and the yaw of each arrival. Then there are, for each kind of
# enemy and each mutant, the key frames of its six acts, its health, half its width and its height.
ARRIVALS = ((-4.9, 1.2, 13.18, .18), (30, 1.2, 112, 1.5708), (64, 1.2, 226, 3.14159), (64, 1.2, 366, 3.14159),
            (64, 1.2, 526, 3.14159), (64, 1.2, 676, 3.14159), (40, 1.2, 852, 1.5708), (40, 1.2, 985, 1.5708),
            (40, 1.2, 1140, 1.5708))
BREEDS = ((7, 16, 8, 10, 4, 14, 80, .38, 1.75), (9, 8, 12, 8, 6, 9, 25, .36, .95), (8, 24, 8, 9, 6, 10, 30, .36, 1.75),
          (9, 14, 8, 11, 3, 10, 75, .4, 1.8), (9, 16, 8, 6, 5, 14, 200, .5, 2.1), (13, 8, 6, 15, 6, 9, 180, .5, 1.6),
          (9, 20, 8, 11, 5, 12, 160, .42, 1.9), (17, 12, 6, 12, 6, 11, 450, .75, 3.3),
          (12, 12, 8, 11, 5, 7, 360, .65, 1.9), (15, 14, 14, 13, 4, 8, 95, .42, 2),
          (15, 19, 18, 13, 12, 10, 115, .42, 1.6), (12, 12, 12, 6, 4, 10, 85, .38, 1),
          (18, 18, 18, 18, 9, 21, 24, .31, .65), (12, 12, 12, 23, 10, 9, 820, 2.2, 5.6),
          (24, 24, 24, 15, 8, 13, 720, 1.9, 4.6), (8, 10, 8, 10, 5, 9, 285, .4, 1.82),
          (8, 10, 8, 10, 5, 9, 165, .35, 1.05), (8, 10, 8, 10, 5, 9, 195, .43, .84))

# The number of words of each kind of part, without the text at its end, and some of the kinds.
PARTS = (2, 7, 1, 8, 8, 7, 10, 14, 11, 14, 15, 19, 9, 9, 8, 9, 16, 7, 4, 6, 4, 5, 12, 7, 4, 2, 22, 19)
SOLID, BLOCK, TEXTS, ROOM, LIFT, POD, DOOR, PUMP = 4, 5, {12, 13, 14}, 0, 20, 22, 25, 27
VISIBLE = {1, 2, 3, *range(6, 15)}  # what is left out until a level is loaded


def request(seed):
    return struct.pack("<3I", PROTOCOL, 1, seed)


def ask(requests):
    data = b"".join(struct.pack("<I", len(r)) + r for r in requests)
    output = subprocess.run([BINARY], input=data, stdout=subprocess.PIPE, check=True, timeout=120).stdout
    replies = []
    while output:
        size, = struct.unpack_from("<I", output)
        replies.append(output[4:4 + size])
        output = output[4 + size:]
    assert len(replies) == len(requests), f"{len(replies)} replies to {len(requests)} requests"
    return replies


class Worker:
    """A worker for requests that depend on the replies before them."""

    def __enter__(self):
        self.process = subprocess.Popen([BINARY], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        return self

    def __exit__(self, *_):
        self.process.stdin.close()
        self.process.wait()

    def ask(self, request):
        self.process.stdin.write(struct.pack("<I", len(request)) + request)
        self.process.stdin.flush()
        return self.process.stdout.read(*struct.unpack("<I", self.process.stdout.read(4)))


class Reply:
    def __init__(self, data):
        self.words = struct.unpack(f"<{len(data) // 4}I", data)
        self.at = 0
        assert self.take(1) == (0,), data[4:].decode(errors="replace")
        self.rooms = self.table(39)
        self.doors = self.table(6)
        self.levels = [self.take(7) for _ in range(LEVELS)]  # start, guard hall, portal, locked door, goal
        self.spawns = self.table(9)
        self.pickups = self.table(4)
        assert self.at == len(self.words)

    def take(self, count):
        self.at += count
        return self.words[self.at - count:self.at]

    def table(self, width):
        return [self.take(width) for _ in range(self.take(1)[0])]


def check_key(reply, level):
    """Find the key's room again, with Floyd-Warshall in place of the generator's searches."""
    start, guard, exit_, lock = reply.levels[level][:4]
    rooms = [i for i, room in enumerate(reply.rooms) if room[6] == level]

    def distances(source, locked):
        far = 999
        d = {a: {b: 0 if a == b else far for b in rooms} for a in rooms}
        for i, (a, b, *_) in enumerate(reply.doors):
            if a in d and not (locked and i == lock):
                d[a][b] = d[b][a] = 1
        for k in rooms:
            for i in rooms:
                through = d[i][k]
                if through < far:
                    for j in rooms:
                        d[i][j] = min(d[i][j], through + d[k][j])
        return d[source]

    before, after = distances(start, True), distances(guard, False)
    assert max(after.values()) < 999, "unreachable room"
    assert {i for i in rooms if before[i] == 999} == {guard, exit_}, "wrong rooms behind the lock"
    score = {i: min(before[i], after[i]) * 100 + before[i]
             for i in rooms if i not in (start, guard, exit_) and not reply.rooms[i][38]}
    best = {i for i in score if score[i] == max(score.values())}

    # The key lies in its room's main hall, 3 m east and 4 m south of the middle.
    x, _, z = struct.unpack("<3f", struct.pack("<3I", *key_of(reply, level)[1:]))
    floats = {i: struct.unpack("<4f", struct.pack("<4I", *reply.rooms[i][1:5])) for i in best}
    assert any(x0 <= x <= x1 and z0 <= z <= z1 for x0, x1, z0, z1 in floats.values()), "misplaced key"


def key_of(reply, level):
    return [p for p in reply.pickups if p[0] == KEYCARD][level]


def order(seed, level, arena=-1, place=1):
    """A request to build a level and to keep it under a number. The arena is the level of a deathmatch."""
    arrivals = [value for row in ARRIVALS for value in row]
    head = struct.pack("<6I36f", PROTOCOL, 4, seed, level + 1, arena + 1, place, *arrivals)
    return head + b"".join(struct.pack("<6I3f", *breed) for breed in BREEDS)


def forget(place):
    return struct.pack("<3I", PROTOCOL, 2, place)


def survey(place):
    return struct.pack("<3I", PROTOCOL, 10, place)


def way(place, start, goal, radius):
    return struct.pack("<3I7f", PROTOCOL, 3, place, *start, *goal, radius)


class Scene:
    """A built level."""

    def __init__(self, data):
        assert data[:4] == bytes(4), data[4:].decode(errors="replace")
        self.data, self.at = data, 4
        parts = self.words(self.words(1)[0])
        self.parts, self.obstacles, self.panels, self.lifts, self.pods = [], [], [], [], []
        at = room = 0
        while at < len(parts):
            kind = parts[at]
            end = at + PARTS[kind]
            if kind in TEXTS:
                end += 2 if parts[end] == 0 else 1 + (parts[end] + 3) // 4
            part = parts[at:end]
            at = end
            self.parts.append(part)
            if kind == ROOM:
                room = part[1]
            elif kind == POD:
                self.pods.append((room, *part[1:11]))
            elif kind == DOOR:
                self.panels.append(len(self.obstacles))
            elif kind == LIFT:
                self.lifts.append(len(self.obstacles))
            elif kind == SOLID:
                centre, size = as_vectors(part[2:])
                self.obstacles.append([(single(c - s / 2), single(c + s / 2)) for c, s in zip(centre, size)])
            elif kind == BLOCK:
                self.obstacles.append([tuple(sorted(pair)) for pair in zip(*as_vectors(part[1:]))])
        assert at == len(parts), "a part of the wrong length"
        self.decks = self.words(self.words(1)[0])
        self.arena = self.words(self.words(1)[0])
        self.pictures, self.props, self.pickups, self.patrols = (self.table(width) for width in (7, 6, 4, 6))
        assert self.at == len(data), "a level of the wrong length"

    def words(self, count):
        self.at += 4 * count
        return struct.unpack_from(f"<{count}I", self.data, self.at - 4 * count)

    def table(self, width):
        return [self.words(width) for _ in range(self.words(1)[0])]


def as_floats(words):
    return struct.unpack(f"<{len(words)}f", struct.pack(f"<{len(words)}I", *words))


def as_vectors(words):
    numbers = as_floats(words)
    return [numbers[i:i + 3] for i in range(0, len(numbers), 3)]


def single(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


class Grid:
    """Where somebody can stand in a level. Each cell has some nodes, from the lowest floor up."""

    def __init__(self, data):
        assert data[:4] == bytes(4), data[4:].decode(errors="replace")
        data = data[4:]
        self.x, self.z, self.columns, self.rows, count = struct.unpack_from("<2f3I", data)
        cells = self.columns * self.rows
        layers = data[20:20 + cells]
        self.heights = struct.unpack_from(f"<{count}f", data, 20 + cells)
        self.spaces = data[20 + cells + 4 * count:]
        self.cells = [cell for cell, layer in enumerate(layers) for _ in range(layer)]
        assert len(self.cells) == len(self.spaces) == count, "a malformed grid"
        self.first = [0]
        for layer in layers:
            self.first.append(self.first[-1] + layer)

    def nodes(self, cell):
        return range(self.first[cell], self.first[cell + 1])

    def middle(self, cell):
        return (single(start + single((at + .5) * single(.4)))
                for start, at in ((self.x, cell % self.columns), (self.z, cell // self.columns)))

    def place(self, node):
        x, z = self.middle(self.cells[node])
        return x, self.heights[node], z

    def step(self, node, dx, dz, space):
        """The node that a step into another cell leads to."""
        x, z = self.cells[node] % self.columns + dx, self.cells[node] // self.columns + dz
        if not (0 <= x < self.columns and 0 <= z < self.rows):
            return None
        near = [(single(abs(self.heights[n] - self.heights[node])), n)
                for n in self.nodes(z * self.columns + x) if self.spaces[n] >= space]
        return min(near)[1] if near and min(near)[0] <= single(.45) else None

    def around(self, start, space, most):
        """The lengths of the ways to the nearest nodes, by Dijkstra's algorithm."""
        queue, done = [(0, start)], {}
        while queue and len(done) < most:
            cost, node = heapq.heappop(queue)
            if node in done:
                continue
            done[node] = cost
            for dx, dz in ((x, z) for x in (-1, 0, 1) for z in (-1, 0, 1) if x or z):
                if dx and dz and None in (self.step(node, dx, 0, space), self.step(node, 0, dz, space)):
                    continue
                following = self.step(node, dx, dz, space)
                if following is not None:
                    heapq.heappush(queue, (cost + .4 * (1.41421 if dx and dz else 1), following))
        return done


def check_routes(seed, level):
    """Compare the lengths of ways across a level with Dijkstra's algorithm."""
    grid = Grid(ask([order(seed, level), survey(1)])[1])
    rng = random.Random(1)
    queries, expected = [], []
    wide = [node for node, space in enumerate(grid.spaces) if space > 50]
    for i, start in enumerate(rng.sample(wide, 60)):
        # The first ways lead through the whole level, and the others end near their start.
        space, most, count = (rng.choice((0, 25, 50)), 2500, 5) if i else (50, len(grid.cells), 50)
        near = grid.around(start, space, most)
        goals = rng.sample(sorted(near), min(len(near), count))
        if len(near) < most:  # Nobody gets out of there.
            goals += rng.sample(wide, 5)
        for goal in goals:
            queries.append(way(1, grid.place(start), grid.place(goal), space / 100))
            expected.append((start, goal, near.get(goal)))
    replies = ask([order(seed, level), *queries, forget(1), queries[0], forget(1)])
    assert replies[-3] == bytes(4) and replies[-2][:4] == replies[-1][:4] == REFUSED, "didn't forget a level"
    found = 0
    for (start, goal, length), reply in zip(expected, replies[1:]):
        count, = struct.unpack_from("<I", reply, 4)
        points = list(struct.iter_unpack("<3f", reply[8:]))
        assert reply[:4] == bytes(4) and len(points) == count
        if length is None:
            assert not points, "found a way where there is none"
            continue
        assert points or start == goal, "found no way"
        walk = [grid.place(start), *points]
        assert math.dist(walk[-1], grid.place(goal)) < .001, "the way ends elsewhere"
        walked = sum(math.hypot(a[0] - b[0], a[2] - b[2]) for a, b in zip(walk, walk[1:]))
        assert abs(walked - length) < .02, f"way of {walked} m instead of {length} m"
        found += 1
    assert found > 100 and len(expected) - found > 5
    return found


def check_grid(grid, scene, rooms):
    """Survey some cells of a level's grid again, from the obstacles without the panels of the doors."""
    boxes = furniture(scene, lifts=True)
    rng = random.Random(1)
    found = 0
    for cell in rng.sample(sorted(set(grid.cells)), 300) + rng.sample(range(grid.columns * grid.rows), 100):
        x, z = grid.middle(cell)
        near = [box for box in boxes if box[0][0] < x + 1.01 and box[0][1] > x - 1.01
                and box[2][0] < z + 1.01 and box[2][1] > z - 1.01]
        around = [(box, max(box[0][0] - x, x - box[0][1], box[2][0] - z, z - box[2][1], 0)) for box in near]

        def standing(h):
            """The boxes that somebody at this height has to walk around."""
            return [(box, aside) for box, aside in around if box[1][0] < h + 1.7 and box[1][1] > h + .55]

        def free(h):
            return not any(box[0][0] < x + .25 and box[0][1] > x - .25 and box[2][0] < z + .25 and box[2][1] > z - .25
                           for box, _ in standing(h))

        def indoors(h):
            """Whether a height is between the foundation and the ceiling of the nearest room."""
            storeys = [(max(base - 1.8 - h, h - roof - .3, 0), base, roof) for (x1, x2, z1, z2), base, roof in rooms
                       if x1 <= x <= x2 and z1 <= z <= z2]
            return any(base - 2.6 <= h <= roof - 1 for _, base, roof in sorted(storeys)[:1])

        tops = sorted({round(h, 3) for (_, (_, h), _), aside in around if aside == 0 and free(h) and indoors(h)})
        tops = [h for i, h in enumerate(tops) if i + 1 == len(tops) or tops[i + 1] > h + .55]
        nodes = grid.nodes(cell)
        # A sill counts as the floor under it.
        assert len(nodes) == len(tops) and all(abs(grid.heights[n] - top) < .05 for n, top in zip(nodes, tops)), \
            f"wrong floors at {x:.2f}, {z:.2f}"
        for n in nodes:
            space = min([1, *(aside for _, aside in standing(grid.heights[n]))])
            assert abs(grid.spaces[n] - 100 * space) < 1.01, "wrong clearance"
        found += len(tops)
    assert found > 300


def check_scene(campaign, seed):
    """Build a level of a campaign, and compare what stands in it with its obstacles."""
    reply = Reply(campaign)
    near, grid, far, arena = ask([order(seed, 1), survey(1), order(seed, 4), order(seed, RESERVOIR, RESERVOIR)])
    near, far, arena = map(Scene, (near, far, arena))
    hidden = [[part for part in scene.parts if part[0] not in VISIBLE] for scene in (near, far)]
    assert hidden[0] == hidden[1], "other obstacles or records once another level is loaded"
    assert (near.props, near.pickups, near.patrols) == (far.props, far.pickups, far.patrols)

    assert len(near.panels) == len(reply.doors), "a door without a panel"
    for panel, door in zip(near.panels, reply.doors):
        (x0, x1), _, (z0, z1) = near.obstacles[panel]
        x, z = as_floats(door[2:4])
        assert abs((x0 + x1) / 2 - x) < .001 and abs((z0 + z1) / 2 - z) < .001, "a panel beside its door"

    # Everybody but the fish stands on solid ground, with nothing in the way.
    for spawn, patrol in zip(reply.spawns, near.patrols):
        half, height = BREEDS[-1 if spawn[8] else spawn[0]][7:]
        for x, y, z in as_vectors(patrol):
            if spawn[0] == FISH:
                continue
            touching = [up for (x0, x1), up, (z0, z1) in near.obstacles
                        if x0 < x + half and x1 > x - half and z0 < z + half and z1 > z - half]
            assert any(abs(top - y) < .036 for _, top in touching), "a patrol in the air"
            assert not any(low < y + height and top > y + .036 for low, top in touching), "a patrol in the furniture"

    rooms = []
    for room in reply.rooms:
        base, = as_floats(room[36:37])
        roof, = as_floats(room[5:6])
        bay, main = as_floats(room[7:11]), as_floats(room[12:16])
        outline = as_floats(room[1:5])
        if main[1] > main[0]:
            sections = main, bay
        elif bay[1] > bay[0]:
            west = bay[0] == outline[0]
            sections = ((bay[1], outline[1]) if west else (outline[0], bay[0])) + outline[2:], bay
        else:
            sections = outline,
        rooms += [(section, base, roof) for section in sections]
    check_grid(Grid(grid), near, rooms)

    # The arena has eight rooms that hang together, and what leads out of them is closed.
    assert near.arena == (1,) * len(reply.rooms) and sum(arena.arena) == 8, "wrong arenas"
    start = reply.levels[RESERVOIR][0]
    reached, last = {start}, set()
    while reached != last:
        last = set(reached)
        for a, b, *_ in reply.doors:
            if arena.arena[a] and arena.arena[b] and {a, b} & reached:
                reached |= {a, b}
    assert len(reached) == 8, "a divided arena"
    exits = sum(arena.arena[a] != arena.arena[b] for a, b, *_ in reply.doors)
    assert len(arena.obstacles) >= len(near.panels) + exits
    pump, = (part for part in arena.parts if part[0] == PUMP)
    cache = pump[10:13]
    assert [item for item, *at in arena.pickups if tuple(at) == cache] == [11], "no rocket launcher in the race"


# What can happen in a game, and the groups of what is drawn there.
TICK, FIRE, BEGIN, START, USE, CHOOSE, SHOW, BLAST, HARM, HEAR, ARRANGE = range(1, 12)
ENEMY, MUTANT, BODY, ITEM, PACK, THING, MISSILE, SHOT, EXHIBIT = range(9)
WALK, ATTACK, DEATH = 1, 3, 5
SHOTGUN, NAILGUN, ROCKETS = 1, 3, 6
MESSAGE_KEY, MESSAGE_BREACH, MESSAGE_SURGE = 7, 9, 18
SHOP, MISSION = 1, 2  # what somebody can use
AROUND = (1.1, 0), (.8, .8), (0, 1.1), (-.8, .8), (-1.1, 0), (-.8, -.8), (0, -1.1), (.8, -.8)

# What both sides know about a game, and the number of its words of each kind.
STATUS = ("health armour shells nails rockets cells axe shotgun super_shotgun nailgun super_nailgun grenades launcher "
          "thunderbolt weapon keys protection elapsed fade dead complete pumping pouring message broken open_low "
          "open_high here x y z").split()
STATUS_FORM = "2f14I3f2I3f4I3f"
WALKER_FORM = "8f3I4fIf"  # the feet, the yaw, the speeds, and what else his body knows

# The kinds of challenges, and how one stands.
SURVIVAL, BLACKOUT, EXPEDITION, DAILY, BOSS_RUSH, EXTRACTION = range(6)
Trial = collections.namedtuple("Trial", "seed level floor wave kills cleared credits loot score seconds why won "
                               "between halts first second third curses done targets charge light dark lockdown "
                               "event reload siren advice x y z distance home")
TRIAL_FORM = "9If10If4If2I3f2I"


def furniture(scene, lifts=False):
    """The obstacles of a level without the panels of the doors, and with the lifts only if they are asked for."""
    moving = {*scene.panels} if lifts else {*scene.panels, *scene.lifts}
    return [box for i, box in enumerate(scene.obstacles) if i not in moving]


class Report:
    """A reply that is read bit by bit."""

    def __init__(self, data):
        assert data[:4] == bytes(4), data[4:].decode(errors="replace")
        self.data, self.at = data, 4

    def take(self, form):
        start, self.at = self.at, self.at + struct.calcsize("<" + form)
        return struct.unpack_from("<" + form, self.data, start)

    def all(self, form):
        return [self.take(form) for _ in range(*self.take("I"))]

    def maybe(self, form):
        return self.take(form if self.take("I")[0] else "")

    def end(self):
        assert self.at == len(self.data), "a reply of the wrong length"


Placement = collections.namedtuple("Placement", "shown picture room x y z ahead up side")
Fighter = collections.namedtuple("Fighter", "x y z alive infected frags deaths")


class Turn(Report):
    """What has come of a request about a game."""

    def __init__(self, data):
        super().__init__(data)
        self.answer, = self.take("I")
        self.status = dict(zip(STATUS, self.take(STATUS_FORM)))
        self.all_enemies, self.fallen, self.standing, self.guards, self.fallen_anywhere, self.ready = self.take("6I")
        self.boss = self.maybe("If")
        self.damage, = self.take("f")
        self.maybe("3f")
        self.scalded, self.struck, self.felled, self.jolt, self.kills, self.items, self.refused = self.take("3If3I")
        self.message, _, self.raised, self.stowed, self.started = self.take("5I")
        self.takes = self.all("I")
        trial = self.maybe(TRIAL_FORM)
        self.trial = Trial(*trial) if trial else None
        self.heard, self.steps, self.volleys, self.treads, self.effects = map(
            self.all, ("I3fI", "3fI", "I3f", "I3f", "I7f"))
        self.drained, = self.take("f")
        self.doors, self.rides, self.bodies = map(self.all, ("If", "2f", "I6f"))
        self.told = self.at  # So far, it doesn't depend on what the game has been told before.
        self.drawn = {it[:2]: Placement(*it[2:8], it[8:11], it[11:14], it[14:]) for it in self.all("5I12f")}
        self.rest = self.data[self.at:]
        self.walker = self.maybe(WALKER_FORM)
        self.fighters = []
        if self.take("I")[0]:
            self.left, self.changing = self.take("2f")
            self.fighters = [Fighter(*it) for it in self.all("3f2IiI")]
        self.end()


def play(session, place, fresh, whole, status, terms, event, form="", *values):
    """A request about a game."""
    head = struct.pack("<6I" + STATUS_FORM, PROTOCOL, 5, session, place, fresh, whole, *(status[k] for k in STATUS))
    return head + struct.pack("<I2fI" + form, *terms, event, *values)


class Game:
    """A game that the worker keeps. The test takes the part of the other side: it remembers what both of them know,
    how everything is drawn, and where the player is."""

    def __init__(self, worker, place, session, difficulty=1):
        self.worker, self.place, self.session, self.fresh = worker, place, session, True
        self.status = dict.fromkeys(STATUS, 0) | {"health": 100.0, "axe": 1}
        self.terms = [difficulty, 0.0, 0.0]  # also where the player looks, and the time that the game has skipped
        self.drawn, self.bodies, self.doors, self.walker, self.turns = {}, {}, {}, None, []

    def request(self, event, form="", *values, whole=False):
        return play(self.session, self.place, self.fresh, whole, self.status, self.terms, event, form, *values)

    def tell(self, event, form="", *values, whole=False):
        turn = Turn(self.worker.ask(self.request(event, form, *values, whole=whole)))
        self.fresh = False
        self.status = dict(turn.status)
        self.drawn |= turn.drawn
        self.bodies |= {body[0]: body[1:] for body in turn.bodies}
        self.doors |= dict(turn.doors)
        self.walker = turn.walker or self.walker
        self.turns.append(turn)
        return turn

    def tick(self, dt, *feet):
        return self.tell(TICK, "4fI", dt, *feet, 0)

    def arrive(self, *feet):
        self.walker = (*feet, *[0.0] * 5, 1, 0, 0, *[0.0] * 4, 0, 0.0)

    def step(self, dt, strafe, advance, jump=False):
        """A tick with a step of the player, who looks north."""
        return self.tell(TICK, f"4fI{WALKER_FORM}2f2I", dt, *self.walker[:3], 1, *self.walker, strafe, advance, jump, 0)

    def equip(self, weapon=SHOTGUN):
        self.status |= {"health": 100.0, "shells": 90, "nails": 190, "rockets": 40, "cells": 90, "weapon": weapon}
        self.status |= dict.fromkeys(STATUS[STATUS.index("axe"):STATUS.index("weapon")], 1)

    def fire(self, eye, target):
        ahead = [b - a for a, b in zip(eye, target)]
        size = math.hypot(*ahead) or 1
        x, y, z = (part / size for part in ahead)
        flat = math.hypot(x, z) or 1
        side = -z / flat, 0, x / flat
        return self.tell(FIRE, "12f", *eye, x, y, z, *side, -x * y, 1 - y * y, -z * y)

    def blast(self, centre, radius, damage):
        return self.tell(BLAST, "5f", *centre, radius, damage)

    def check(self):
        """What has been told bit by bit is the same as everything at once."""
        turn = self.tell(SHOW, whole=True)
        assert all(self.drawn[it] == turn.drawn[it] for it in turn.drawn), "something is drawn in another way"
        assert len(self.drawn) == len(turn.drawn) and dict(turn.doors) == self.doors
        assert {body[0]: body[1:] for body in turn.bodies}.items() >= self.bodies.items()


def levels_of(rooms, places):
    """The levels that some places belong to. A fish can be below the floor of its room."""
    rooms = [(*as_floats(room[1:6] + room[36:37]), room[6]) for room in rooms]
    return [min((max(base - y, y - roof, 0), level) for x0, x1, z0, z1, roof, base, level in rooms
                if x0 <= x <= x1 and z0 <= z <= z1)[1] for x, y, z in places]


def troop(reply, scene, level):
    """The numbers of a level's enemies and their posts."""
    posts = [as_floats(patrol[:3]) for patrol in scene.patrols]
    return {i: posts[i] for i, home in enumerate(levels_of(reply.rooms, posts)) if home == level}


def act_of(breed, picture):
    """What an enemy does in a picture, or nothing if it is a mutant."""
    for act, keys in enumerate(breed[:6]):
        if picture < 3 * keys:
            return act
        picture -= 3 * keys
    return None


def begin(worker, session, kind, seed, level, gift=0, wave=1):
    """A challenge."""
    game = Game(worker, 1, session)
    game.tell(BEGIN, "5I3f", kind, seed, level, gift, wave - 1, *ARRIVALS[level][:3])
    return game


def check_bodies(game, boxes, posts, breeds):
    """Nobody walks into anything that is higher than a step."""
    for number, post in posts.items():
        it, breed = game.drawn[ENEMY, number], breeds[number]
        x, y, z, half, height = *it[3:6], breed[7] - .001, breed[8]
        if act_of(breed, it.picture) in (DEATH, None) or it.up[1] < .9 * math.hypot(*it.up):
            continue
        if math.dist(it[3:6], post) < .1:
            continue
        assert not any(low < y + height and top > y + .461 and x0 < x + half and x1 > x - half
                       and z0 < z + half and z1 > z - half
                       for (x0, x1), (low, top), (z0, z1) in boxes), "an enemy in the furniture"


def check_fight(campaign, seed, level):
    """The player turns up beside one enemy after another, shoots at them and blows up everybody around. Then he
    waits for what is in an incubator, and at last some waves come up. Returns the replies."""
    reply = Reply(campaign)
    with Worker() as worker:
        scene = Scene(worker.ask(order(seed, level)))
        posts = troop(reply, scene, level)
        breeds = {i: BREEDS[-1 if reply.spawns[i][8] else reply.spawns[i][0]] for i in posts}
        boxes = furniture(scene)
        arrival = [float(value) for value in ARRIVALS[level][:3]]

        game = Game(worker, 1, 100)
        turn = game.tick(0.0, *arrival)
        assert turn.all_enemies == turn.standing == len(posts) == len(turn.bodies)
        for i, (x, y, z) in posts.items():
            it, kind = game.drawn[ENEMY, i], reply.spawns[i][0]
            assert it.shown and (it.x, it.z) == (x, z), "an enemy away from his post"
            assert kind == FISH or 0 <= it.y - y < (.51 if kind == SCRAG else .001), "an enemy in the air"
        room, *numbers, _ = next(pod for pod in scene.pods if reply.rooms[pod[0]][6] == level and not pod[-1])
        centre, forward, landing = as_vectors(numbers)
        turn = game.blast((centre[0], centre[1] + 1.85, centre[2]), .1, 100.0)
        assert turn.message == MESSAGE_BREACH, "a closed incubator"
        assert turn.status["open_low"] | turn.status["open_high"], "a closed incubator"
        for _ in range(240):
            game.status["health"] = 100.0
            game.tick(1 / 60, *(a + 6 * b for a, b in zip(landing, forward)))
        assert any(act_of(breeds[i], game.drawn[ENEMY, i].picture) is None for i in posts), "an empty incubator"
        acts = set()
        for k, i in enumerate(posts):
            if k % 10:
                continue
            x, y, z = posts[i]
            for t in range(64):
                dx, dz = AROUND[t // 8]
                game.equip((SHOTGUN, NAILGUN, ROCKETS)[t // 24])
                game.tick(1 / 60, x + dx, y, z + dz)
                if t % 12 == 5:
                    others = [body for body in game.bodies.values() if body[4] > body[1]]
                    aims = [[(a + b) / 2 for a, b in zip(body[:3], body[3:])] for body in others]
                    game.fire((x + dx, y + 1.5, z + dz), min(aims, key=lambda aim: math.dist(aim, (x, y, z))))
                if t % 16 == 0:
                    check_bodies(game, boxes, posts, breeds)
                acts |= {act_of(breeds[i], game.drawn[ENEMY, i].picture) for i in posts}
            game.blast((x, y + .5, z), 40.0, 2000.0)
        assert acts >= set(range(6)), f"only the acts {acts}"
        turns = game.turns
        assert sum(turn.damage for turn in turns) > 0 and any(turn.struck for turn in turns), "too easy a fight"
        assert any(turn.steps for turn in turns) and any(turn.effects for turn in turns), "a silent fight"
        assert sum(turn.kills for turn in turns) >= turns[-1].fallen_anywhere > len(posts) / 2
        game.check()
        replies = [turn.data for turn in turns]

        # The third wave has some more enemies, and the fifth one a boss.
        for number in (3, 5):
            game = begin(worker, 100 + number, SURVIVAL, seed, level, wave=number)
            turn = game.tick(0.0, *arrival)
            called = [it[3:6] for (group, _), it in turn.drawn.items() if group == ENEMY and it.shown]
            assert len(called) == turn.standing == 8, "a wave of the wrong size"
            assert bool(turn.boss) == (number == 5), "a boss in the wrong wave"
            assert all(2.7 < math.dist(at, arrival) < 14.1 for at in called), "a wave in the wrong place"
            assert all(math.dist(a, b) > 1.79 for a, b in itertools.combinations(called, 2)), "a crowd"
            for _ in range(200):
                game.status["health"] = 100.0
                assert game.tick(1 / 60, *arrival).standing <= 8
            game.check()
            replies += [turn.data for turn in game.turns]
    return replies


def check_stairs(campaign, seed, level):
    """The guard of a stairwell sees the player and follows him to the next storey."""
    reply = Reply(campaign)
    with Worker() as worker:
        posts = troop(reply, Scene(worker.ask(order(seed, level))), level)
        wells = [as_floats(room[1:5] + room[36:37]) for room in reply.rooms if room[38] and room[6] == level]
        guard = next(i for i, (x, y, z) in posts.items() if not reply.spawns[i][8] and any(
            x0 <= x <= x1 and z0 <= z <= z1 and abs(y - base) < .1 for x0, x1, z0, z1, base in wells))
        x, y, z = posts[guard]
        game = Game(worker, 1, 100)
        for t in range(1030):
            game.status["health"] = 100.0
            game.tick(1 / 60, x + 1.1 * (t < 30), y + STOREY * (t >= 30), z)
        assert game.drawn[ENEMY, guard].y > y + STOREY - .1, "a guard who can't climb stairs"


class Run:
    """Runs through a level, and has everybody shot who comes close."""

    def __init__(self, game, scene):
        self.game, self.scene = game, scene
        self.near = collections.defaultdict(list)  # the obstacles in each square of 4 m
        for box in furniture(scene):
            across, _, along = [range(int((low - .3) // 4), int((high + .3) // 4) + 1) for low, high in box]
            for square in itertools.product(across, along):
                self.near[square].append(box)

    def stands(self):
        """The player isn't in anything, and there is something under his feet."""
        x, y, z, *_, grounded = self.game.walker[:9]
        boxes = self.near[x // 4, z // 4] + [tuple(zip(body[:3], body[3:])) for body in self.game.bodies.values()]
        moving = [(panel, 0, self.game.doors.get(door, 0)) for door, panel in enumerate(self.scene.panels)]
        moving += [(lift, along, up) for lift, (up, along) in zip(self.scene.lifts, self.game.turns[-1].rides)]
        for number, along, up in moving:
            across, height, depth = self.scene.obstacles[number]
            boxes.append(([a + along for a in across], [a + up for a in height], depth))
        around = [(up, max(x0 - x, x - x1, z0 - z, z - z1)) for (x0, x1), up, (z0, z1) in boxes]
        assert not any(aside < .259 and low < y + 1.649 and top > y + .001 for (low, top), aside in around), \
            "the player in a wall"
        assert not grounded or any(aside < .261 and abs(top - y) < .001 for (_, top), aside in around), \
            "the player in the air"

    def clear(self):
        """Blows up whoever is close, but not so close that it throws the player."""
        here = self.game.walker[:3]
        for body in list(self.game.bodies.values()):
            middle = [(a + b) / 2 for a, b in zip(body[:3], body[3:])]
            if body[4] > body[1] and 2.5 < math.dist(middle, here) < 14:
                self.game.blast(middle, 1.5, 5000.0)

    def to(self, goal):
        game, last = self.game, 0
        path = list(struct.iter_unpack("<3f", game.worker.ask(way(game.place, game.walker[:3], goal, .3))[8:]))
        assert path, "found no way"
        while path:
            x, z = path[0][0] - game.walker[0], path[0][2] - game.walker[2]
            distance = math.hypot(x, z)
            if distance < .3:
                path.pop(0)
                last = 0
                continue
            last += 1
            assert last < 600, "the player is stuck"
            game.status |= {"health": 100.0, "protection": 9.0}
            before = game.walker
            game.step(1 / 120, x / distance, -z / distance, jump=last % 90 == 89)
            assert math.dist(before[:3:2], game.walker[:3:2]) < 7.4 / 120 + (last < 60) * .1, "too long a step"
            if len(game.turns) % 30 == 0:
                self.stands()
                self.clear()


def check_run(campaign, seed, level):
    """Finds the key of a level, defeats the guards and gets to the portal. In between, the game is saved, and goes on
    in the same way after that. Returns the replies."""
    reply = Reply(campaign)
    with Worker() as worker:
        scene = Scene(worker.ask(order(seed, level)))
        game = Game(worker, 1, 100)
        game.arrive(*map(float, ARRIVALS[level][:3]))
        run = Run(game, scene)
        assert game.tick(0.0, *game.walker[:3]).message, "no briefing"
        start, _, _, lock, *goal = reply.levels[level]
        goal = as_floats(goal)
        run.to(as_vectors([it for it in scene.pickups if it[0] == KEYCARD][level][1:])[0])
        assert game.status["keys"] == 1 << level, "no key"
        assert MESSAGE_KEY in (turn.message for turn in game.turns) and not game.turns[-1].ready
        game.check()
        check_saves(worker, game)
        run.to(goal)
        for number in troop(reply, scene, level):
            if reply.spawns[number][7] and game.turns[-1].guards:
                body = game.bodies[number]
                game.blast([(a + b) / 2 for a, b in zip(body[:3], body[3:])], .5, 5000.0)
        assert game.turns[-1].guards == 0 and game.turns[-1].ready, "a sealed portal"
        game.step(1 / 120, 0.0, 0.0)
        assert game.status["complete"], "a portal that leads nowhere"
        game.check()
    return [turn.data for turn in game.turns]


def check_lift(seed):
    """Whoever jumps on a lift while it goes up comes down on it again."""
    with Worker() as worker:
        scene = Scene(worker.ask(order(seed, 0)))
        game = Game(worker, 1, 100)
        game.status["elapsed"] = 3.0
        lift = next(i for i, (up, _) in enumerate(game.tick(0.0, *ARRIVALS[0][:3]).rides) if up > 0)
        across, (_, top), along = scene.obstacles[scene.lifts[lift]]
        x, z = sum(across) / 2, sum(along) / 2
        game.tick(1 / 60, x, top, z)
        slay(game)
        for start in range(30):
            game.status |= {"health": 100.0, "elapsed": start / 10}
            game.arrive(x, top + game.tick(0.0, x, top, z).rides[lift][0], z)
            for t in range(120):
                turn = game.step(1 / 120, 0.0, 0.0, jump=t == 0)
                assert game.walker[1] > top + turn.rides[lift][0] - .001, "a lift that somebody falls through"
            assert game.walker[8], "nobody stays in the air for so long"


def load(session, place, data):
    return struct.pack("<4I", PROTOCOL, 7, session, place) + data


def check_saves(worker, game):
    """A saved game goes on like the one that it comes from. Whatever else a file holds, the worker survives it."""
    saving = struct.pack("<4I", PROTOCOL, 6, game.session, game.place)
    saved = worker.ask(saving)
    assert saved[:4] == bytes(4)
    data = saved[4:]
    twin = Game(worker, game.place, 200)
    assert worker.ask(load(200, game.place, data)) == bytes(4), "a saved game that can't be loaded"
    twin.fresh, twin.status, twin.walker = False, dict(game.status), game.walker
    for t in range(240):
        turns = [it.step(1 / 120, math.sin(t / 9), math.cos(t / 7), jump=t % 50 == 0) for it in (game, twin)]
        if t % 40 == 0:
            x, y, z = game.walker[:3]
            turns += [it.blast((x + 3, y + .5, z), 3.0, 60.0) for it in (game, twin)]
        for a, b in zip(turns[::2], turns[1::2]):
            assert a.data[:a.told] == b.data[:b.told] and a.rest == b.rest, "a saved game goes on in another way"
    assert worker.ask(saving) == worker.ask(struct.pack("<4I", PROTOCOL, 6, 200, game.place))
    rng = random.Random(1)
    for session in range(300, 400):
        words = list(struct.unpack(f"<{len(data) // 4}I", data))
        for _ in range(3):
            words[rng.randrange(len(words))] = rng.choice((0, 1, 2 ** 32 - 1, 0x7fc00000, rng.getrandbits(32)))
        if worker.ask(load(session, game.place, struct.pack(f"<{len(words)}I", *words)))[:4] != REFUSED:
            twin = Game(worker, game.place, session)
            twin.fresh, twin.status, twin.walker = False, dict(game.status), game.walker
            for event in ((TICK, "4fI", 1 / 60, *game.walker[:3], 0), (BLAST, "5f", *game.walker[:3], 9.0, 9.0)) * 2:
                worker.ask(twin.request(*event))
            assert worker.ask(forget(session)) == bytes(4)
    for bad in (data[:-4], data + bytes(4), bytes(len(data)), b""):
        assert worker.ask(load(400, game.place, bad))[:4] == REFUSED, "loaded a damaged file"
    assert worker.ask(forget(200)) == bytes(4)


def check_supplies(campaign, seed):
    """On each difficulty, the shells of a level are enough for its enemies and for what breaks out of incubators."""
    reply = Reply(campaign)
    with Worker() as worker:
        scene = Scene(worker.ask(order(seed, 0)))
        shells = as_vectors([word for item, *at in scene.pickups if item == SHELLS for word in at])
        homes = levels_of(reply.rooms, shells)
        for level, (difficulty, scale) in itertools.product(range(LEVELS), enumerate((.72, 1, 1.22, 1.48))):
            enemies = [BREEDS[-1 if reply.spawns[i][8] else reply.spawns[i][0]] for i in troop(reply, scene, level)]
            enemies += [BREEDS[-3 if pod[-1] else -2 if pod[0] == 0 else -1] for pod in scene.pods
                        if reply.rooms[pod[0]][6] == level]
            shots = sum(math.ceil(single(single(breed[6] * single(scale)) / 28)) for breed in enemies)
            boxes = [at for at, home in zip(shells, homes) if home == level]
            game, size = Game(worker, 1, 100, difficulty), 0
            for at in boxes[-1:] * 3:  # Nobody can carry more than a hundred at once.
                game.status |= {"health": 100.0, "shells": 0}
                size += game.tick(1 / 60, *at).status["shells"]
            assert worker.ask(forget(100)) == bytes(4)
            assert size >= 20 and size * len(boxes) >= 1.64 * shots, "too few shells"


def slay(game):
    """Blows up every enemy who is there."""
    for body in list(game.bodies.values()):
        if body[4] > body[1]:
            game.blast([(a + b) / 2 for a, b in zip(body[:3], body[3:])], .5, 100000.0)


def check_waves(worker, seed, level, kind, waves):
    """Holds out for some waves, and takes whatever is offered after them. Returns the game."""
    arrival = ARRIVALS[level][:3]
    game = begin(worker, 100 + kind, kind, seed, level)
    for wave in range(1, waves + 1):
        turn = game.tick(1 / 120, *arrival)
        assert turn.trial.wave == wave and turn.standing and not turn.trial.halts, "an empty wave"
        assert (turn.message == MESSAGE_SURGE) == (kind == SURVIVAL and wave % 3 == 0 and wave % 5 > 0)
        sirens = 0
        for _ in range(500):
            game.status["protection"] = 9.0
            turn = game.tick(1 / 60, *arrival)
            sirens += turn.trial.siren
        assert bool(sirens) == (kind == BOSS_RUSH), "a boss without strikes"
        slay(game)
        turn = game.tick(1 / 120, *arrival)
        assert turn.trial.cleared == wave and turn.trial.between == (kind == SURVIVAL or wave < waves)
        if kind == SURVIVAL:
            assert not turn.trial.halts and game.drawn[EXHIBIT, 0].shown, "no shop"
            assert game.tell(USE, "3f", *arrival).answer == SHOP
            for offer in range(4):
                credit, price = game.turns[-1].trial.credits, (30, 40, 50, 100)[offer]
                turn = game.tell(CHOOSE, "I3f", offer, *arrival)
                assert turn.answer <= (credit >= price) and turn.trial.credits == credit - turn.answer * price, "debts"
        if wave < waves:
            assert game.tell(CHOOSE, "I3f", 4 if kind == SURVIVAL else wave % 3, *arrival).answer, "no next wave"
    return game


def check_mission(worker, seed, level, kind):
    """Goes to all places of a mission and back, shortly before the lockdown. Returns the game."""
    game = begin(worker, 100 + kind, kind, seed, level, gift=3)
    trial = game.tick(1 / 60, *ARRIVALS[level][:3]).trial
    for number in range(trial.targets):
        game.status["protection"] = 9.0
        game.terms[2] = 480.0 if number == 1 else 0.0  # Then, the hall begins to come down.
        assert not trial.halts and trial.done == number, "a mission that is over too early"
        at = trial.x, trial.y, trial.z
        turn = game.tick(1 / 60, *at)
        assert game.drawn[EXHIBIT, number].shown and turn.effects, "nothing to see at the next place"
        wreck, falls = game.drawn[EXHIBIT, 8], kind == EXTRACTION and number == 1
        assert number > 1 or (wreck.shown and wreck.picture == 6) == turn.trial.siren == falls, "no wreckage"
        turn = game.tell(USE, "3f", *at)
        assert turn.answer == MISSION and turn.trial.done == number + 1, "a place that nobody can use"
        trial = turn.trial
    game.terms[2] = 200.0
    turn = game.tick(1 / 60, *ARRIVALS[level][:3])
    assert not turn.trial.halts and turn.trial.lockdown == (kind == EXTRACTION), "no lockdown"
    turn = game.tell(USE, "3f", *ARRIVALS[level][:3])
    assert turn.trial.won and turn.trial.halts and turn.trial.score > 9000 + turn.trial.loot, "no way out"
    return game


def check_floors(worker, seed, floors):
    """Goes down so many floors, also into the next campaign. Returns the game."""
    game = begin(worker, 100 + EXPEDITION, EXPEDITION, seed, 0)
    for floor in range(1, floors + 1):
        level = (floor - 1) % LEVELS
        if floor > 1 and level == 0:
            assert worker.ask(forget(1)) == bytes(4)
            Scene(worker.ask(order(seed + floor // LEVELS, 0)))
            game.fresh, game.drawn, game.bodies, game.doors = True, {}, {}, {}
        game.status |= {"complete": 0, "fade": 0.0, "here": 0}
        for _ in range(60):
            game.status["health"] = 100.0
            turn = game.tick(1 / 60, *ARRIVALS[level][:3])
        assert turn.trial.floor == floor and turn.trial.level == level and not turn.trial.halts
        game.status |= {"complete": 1, "fade": 1.0}
        turn = game.tick(1 / 60, *ARRIVALS[level][:3])
        offers = turn.trial[14:17]
        assert turn.trial.halts and turn.trial.cleared == floor and len(set(offers)) == 3 and max(offers) < 10
        assert game.tell(CHOOSE, "I3f", floor % 3, 0.0, 0.0, 0.0).answer
    game.check()
    return game


def check_trials(seed, level):
    """Plays all challenges. Returns the replies."""
    turns = []
    with Worker() as worker:
        Scene(worker.ask(order(seed, level)))
        for day in range(4):
            game = begin(worker, 100 + day, DAILY, day, level, gift=2)
            assert abs(game.turns[-1].trial.reload - (1, 1, .6, 1.4)[day]) < .001, "another daily rule"
            game.status |= {"complete": 1, "fade": 1.0}
            assert game.tick(1 / 60, *ARRIVALS[level][:3]).trial.won, "a day without an end"
            assert worker.ask(struct.pack("<4I", PROTOCOL, 6, 100 + day, 1))[:4] == REFUSED, "saved a challenge"
            assert worker.ask(forget(100 + day)) == bytes(4)
        for game in (check_waves(worker, seed, level, SURVIVAL, 7), check_waves(worker, seed, level, BOSS_RUSH, 5),
                     check_mission(worker, seed, level, BLACKOUT), check_mission(worker, seed, level, EXTRACTION),
                     check_floors(worker, seed, 11)):
            turns += [turn.data for turn in game.turns]
    return turns


PLAYER, PACE = 0, 1 / 30


class Match:
    """The player runs after the next enemy and shoots at him now and then."""

    def __init__(self, worker, level, seed, infection):
        self.game, self.infection, self.way = Game(worker, 1, 100), infection, []
        self.arrival = [float(value) for value in ARRIVALS[level][:3]]
        self.game.tell(START, "6I3f", level, seed, infection, 9, 4, 1, *self.arrival)
        self.game.arrive(*self.arrival)

    def hunt(self, number):
        """Which way he runs, and whether he shoots."""
        game = self.game
        me, *others = game.turns[-1].fighters
        enemies = [it for it in others if it.alive and not (self.infection and it.infected == me.infected)]
        if game.status["dead"] or not enemies:
            return 0.0, 0.0
        here = game.walker[:3]
        enemy = min(enemies, key=lambda it: math.dist(it[:3], here))
        if number % 20 == 0 and math.dist(enemy[:3], here) < 15:
            game.status |= {"shells": 50}
            game.fire((here[0], here[1] + 1.5, here[2]), (enemy.x, enemy.y + .94, enemy.z))
        if number % 30 == 0:
            self.way = list(struct.iter_unpack("<3f", game.worker.ask(way(1, here, enemy[:3], .32))[8:]))
        while self.way and math.dist(self.way[0][::2], here[::2]) < .4:
            self.way.pop(0)
        if not self.way:
            return 0.0, 0.0
        x, z = self.way[0][0] - here[0], self.way[0][2] - here[2]
        return x / math.hypot(x, z), -z / math.hypot(x, z)

    def play(self, ticks):
        for number in range(ticks):
            turn = self.game.step(PACE, *self.hunt(number))
            if turn.started:
                self.game.arrive(*(turn.status[axis] for axis in "xyz"))
                self.way = []


def check_steps(turns):
    """Nobody runs too fast, comes back too soon, or is drawn elsewhere."""
    gone = {}
    for before, after in zip(turns, turns[1:]):
        for number, (a, b) in enumerate(zip(before.fighters, after.fighters)):
            if a.alive and not b.alive:
                gone[number] = after.left
            elif number in gone and b.alive:
                assert abs(gone.pop(number) - after.left - 2.5) < .05, "wrong time until a fighter is back"
            elif number != PLAYER and a.alive:
                pace = (6.7 if b.infected else 4.8) * PACE
                assert math.hypot(a.x - b.x, a.z - b.z) < pace + .001 and abs(a.y - b.y) < .46, "too long a step"
            for infected, group in enumerate((ENEMY, MUTANT)):
                # Whoever falls or turns in a tick is only drawn like that in the next one.
                it = after.drawn.get((group, number - 1))
                there = (a.alive or b.alive) and infected in (a.infected, b.infected)
                assert not it or not it.shown or there and math.dist(it[3:6], b[:3]) < .061, "a ghost"


def check_match(seed, level, infection):
    """Play a match, and check what the bots do. Returns the replies."""
    with Worker() as worker:
        scene = Scene(worker.ask(order(seed, level, level)))
        match = Match(worker, level, seed, infection)
        match.play(1800)
        minds = worker.ask(struct.pack("<3I", PROTOCOL, 11, 100))
        assert minds[:4] == bytes(4) and worker.ask(struct.pack("<4I", PROTOCOL, 6, 100, 1))[:4] == REFUSED, "saved"
        match.game.check()
    turns = match.game.turns[:-1]
    check_steps(turns)
    deaths = [sum(a.fighters[i].alive > b.fighters[i].alive for a, b in zip(turns, turns[1:])) for i in range(6)]
    last = turns[-1]
    assert [it.deaths for it in last.fighters] == deaths and 5 < sum(it.frags for it in last.fighters) <= sum(deaths)
    assert sum(len(turn.volleys) for turn in turns) > 20, "too lazy bots"
    if infection:
        assert last.left == 0 and all(it.infected for it in last.fighters), "an outbreak without an end"
    boxes = furniture(scene)
    for x, y, z, *_ in (it for turn in turns[1::25] for it in turn.fighters[1:] if it.alive):
        # What counts for a cell of the grid is its middle, which can be 20 cm away.
        near = [(max(x0 - x, x - x1, z0 - z, z - z1), *up) for (x0, x1), up, (z0, z1) in boxes]
        assert any(aside < .201 and abs(top - y) < .46 for aside, _, top in near), "a bot in the air"
        assert not any(aside < 0 and low < y + 1.6 and top > y + .56 for aside, low, top in near), \
            "a bot in the furniture"
    return [turn.data for turn in turns] + [minds]


def check_refusals():
    """A game goes on after each malformed request. Returns how many there were."""
    here = [float(value) for value in ARRIVALS[0][:3]]
    with Worker() as worker:
        Scene(worker.ask(order(0, 0)))
        Scene(worker.ask(order(1, 0, place=2)))
        game = Game(worker, 1, 100)
        game.tick(1 / 60, *here)
        turn = game.request(TICK, "4fI", 1 / 60, *here, 0)

        def strange(**changes):
            game.status |= changes
            request = game.request(TICK, "4fI", 1 / 60, *here, 0)
            game.status = dict(game.turns[-1].status)
            return request

        bad = [turn[:-4], turn + bytes(4), game.request(0), game.request(11),
               game.request(TICK, "4fI", 1 / 60, *here, 1), game.request(TICK, "4fI", math.nan, *here, 0),
               game.request(TICK, "4fI", 1 / 60, 0.0, math.inf, 0.0, 0),
               strange(weapon=8), strange(shells=1000), strange(axe=2), strange(health=math.nan),
               *(game.request(BEGIN, "5I3f", *rules, *here) for rules in (
                   (6, 0, 0, 0, 0), (SURVIVAL, 0, LEVELS, 0, 0), (SURVIVAL, 0, 0, 4, 0), (SURVIVAL, 0, 0, 0, 1000))),
               *(game.request(START, "6I3f", *rules, *here) for rules in (
                   (LEVELS, 0, 0, 0, 1, 1), (0, 0, 0, 30, 1, 1), (0, 0, 0, 0, 5, 1), (0, 0, 0, 0, 1, 3))),
               game.request(USE, "3f", *here[:2], math.nan), game.request(CHOOSE, "I3f", 5, *here),
               game.request(HARM, "2If", 0, 0, 1.0), game.request(HEAR, "I4f", 0, *here, 9.0),
               game.request(ARRANGE, "I7f", 0, *here, *[0.0] * 4), struct.pack("<3I", PROTOCOL, 11, 100),
               struct.pack("<4I", PROTOCOL, 6, 101, 1), struct.pack("<4I", PROTOCOL, 6, 100, 3), forget(3), survey(3),
               struct.pack("<3I", PROTOCOL, 8, 1), struct.pack("<4I", PROTOCOL, 9, 1, 1), way(3, here, here, .3)]
        # A game that nobody has begun, one on a level that is gone, and one on a level of something else.
        for session, place in ((101, 1), (100, 3), (100, 2)):
            bad.append(struct.pack("<4I", PROTOCOL, 5, session, place) + turn[16:])
        for number, request in enumerate(bad):
            assert worker.ask(request)[:4] == REFUSED, f"accepted malformed request {number}"
            game.tick(1 / 60, *here)
    return len(bad)


def main():
    good, level = request(0), order(0, 0)
    malformed = [b"", good[:-4], good + bytes(4), struct.pack("<I", 1) + good[4:], good[:4] + struct.pack("<I", 9),
                 level[:-4], level + bytes(4), order(0, LEVELS), order(0, 0, LEVELS), forget(1)]
    replies = ask([request(seed) for seed in SEEDS] + malformed)
    for reply in replies[len(SEEDS):]:
        assert reply[:4] == REFUSED, "accepted a malformed request"

    campaigns = replies[:len(SEEDS)]
    for reply in campaigns[:10]:
        for level in range(LEVELS):
            check_key(Reply(reply), level)

    digest = hashlib.sha256(b"".join(campaigns)).hexdigest()
    assert digest == CAMPAIGNS_DIGEST, f"other campaigns: {digest}"
    routes = check_routes(1, 1)
    for seed in (0, 1):
        check_scene(campaigns[seed], seed)
    orders = [order(seed, seed) for seed in range(LEVELS)] + [order(9, 1, 1), order(10, RESERVOIR, RESERVOIR)]
    digest = hashlib.sha256(b"".join(ask(orders))).hexdigest()
    assert digest == SCENES_DIGEST, f"other levels: {digest}"
    malformed = len(malformed) + check_refusals()
    for seed in (0, 1):
        check_supplies(campaigns[seed], seed)
    check_lift(0)
    for seed, level in FIGHTS:
        check_stairs(campaigns[seed], seed, level)
    fights = [turn for seed, level in FIGHTS for turn in check_fight(campaigns[seed], seed, level)]
    runs = [turn for seed, level in RUNS for turn in check_run(campaigns[seed], seed, level)]
    trials = [turn for trial in TRIALS for turn in check_trials(*trial)]
    matches = [turn for match in MATCHES for turn in check_match(*match)]
    for name, turns, known in (("fights", fights, FIGHTS_DIGEST), ("runs", runs, RUNS_DIGEST),
                               ("challenges", trials, TRIALS_DIGEST), ("matches", matches, MATCHES_DIGEST)):
        digest = hashlib.sha256(b"".join(turns)).hexdigest()
        assert digest == known, f"other {name}: {digest}"
    print(f"Passed: {len(SEEDS)} known campaigns, {len(orders)} known levels, {routes} shortest routes, "
          f"{len(FIGHTS)} known fights, {len(RUNS)} known runs, {len(TRIALS)} known sets of challenges, "
          f"{len(MATCHES)} known matches, {malformed} bad requests refused")


if __name__ == "__main__":
    main()
