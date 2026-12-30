"""lean.py FOLDER: the code that hears, the code that draws the bubble and what they use are made for speed, all the rest for size.

Blood compiles a whole program for speed. This marks, in what `blood build --emit ir` wrote, every function that is neither;
the compiler then keeps those small. The words and the time they take are the same, and the program is a sixth smaller.
The names a panic gives also lose the fingerprint that follows them."""
import glob, re, sys

FAST = re.compile(r'blood\$(ears|dictation\.art|dictation\.app_dictation\.app\.Bubble|std[._]compress)')
STD = re.compile(r"blood\$std")
NAME = re.compile(r'@"?([^"(\s,)]+)')

def calls():
    """What the fast code uses of Blood's own library is made for speed too: sums, copies, the sharing of work between threads."""
    uses, name = {}, None
    for file in glob.glob(sys.argv[1] + "/*.ll"):
        for l in open(file, encoding="utf-8"):
            if l.startswith("define "): name = NAME.search(l).group(1); uses[name] = set()
            elif l.startswith("}"): name = None
            elif name and "@" in l: uses[name].update(n for n in NAME.findall(l) if STD.match(n))
    seen, todo = set(), [n for n in uses if FAST.match(n)]
    while todo:
        n = todo.pop()
        if n in seen: continue
        seen.add(n); todo.extend(uses.get(n, ()))
    return seen

fast = calls()
kept = small = 0
for file in sorted(glob.glob(sys.argv[1] + "/*.ll")):
    lines = open(file, encoding="utf-8", newline="").read().split("\n")
    for i, l in enumerate(lines):
        if l.startswith("define "):
            m = re.match(r"(.*\)) ([^()]*)\{$", l)
            if not m or NAME.search(l).group(1) in fast: kept += 1; continue
            lines[i] = "%s minsize optsize %s{" % (m.group(1), m.group(2).replace("align 64 ", "")); small += 1
        elif 'section ".blood_blame"' in l or "blood_blame" in l and " constant [" in l:
            m = re.match(r'(.*) constant \[\d+ x i8\] c"(.*?)#[0-9a-f]+\\00"(.*)', l)
            if m: lines[i] = '%s constant [%d x i8] c"%s\\00"%s' % (m.group(1), len(re.sub(r"\\[0-9A-F]{2}", "x", m.group(2))) + 1, m.group(2), m.group(3))
    open(file, "w", encoding="utf-8", newline="").write("\n".join(lines))
print("%d functions for speed, %d for size" % (kept, small))
assert small > kept > 100
