"""Which DLL is missing when pywinauto does not import (win32ui needs MFC and
the Visual C++ runtime).  Prints one line per DLL; run with the venv's python."""
import ctypes
import os
import sys

site = os.path.join(sys.prefix, 'Lib', 'site-packages')
for name in ('vcruntime140.dll', 'vcruntime140_1.dll', 'msvcp140.dll', 'mfc140u.dll'):
    try:
        ctypes.WinDLL(name)
        print('%-20s found' % name)
    except OSError as e:
        print('%-20s MISSING (%s)' % (name, e))
for rel in (('pythonwin', 'mfc140u.dll'), ('pythonwin', 'win32ui.pyd')):
    path = os.path.join(site, *rel)
    try:
        ctypes.WinDLL(path)
        print('%-20s loads (%s)' % (rel[-1], path))
    except OSError as e:
        print('%-20s does not load (%s): %s' % (rel[-1], path, e))
