"""Finds the controls of a VCL form by their names in the form's .dfm file.

VCL does not give Windows UI Automation the component names (EdtSukunimi ...),
and labels (TLabel) are not windows at all, so an edit box has no name that a
test could use.  The .dfm file has every control's name and position, though:
this module reads them and matches them to the controls UI Automation sees by
position and size.  Positions in a .dfm are relative to the parent control; the
form can move controls at run time (FormResize), so the match looks for the
shift that lines up the most controls, and a control that moved on its own is
simply not found.
"""

import re
from collections import Counter

TOLERANCE = 3


def read_dfm(path):
    """{name: (class, left, top, width, height)} with left/top relative to the form's
    client area (parent positions added), for every control that has a position."""
    with open(path, encoding='utf-8-sig', errors='replace') as f:
        lines = f.read().splitlines()
    out, stack = {}, []          # stack of [name, class, left, top, width, height]
    for line in lines:
        s = line.strip()
        m = re.match(r'(?:object|inherited) (\w+): (\w+)', s)
        if m:
            stack.append([m.group(1), m.group(2), 0, 0, 0, 0])
            continue
        if s == 'end' and stack:
            name, cls, left, top, width, height = stack.pop()
            if len(stack) >= 1 and width:
                px = sum(o[2] for o in stack[1:])
                py = sum(o[3] for o in stack[1:])
                out[name] = (cls, left + px, top + py, width, height)
            continue
        m = re.match(r'(Left|Top|Width|Height) = (-?\d+)$', s)
        if m and stack:
            stack[-1][{'Left': 2, 'Top': 3, 'Width': 4, 'Height': 5}[m.group(1)]] = int(m.group(2))
    return out


def match(dfm, controls):
    """{dfm name: control} for controls (pywinauto wrappers) that line up with the
    .dfm: the shift from .dfm to screen coordinates is the one shared by most
    (control, .dfm entry) pairs of the same size."""
    rects = [(c, c.rectangle()) for c in controls]
    shifts = Counter()
    for name, (_, left, top, width, height) in dfm.items():
        for c, r in rects:
            if abs(r.width() - width) <= TOLERANCE and abs(r.height() - height) <= TOLERANCE:
                shifts[(r.left - left, r.top - top)] += 1
    if not shifts:
        return {}
    (dx, dy), _ = shifts.most_common(1)[0]
    out = {}
    for name, (_, left, top, width, height) in dfm.items():
        for c, r in rects:
            if (abs(r.left - dx - left) <= TOLERANCE and abs(r.top - dy - top) <= TOLERANCE
                    and abs(r.width() - width) <= TOLERANCE):
                out[name] = c
                break
    return out
