"""The middle of several runs of `strings cpu`: python3 -I middle.py runs.txt"""
import re, sys
R = {}
for l in open(sys.argv[1]):
    m = re.match(r"(\([abc]\).*?)\s+([\d.]+)\s+([\d.]+)$", l) or re.match(r"(a stroke).*?: ([\d.]+)() us", l)
    if m: R.setdefault(m[1], []).append((float(m[2]), float(m[3] or 0)))
q = lambda v: "%.3f (%.3f to %.3f)" % (sorted(v)[len(v) // 2], min(v), max(v))
print("%-38s %-26s %s" % ("", "one C#1", "9 strings x 2 takes"))
for k, v in R.items(): print("%-38s %-26s %s" % (k, q([a for a, _ in v]), q([b for _, b in v]) if v[0][1] else "us"))
