"""Check the Rattle worker without the game.

CAMPAIGNS_DIGEST covers the campaigns for SEEDS, SCENES_DIGEST a built level of some of them, FIGHTS_DIGEST what
the enemies do in two of these levels, and MATCHES_DIGEST two matches against bots. They come from builds that
were compared with the C++ code that the worker has replaced. Since then, a long search for a way takes several
ticks, and nobody gets stuck on stairs any longer. Change them only on purpose: the same seed then gives another
campaign, or the enemies and bots act in another way.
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
PROTOCOL = 11  # as in RattleLink.h
SEEDS = range(200)
CAMPAIGNS_DIGEST = "590fa57e5a52b4e8d39c0ce39456801769f38207d95df76dd185f1667ec52633"
SCENES_DIGEST = "09765e75f8387628b85c68a0ee94ba020e1905def5c9f925b05133b567e58c8e"
FIGHTS = (0, 2), (2, 4)  # the seed and the level
FIGHTS_DIGEST = "3d9899f52c1251ea5ab0c8a9e9ebe497d085844f76c7ea4dc8e6eb8b7506fef2"
LEVELS, KEYCARD, FISH, RESERVOIR, STOREY = 9, 14, 12, 6, 10.4
MATCHES = (0, RESERVOIR, False), (1, 2, True)  # the seed, the level, and whether the fallen turn into mutants
MATCHES_DIGEST = "6eae10a07b84f24a907ef72b1ffb2817c3a8e845bef86bc8084048a8e51522b4"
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
PARTS = (2, 7, 1, 8, 8, 8, 7, 7, 10, 14, 11, 14, 15, 19, 9, 9, 8, 7, 9, 16, 7, 4, 6, 4, 5, 5, 12, 7, 4, 2, 22, 25)
SOLIDS, BLOCKS, TEXTS, ROOM, POD, DOOR, PUMP = {4, 5}, {6, 7}, {14, 15, 16}, 0, 26, 29, 31
VISIBLE = {1, 2, 3, *range(8, 18)}  # what is left out until a level is loaded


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
    return struct.pack("<3I", PROTOCOL, 7, place)


def way(place, start, goal, radius):
    return struct.pack("<3I7f", PROTOCOL, 3, place, *start, *goal, radius)


class Scene:
    """A built level."""

    def __init__(self, data):
        assert data[:4] == bytes(4), data[4:].decode(errors="replace")
        self.data, self.at = data, 4
        parts = self.words(self.words(1)[0])
        self.parts, self.obstacles, self.panels, self.pods = [], [], [], []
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
            elif kind in SOLIDS:
                centre, size = as_vectors(part[2:])
                self.obstacles.append([(single(c - s / 2), single(c + s / 2)) for c, s in zip(centre, size)])
            elif kind in BLOCKS:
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
    boxes = furniture(scene)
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


# What can happen to the enemies.
TICK, WOUND, REACT, BLAST, BREAK_OUT, CALL = range(1, 7)
DYING, DEAD, TRAVERSE = 4, 5, 7
AROUND = (1.1, 0), (.8, .8), (0, 1.1), (-.8, .8), (-1.1, 0), (-.8, -.8), (0, -1.1), (.8, -.8)


def unseen(count):
    """The state of a level at the start: everybody is about to set out from his post, and nothing flies."""
    enemy = struct.pack("<23I", *[0] * 7, 1, *[0] * 15)
    return struct.pack("<2IfI", 0, 0, 1, count) + count * enemy + bytes(8 * 40)


def event(kind, action, values, place, moved):
    """The start of a request about something that happens on a level."""
    data = struct.pack("<3I", PROTOCOL, kind, action)
    data += b"".join(struct.pack("<I" if isinstance(value, int) else "<f", value) for value in values)
    return data + struct.pack("<2I", place, len(moved)) + b"".join(struct.pack("<I6f", *box) for box in moved)


def dispatch(level, action, *values, state=b"", place=1, moved=()):
    """A request about the enemies of a level. Without a state, they are as in the last reply."""
    return event(5, action, values, place, moved) + struct.pack("<I4fI", level, 1, 1, 1, 0, bool(state)) + state


def raised(scene):
    """The panels of the doors of a level when all of them are open."""
    return [(panel, x0, y0 + 3.5, z0, x1, y1 + 3.5, z1)
            for panel in scene.panels for (x0, x1), (y0, y1), (z0, z1) in [scene.obstacles[panel]]]


def furniture(scene):
    """The obstacles of a level without the panels."""
    panels = set(scene.panels)
    return [box for i, box in enumerate(scene.obstacles) if i not in panels]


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


Enemy = collections.namedtuple("Enemy", "mode at placed health")


class Fight(Report):
    """What has happened in a dispatch, and what the enemies are like after that."""

    def __init__(self, data, count):
        super().__init__(data)
        self.answer, self.damage = self.take("If")
        self.maybe("3f")
        self.heard, self.bursts, self.falls, self.wounds = map(self.all, ("I3f2I", "4f", "I3f", "3fI"))
        self.noise, self.waves, self.boss, self.boss_health = self.take("f2If")
        self.enemies = [self.enemy() for _ in range(count)]
        self.shots = [self.take("8f2I") + self.maybe("3I12f") for _ in range(8)]
        self.end()

    def enemy(self):
        numbers = self.take("I4f5I6f2I4f")
        fresh, points = self.take("2I")
        self.take(f"{3 * points * fresh}f")  # the way ahead, if it is a new one
        self.maybe("3I18f")
        return Enemy(mode=numbers[0], at=numbers[1:4], placed=numbers[6], health=numbers[14])


def levels_of(rooms, places):
    """The levels that some places belong to. A fish can be below the floor of its room."""
    rooms = [(*as_floats(room[1:6] + room[36:37]), room[6]) for room in rooms]
    return [min((max(base - y, y - roof, 0), level) for x0, x1, z0, z1, roof, base, level in rooms
                if x0 <= x <= x1 and z0 <= z <= z1)[1] for x, y, z in places]


def troop(reply, scene, level):
    """The numbers of a level's enemies and their posts."""
    posts = [as_floats(patrol[:3]) for patrol in scene.patrols]
    return zip(*((i, posts[i]) for i, home in enumerate(levels_of(reply.rooms, posts)) if home == level))


def fight(level, posts, pod):
    """The requests of a battle. The player turns up beside one enemy after another, shoots at them and blows up
    everybody around. Then he waits for what is in an incubator."""
    requests = []
    for k in range(0, len(posts), 10):
        x, y, z = posts[k]
        for t in range(64):
            dx, dz = AROUND[t // 8]
            requests.append(dispatch(level, TICK, x + dx, y, z + dz, 1 / 60))
            if t % 12 == 5:
                requests.append(dispatch(level, REACT, x + dx, y + 1.5, z + dz, -dx, -.6, -dz, 6.0))
                requests.append(dispatch(level, WOUND, (k + t // 12) % len(posts), 45.0))
        requests.append(dispatch(level, BLAST, x, y + .5, z, 40.0, 2000.0))
    room, *numbers, mature = pod
    centre, forward, landing = as_vectors(numbers)
    requests.append(dispatch(level, BREAK_OUT, room, *centre, *forward, *landing, mature))
    return requests + [dispatch(level, TICK, *(a + 6 * b for a, b in zip(landing, forward)), 1 / 60)] * 240


def check_bodies(boxes, enemies, posts, breeds):
    """Nobody walks into anything that is higher than a step."""
    for enemy, post, breed in zip(enemies, posts, breeds):
        if enemy.mode in (DYING, DEAD, TRAVERSE) or math.dist(enemy.at, post) < .1:
            continue
        (x, y, z), half, height = enemy.at, breed[7] - .001, breed[8]
        assert not any(low < y + height and top > y + .461 and x0 < x + half and x1 > x - half
                       and z0 < z + half and z1 > z - half
                       for (x0, x1), (low, top), (z0, z1) in boxes), "an enemy in the furniture"


def check_fight(campaign, seed, level):
    """Fight in a level, and then call up some waves there. Returns the replies."""
    reply = Reply(campaign)
    scene = Scene(ask([order(seed, level)])[0])
    mine, posts = troop(reply, scene, level)
    count = len(posts)
    breeds = [BREEDS[-1 if reply.spawns[i][8] else reply.spawns[i][0]] for i in mine]
    pod = next(pod for pod in scene.pods if reply.rooms[pod[0]][6] == level and not pod[-1])
    arrival = [float(value) for value in ARRIVALS[level][:3]]

    start = {"state": unseen(count), "moved": raised(scene)}
    bad = [dispatch(level, TICK, *arrival, .1), dispatch(level, TICK, *arrival, .1, state=unseen(count - 1)),
           dispatch(level, TICK, *arrival, .1, state=unseen(count)[:-4]), dispatch(level, 7, **start),
           dispatch(level, TICK, *arrival, .1, place=2, **start), dispatch(level, WOUND, count, 1.0, **start),
           dispatch(level, CALL, *arrival, 0, 0, **start),
           dispatch(level, TICK, *arrival, .1, state=unseen(count), moved=[(len(scene.obstacles), *[0] * 6)])]
    battle = [dispatch(level, TICK, *arrival, 0.0, **start), *fight(level, posts, pod)]
    waves = [[dispatch(level, CALL, *arrival, number, 0)] + [dispatch(level, TICK, *arrival, 1 / 60)] * 200
             for number in (3, 5)]
    _, *replies = ask([order(seed, level), *bad, *battle, *itertools.chain(*waves)])
    for reply in replies[:len(bad)]:
        assert reply[:4] == REFUSED, "accepted a malformed request"
    replies = replies[len(bad):]
    turns = [Fight(reply, count) for reply in replies]

    for enemy, post, breed in zip(turns[0].enemies, posts, breeds):
        assert enemy.placed and enemy.at == post and enemy.health == breed[6], "an enemy away from its post"
    modes = {enemy.mode for turn in turns for enemy in turn.enemies}
    assert modes == set(range(8)), f"only the modes {modes}"
    assert sum(turn.damage for turn in turns) > 0 and any(turn.bursts for turn in turns), "too easy a fight"
    boxes = furniture(scene)
    for turn in turns[1:len(battle) - 241:25]:
        check_bodies(boxes, turn.enemies, posts, breeds)

    # The third wave has some more enemies, and the fifth one a boss.
    for turn, boss in zip(turns[len(battle)::201], (False, True)):
        called = [enemy.at for enemy in turn.enemies if enemy.placed]
        assert len(called) == turn.answer == 8 and (turn.boss > 0) == boss, "a wave of the wrong size"
        assert all(2.7 < math.dist(at, arrival) < 14.1 for at in called), "a wave in the wrong place"
        assert all(math.dist(a, b) > 1.79 for a, b in itertools.combinations(called, 2)), "a crowd"
    return replies


def check_stairs(campaign, seed, level):
    """The guard of a stairwell sees the player and follows him to the next storey."""
    reply = Reply(campaign)
    scene = Scene(ask([order(seed, level)])[0])
    mine, posts = troop(reply, scene, level)
    wells = [as_floats(room[1:5] + room[36:37]) for room in reply.rooms if room[38] and room[6] == level]
    guard = next(k for k, (x, y, z) in enumerate(posts) if not reply.spawns[mine[k]][8] and any(
        x0 <= x <= x1 and z0 <= z <= z1 and abs(y - base) < .1 for x0, x1, z0, z1, base in wells))
    x, y, z = posts[guard]
    start = dispatch(level, TICK, x + 1.1, y, z, 0.0, state=unseen(len(posts)), moved=raised(scene))
    beside, above = (dispatch(level, TICK, x + dx, y + dy, z, 1 / 60) for dx, dy in ((1.1, 0), (0, STOREY)))
    last = Fight(ask([order(seed, level), start, *[beside] * 30, *[above] * 1000])[-1], len(posts))
    assert last.enemies[guard].at[1] > y + STOREY - .1, "a guard who can't climb stairs"


# What can happen in a deathmatch, the groups of what is drawn there, and the player's number.
START, STEP, HEAR, HARM, FALL, ARRANGE, ASK = range(1, 8)
BOT, MUTANT = 0, 1
PLAYER = 0
PACE = 1 / 30


def bout(action, *values, place=1, moved=()):
    """A request about a deathmatch."""
    return event(6, action, values, place, moved)


Fighter = collections.namedtuple("Fighter", "x y z alive infected frags deaths")


class Turn(Report):
    """What has happened in a match, and what can be seen of it after that."""

    def __init__(self, data):
        super().__init__(data)
        self.damage, = self.take("f")
        self.maybe("3f")
        self.carrier, = self.take("I")
        self.falls, self.steps, self.items, self.shots = map(self.all, ("2I", "I3f", "I", "2I9f"))
        self.started = self.maybe("f")
        self.kit = self.maybe("2f13I")
        self.left, self.changing = self.take("2f")
        self.fighters = [Fighter(*it) for it in self.all("3f2IiI")]
        self.drawn = {it[:2]: it[2:] for it in self.all("5I12f")}
        self.end()


def aim(who, at):
    """The way from the eyes of a fighter to the chest of another one."""
    return at.x - who.x, at.y - who.y - .56, at.z - who.z


class Match:
    """Takes the part of the game in a match. The player runs after the next enemy and shoots at him now and then.
    Nothing but another fighter stops a shot."""

    def __init__(self, worker, scene, level, seed, infection):
        self.worker, self.infection, self.turns = worker, infection, []
        self.feet = [float(value) for value in ARRIVALS[level][:3]]
        self.kit, self.dead, self.way = (100.0, 0.0, *[0] * 13), False, []
        self.tell(START, level, seed, infection, 9, 4, 1, *self.feet, moved=raised(scene))

    def tell(self, *what, **where):
        turn = Turn(self.worker.ask(bout(*what, **where)))
        self.turns.append(turn)
        self.kit = turn.kit or self.kit
        if turn.started:
            self.feet, self.dead, self.way = turn.fighters[PLAYER][:3], False, []
        return turn

    def shoot(self, who, forward, damage):
        """Tells everybody of a shot, and wounds the first one in its way."""
        fighters = self.turns[-1].fighters
        struck = []
        for victim, it in enumerate(fighters):
            line = aim(fighters[who], it)
            ahead = sum(a * b for a, b in zip(line, forward))
            if victim != who and it.alive and ahead > 0 and sum(a * a for a in line) - ahead * ahead < .16:
                struck.append((ahead, victim))
        self.tell(HEAR, who, *fighters[who][:3], 47.0)
        if struck:
            hurt = self.tell(HARM, min(struck)[1], who + 1, damage, 0).damage
            self.kit = self.kit[0] - hurt, *self.kit[1:]
            if self.kit[0] <= 0 and not self.dead:
                self.dead = True
                self.tell(FALL, who + 1)

    def hunt(self, number):
        me, *others = self.turns[-1].fighters
        enemies = [it for it in others if it.alive and not (self.infection and it.infected == me.infected)]
        if self.dead or not enemies:
            return
        enemy = min(enemies, key=lambda it: math.dist(it[:3], me[:3]))
        line = aim(me, enemy)
        distance = math.hypot(*line)
        if number % 20 == 0 and distance < 15:
            self.shoot(PLAYER, [part / distance for part in line], 40.0)
        if number % 30 == 0:
            answer = self.worker.ask(way(1, self.feet, enemy[:3], .32))
            self.way = list(struct.iter_unpack("<3f", answer[8:]))
        while self.way and math.dist(self.way[0], self.feet) < 5 * PACE:
            self.feet = self.way.pop(0)
        if self.way:
            part = 5 * PACE / math.dist(self.way[0], self.feet)
            self.feet = [a + (b - a) * part for a, b in zip(self.feet, self.way[0])]

    def play(self, ticks):
        for number in range(ticks):
            turn = self.tell(STEP, PACE, 0.0, *self.feet, 0.0, self.dead, *self.kit)
            for who, _, *numbers in turn.shots:
                self.shoot(who, numbers[3:6], 18.0)
            self.hunt(number)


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
            for group in (BOT, MUTANT):
                shown, _, _, *origin = after.drawn.get((group, number - 1), (0,) * 6)[:6]
                there = b.alive and b.infected == group and math.dist(origin, b[:3]) < .061
                assert there or not shown, "a ghost"


def check_refusals(worker, scene, level, seed):
    """A match with two bots goes on after each malformed request."""
    here = [float(value) for value in ARRIVALS[level][:3]]
    turn = STEP, PACE, 0.0, *here, 0.0, 0, 100.0, 0.0, *[0] * 13
    assert worker.ask(bout(*turn))[:4] == REFUSED, "a match that nobody has started"
    Turn(worker.ask(bout(START, level, seed, 0, 0, 1, 1, *here)))
    for bad in (bout(0), bout(8), bout(*turn)[:-4], bout(*turn) + bytes(4), bout(*turn[:-1], 8), bout(*turn, place=2),
                bout(START, LEVELS, seed, 0, 0, 1, 1, *here), bout(START, level, seed, 0, 30, 1, 1, *here),
                bout(START, level, seed, 0, 0, 5, 1, *here), bout(START, level, seed, 0, 0, 1, 3, *here),
                bout(HEAR, 3, *here, 9.0), bout(HARM, 3, 0, 1.0, 0), bout(HARM, 0, 4, 1.0, 0), bout(FALL, 4),
                bout(ARRANGE, 3, *here, *[0.0] * 4), bout(ASK, moved=[(len(scene.obstacles), *[0.0] * 6)])):
        assert worker.ask(bad)[:4] == REFUSED, "accepted a malformed request"
        assert len(Turn(worker.ask(bout(*turn))).fighters) == 3, "a match with others"


def check_match(seed, level, infection):
    """Play a match, and check what the bots do. Returns the replies."""
    with Worker() as worker:
        scene = Scene(worker.ask(order(seed, level, level)))
        check_refusals(worker, scene, level, seed)
        match = Match(worker, scene, level, seed, infection)
        match.play(1800)
        minds = worker.ask(bout(ASK))
    turns = match.turns
    check_steps(turns)
    frags, deaths = [0] * 6, [0] * 6
    for victim, shooter in (fall for turn in turns for fall in turn.falls):
        deaths[victim] += 1
        if shooter:
            frags[shooter - 1] += 1
    last = turns[-1]
    assert [(it.frags, it.deaths) for it in last.fighters] == list(zip(frags, deaths)), "wrong standings"
    assert sum(frags) > 5 and len({shot[1] for turn in turns for shot in turn.shots}) > 1, "too lazy bots"
    assert sum(turn.carrier > 0 for turn in turns) == infection, "a wrong number of carriers"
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
    for seed, level in FIGHTS:
        check_stairs(campaigns[seed], seed, level)
    turns = [turn for seed, level in FIGHTS for turn in check_fight(campaigns[seed], seed, level)]
    digest = hashlib.sha256(b"".join(turns)).hexdigest()
    assert digest == FIGHTS_DIGEST, f"other fights: {digest}"
    turns = [turn for match in MATCHES for turn in check_match(*match)]
    digest = hashlib.sha256(b"".join(turns)).hexdigest()
    assert digest == MATCHES_DIGEST, f"other matches: {digest}"
    print(f"Passed: {len(SEEDS)} known campaigns, {len(orders)} known levels, {routes} shortest routes, "
          f"{len(FIGHTS)} known fights, {len(MATCHES)} known matches, {len(malformed)} bad requests refused")


if __name__ == "__main__":
    main()
