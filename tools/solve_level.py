#!/usr/bin/env python3
"""Push-based Sokoban solver with reverse-pull dead-square pruning.

This is a development tool for checking the converted levels; it is not
part of the game binary.

Usage:
    python3 tools/solve_level.py levels/038.xsb [--limit N]
"""
from __future__ import annotations

import argparse
import heapq
from collections import deque
from functools import lru_cache


DIRS = {'U': (0, -1), 'R': (1, 0), 'D': (0, 1), 'L': (-1, 0)}
DIR_LIST = list(DIRS.items())


def parse(path):
    rows = [line.rstrip("\n") for line in open(path) if line.strip("\n")]
    width = max(len(r) for r in rows)
    rows = [r.ljust(width) for r in rows]
    walls = set()
    goals = set()
    boxes = set()
    player = None
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch == '#':
                walls.add((x, y))
            elif ch in '.*+':
                goals.add((x, y))
                if ch == '*':
                    boxes.add((x, y))
                if ch == '+':
                    player = (x, y)
            elif ch == '$':
                boxes.add((x, y))
            elif ch == '@':
                player = (x, y)
    return walls, goals, frozenset(boxes), player, width, len(rows)


def dead_squares(walls, goals, width, height):
    """Cells from which a box can never be pulled to any goal."""
    reachable = set(goals)
    q = deque(goals)
    while q:
        bx, by = q.popleft()
        for _, (dx, dy) in DIR_LIST:
            # Pull the box from (bx,by) to (bx-dx, by-dy); the player
            # must stand two cells behind the box.
            nx, ny = bx - dx, by - dy
            px, py = bx - 2 * dx, by - 2 * dy
            if not (0 <= nx < width and 0 <= ny < height):
                continue
            if not (0 <= px < width and 0 <= py < height):
                continue
            if (nx, ny) in walls or (px, py) in walls:
                continue
            if (nx, ny) not in reachable:
                reachable.add((nx, ny))
                q.append((nx, ny))
    return {(x, y) for y in range(height) for x in range(width)
            if (x, y) not in walls and (x, y) not in reachable}


def reachable(start, walls, boxes, width, height):
    seen = {start}
    q = deque([start])
    while q:
        x, y = q.popleft()
        for _, (dx, dy) in DIR_LIST:
            p = (x + dx, y + dy)
            if p in seen or p in walls or p in boxes:
                continue
            if 0 <= p[0] < width and 0 <= p[1] < height:
                seen.add(p)
                q.append(p)
    return seen


def make_heuristic(goals):
    @lru_cache(maxsize=200000)
    def h(boxes):
        return sum(min(abs(bx - gx) + abs(by - gy) for gx, gy in goals)
                   for bx, by in boxes)

    return h


def walk_path(start, end, walls, boxes, width, height):
    q = deque([start])
    prev = {start: None}
    while q:
        p = q.popleft()
        if p == end:
            break
        for _, (dx, dy) in DIR_LIST:
            np = (p[0] + dx, p[1] + dy)
            if np in prev or np in walls or np in boxes:
                continue
            if 0 <= np[0] < width and 0 <= np[1] < height:
                prev[np] = p
                q.append(np)
    if end not in prev:
        return None
    p = end
    out = []
    while prev[p] is not None:
        out.append(p)
        p = prev[p]
    out.reverse()
    return out


def solve(path, limit=3000000):
    walls, goals, boxes, player, width, height = parse(path)
    dead = dead_squares(walls, goals, width, height)
    h = make_heuristic(goals)
    start = (boxes, player)
    best = {start: 0}
    parent = {}
    pq = [(h(boxes), 0, start)]
    expanded = 0

    while pq:
        f, g, state = heapq.heappop(pq)
        if g != best.get(state):
            continue
        bs, p = state
        if bs == goals:
            chunks = []
            cur = state
            while cur in parent:
                prev_state, src, push = parent[cur]
                prev_boxes, prev_player = prev_state
                walk = walk_path(prev_player, src, walls, prev_boxes,
                                 width, height)
                if walk is None:
                    return None
                chunk = []
                px, py = prev_player
                for wx, wy in walk:
                    for name, (dx, dy) in DIR_LIST:
                        if (px + dx, py + dy) == (wx, wy):
                            chunk.append(name)
                            break
                    px, py = wx, wy
                chunk.append(push)
                chunks.append(chunk)
                cur = prev_state
            chunks.reverse()
            return [c for chunk in chunks for c in chunk]

        expanded += 1
        if expanded > limit:
            return None

        reach = reachable(p, walls, bs, width, height)
        for box in bs:
            bx, by = box
            for name, (dx, dy) in DIR_LIST:
                src = (bx - dx, by - dy)
                dst = (bx + dx, by + dy)
                if src not in reach:
                    continue
                if dst in walls or dst in bs or dst in dead:
                    continue
                if not (0 <= dst[0] < width and 0 <= dst[1] < height):
                    continue
                nbs = set(bs)
                nbs.remove(box)
                nbs.add(dst)
                nstate = (frozenset(nbs), box)
                ng = g + 1
                if ng < best.get(nstate, 10 ** 9):
                    best[nstate] = ng
                    parent[nstate] = (state, src, name)
                    heapq.heappush(pq, (ng + h(nstate[0]), ng, nstate))
    return None


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("level")
    parser.add_argument("--limit", type=int, default=3000000)
    args = parser.parse_args()
    result = solve(args.level, args.limit)
    if result is None:
        print("no solution")
    else:
        print(f"moves: {len(result)}")
        print("".join(result))


if __name__ == '__main__':
    main()
