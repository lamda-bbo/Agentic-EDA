"""Recover space from surplus data-path padding after RC extraction."""
from collections import Counter, defaultdict


def branches(path, master, exclude):
    # Consider only private, interior nets. Keep all clocks and external
    # port names. Any fanout breaks the chain and is left unchanged.
    buffers = set()
    incoming, outgoing = {}, {}
    index = 0
    with open(path) as f:
        for line in f:
            if line.startswith('C '):
                _, name, cell, *_ = line.split()
                if cell == master:
                    buffers.add(name)
            elif line.startswith('N '):
                r = line.split()
                if (index not in exclude and len(r) == 7 and r[2] == '0'
                        and r[3] != 'PIN' and r[5] != 'PIN'):
                    if r[3] in buffers:
                        outgoing[r[3]] = index, r
                    if r[5] in buffers:
                        incoming[r[5]] = index, r
                index += 1
    return incoming, outgoing


def trims(path, master, exclude, threshold, step=.05, reserve=.22, depth=1, span=24.,
          hold=0., memory=0.):
    if threshold <= 0 or not master:
        return {}
    incoming, outgoing = branches(path, master, exclude)
    wanted = {r[1] for table in (incoming, outgoing) for _, r in table.values()}
    timing = {}
    with open('before.time') as stream:
        for line in stream:
            r = line.split()
            if r[0] in wanted:
                timing[r[0]] = tuple(map(float, r[1:]))
    # Compare whole chains. Multiple
    # disjoint edits on one chain draw from the same hold margin.
    candidates = []
    for pad in incoming.keys() & outgoing.keys():
        head = pad
        while incoming[head][1][3] in incoming:
            head = incoming[head][1][3]
            if head == pad:
                raise ValueError('Buffer cycle')
        a, first = incoming[pad]
        stages = []
        u = timing[first[1]]
        length, cap, slew, setup, slack = u[0], u[1], u[3], u[-2], u[-1]
        for _ in range(max(1, min(6, depth))):
            if pad not in outgoing:
                break
            b, second = outgoing[pad]
            v = timing[second[1]]
            length += v[0]
            cap += v[1]
            slew = max(slew, v[3])
            setup = min(setup, v[-2])
            slack = min(slack, v[-1])
            if (length > span or cap > 12 or slew > .055
                    or slack < threshold + step * len(stages) or setup < reserve):
                break
            stages.append((b, pad, second[1]))
            if setup < 1e3 and slack < 1e3:
                candidates.append((-len(stages), -length, a, b, head, tuple(stages), slack))
            pad = second[5]
    # Charge every deletion to all early paths through the stage.
    # A logic gate may separate two edits on the same data path.
    paths = defaultdict(list)
    remaining = []
    if hold > 0:
        with open('pad_paths') as stream:
            for line in stream:
                slack, ram, *nets = line.split()
                credit = float(slack) - (max(memory, hold) if int(ram) else hold)
                for net in nets:
                    if net in wanted:
                        paths[net].append(len(remaining))
                remaining.append(credit)
    changes = {}
    used, counts = set(), Counter()
    with open('bypass', 'w') as f:
        for _, _, a, b, head, stages, slack in sorted(candidates):
            ids = [a] + [k for k, _, _ in stages]
            if used.intersection(ids) or slack < threshold + step*(counts[head]+len(stages)-1):
                continue
            costs = Counter(i for _, _, net in stages for i in paths.get(net, ()))
            if any(remaining[i] < count*step for i,count in costs.items()):
                continue
            for i,count in costs.items():
                remaining[i] -= count*step
            used.update(ids)
            counts[head] += len(stages)
            first = incoming[stages[0][1]][1]
            second = outgoing[stages[-1][1]][1]
            u, p = first[3:5]
            v, q = second[5:]
            print(*ids, file=f)
            print(f' - {first[1]} ( {u} {p} ) ( {v} {q} ) + USE SIGNAL', file=f)
            changes[a] = (stages, ' '.join(first[:5]+second[5:])+'\n')
    return changes
