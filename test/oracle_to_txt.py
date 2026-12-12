#!/usr/bin/env python3
"""Turn oracle_parse.py JSON (notes repo, tools/dolby) into the line format oracle_replay reads:
  STEP <command>
  SENT <device-hex> <fourcc> <v1> <v2> ...     (what the DMS sent the effect in that step)
"""
import json, sys

for s in json.load(open(sys.argv[1])):
    print('STEP', s['step'])
    for dev, params in s['changed'].items():
        for cc, v in params.items():
            print('SENT', dev, cc, *v)
