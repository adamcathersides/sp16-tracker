#!/usr/bin/env python3
"""Usage: tools/v1-capture/port.py v1rel=v2rel ...  (paths relative to src/). Mechanical first pass of a v1 UI file into v2 gui/ (namespaces, include paths, token namespace). Hand-fix after."""
import re, sys, os
V1 = os.path.expanduser('~/Desktop/freesp16/freesp16-extaudio/src/')
V2 = os.path.join(os.getcwd(), 'src') + '/'  # run from the v2 checkout's root
INC = [
    ('"ui/render/', '"gui/render/'), ('"ui/theme/', '"gui/theme/'), ('"ui/widgets/', '"gui/widgets/'),
    ('"ui/shell/Layout.h"', '"gui/core/Layout.h"'), ('"ui/descriptors/', '"gui/core/'),
    ('"ui/ThemeTokens.h"', '"gui/ThemeTokens.h"'), ('"ui/screens/', '"gui/screens/'), ('"ui/shell/', '"gui/core/'),
    ('"io/controllers/ControlSurface.h"', '"hal/Controls.h"'), ('"core/params/ParamSpec.h"', '"params/ParamSpec.h"'),
]
def port(src, dst):
    s = open(V1 + src).read()
    for a, b in INC:
        s = s.replace(a, b)
    s = re.sub(r'\bnamespace ui\b', 'namespace gui', s)
    s = re.sub(r'(?<![\w:])ui::', 'gui::', s)
    s = s.replace('::theme::tokens', '::gui::tokens')
    s = re.sub(r'(?<![\w:])theme::tokens', 'gui::tokens', s)
    s = re.sub(r'\bio::ControlEvent\b', 'hal::ControlEvent', s)
    s = re.sub(r'\bio::Control\b', 'hal::Control', s)
    s = re.sub(r'\bio::kSource', 'hal::kSource', s)
    s = re.sub(r'\bcore::ParamSpec\b', 'params::ParamSpec', s)
    os.makedirs(os.path.dirname(V2 + dst), exist_ok=True)
    open(V2 + dst, 'w').write(s)
    print('ported', src, '->', dst)
for pair in sys.argv[1:]:
    a, b = pair.split('=')
    port(a, b)
