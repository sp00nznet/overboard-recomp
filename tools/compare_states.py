"""compare_states.py A.err B.err...: the [state] lines of runs of one --step script, at equal
game times. Prints how many differ and exits 1 if any does, or if the runs share too few."""
import re
import sys


def states(path):
    out = {}
    for line in open(path, errors='replace'):
        m = re.match(r'\[state\] t=(\d+) (.*)', line)
        if m:
            # the second random number is the effects' alone (sparks, foam), drawn once a picture
            out.setdefault(int(m[1]), re.sub(r'(rng=\w+),\w+', r'\1', m[2]))
    return out


first = states(sys.argv[1])
bad = 0
for path in sys.argv[2:]:
    other = states(path)
    both = sorted(first.keys() & other.keys())
    diff = [t for t in both if first[t] != other[t]]
    bad += bool(diff) or len(both) < 10 or len(both) < 0.9 * max(len(first), len(other))
    print(f'{path}: {len(both)} times in both of {len(first)} and {len(other)}, {len(diff)} differ')
    for t in diff[:1]:
        print(f'  t={t}\n  {first[t]}\n  {other[t]}')
sys.exit(bool(bad))
