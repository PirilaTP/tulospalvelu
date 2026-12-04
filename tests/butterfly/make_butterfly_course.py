#!/usr/bin/env python3
"""Turns the H75 course in radat1.xml into a butterfly course for the second badge tests (issue #95).

Control 151 is visited twice:  77 151 170 155 151 146 84 80 56 100 444

Usage: python make_butterfly_course.py <competition folder>
Edits radat1.xml in that folder in place; keep a copy of the original.
"""
import codecs
import os
import re
import sys

path = os.path.join(sys.argv[1], "radat1.xml")
raw = open(path, "rb").read()
bom = raw.startswith(codecs.BOM_UTF8)
text = raw.decode("utf-8-sig")
m = re.search(r"<Course>\s*<CourseName>H75</CourseName>.*?</Course>", text, re.S)
if not m:
    sys.exit("course H75 not found")
old = m.group(0)
codes = [77, 151, 170, 155, 151, 146, 84, 80, 56, 100, 444]
legs = [219, 406, 231, 600, 300, 198, 610, 123, 379, 228, 121]
controls = "".join(
    "\t\t\t<CourseControl>\n\t\t\t\t<Sequence>%d</Sequence>\n\t\t\t\t<ControlCode>%d</ControlCode>\n"
    "\t\t\t\t<LegLength>%d</LegLength>\n\t\t\t</CourseControl>\n" % (i + 1, k, l)
    for i, (k, l) in enumerate(zip(codes, legs)))
first = old.index("\t\t\t<CourseControl>")
last = old.rindex("</CourseControl>") + len("</CourseControl>\n")
new = old[:first] + controls + old[last:]
new = re.sub(r"<CourseLength>\d+</CourseLength>", "<CourseLength>%d</CourseLength>" % sum(legs), new)
if "\r\n" in text:
    new = new.replace("\r\n", "\n").replace("\n", "\r\n")
text = text.replace(old, new)
open(path, "wb").write((codecs.BOM_UTF8 if bom else b"") + text.encode("utf-8"))
print("H75 is now a butterfly course:", codes)
