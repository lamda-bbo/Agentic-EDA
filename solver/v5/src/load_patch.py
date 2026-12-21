"""Plan splits near weak sources with measured overload and spare delay."""
from loads import scan


def measure(layout, report):
    with open(layout) as original, open('limits') as limits, open(report) as timing:
        return scan(original, limits, timing)


def drive_choices(path, models, buffers, quota, margin=.51, early=.21, factor=1.22):
    """Select a buffer for each candidate. Its input must be light enough
    for the old source, and its output must tolerate a modest detour.
    """
    result = {}
    for _, net, cell, pin, ratio, _, setup, hold in measure(path, 'before.time'):
        if ratio <= 1 or not margin < float(setup) < 1e3 or not early < float(hold) < 1e3:
            continue
        cap = models.get(cell, {}).get(pin, {}).get('limit', 0)
        if not cap:
            continue
        viable = []
        for option in buffers:
            _, neg, master, a, _, _ = option
            if -neg < 1.22 * ratio * cap + 4.0:
                continue
            if models[master][a].get('cap', cap) + 3.8 > .86 * cap:
                continue
            viable.append(option)
            if -neg >= factor * ratio * cap + 4.0:
                break
        if viable:
            result[net] = viable[-1], viable[0]
        if len(result) >= quota:
            break
    return result
