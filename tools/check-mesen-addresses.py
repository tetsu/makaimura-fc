"""Check the WRAM addresses that Mesen Lua tests hardcode against a ROM's label file.

The tests read game state with lines such as `local OB_KIND = 0x699f`. When a new
WRAM variable is inserted in the middle of a segment, every later address shifts and
the tests fail in confusing ways. This script matches each `local NAME = 0x6xxx/0x7xxx`
against the label of the same name (also trying an `ap_` prefix) and reports mismatches.

New WRAM variables belong at the end of the WRAM block in src/vrc7a-test.s.

Usage: check-mesen-addresses.py ROM.lbl SUITE.lua [SUITE.lua ...]
"""
import re
import sys


def load_labels(path):
    labels = {}
    with open(path, encoding='ascii', errors='ignore') as f:
        for line in f:
            parts = line.split()
            if len(parts) >= 3 and parts[0] == 'al':
                labels.setdefault(parts[2].lstrip('.'), int(parts[1], 16))
    return labels


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    labels = load_labels(argv[1])
    errors = 0
    for suite in argv[2:]:
        with open(suite, encoding='utf-8', errors='ignore') as f:
            for number, line in enumerate(f, 1):
                match = re.match(r'\s*local\s+(\w+)\s*=\s*0x([0-9a-fA-F]{4})\b', line)
                if not match:
                    continue
                name, address = match.group(1), int(match.group(2), 16)
                if not 0x6000 <= address < 0x8000:
                    continue
                lower = name.lower()
                for candidate in (lower, 'ap_' + lower, lower.replace('ap_', '', 1)):
                    if candidate in labels:
                        if labels[candidate] != address:
                            print(f'{suite}:{number}: {name} = ${address:04X}, '
                                  f'but {candidate} is at ${labels[candidate]:04X}')
                            errors += 1
                        break
    if errors:
        print(f'{errors} stale WRAM address(es). Append new WRAM at the end of src/vrc7a-test.s '
              'or update the tests.')
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
