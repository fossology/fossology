#
# Configuration loader for the application.
# See Copyright Notice in main.py
#

import json


def load_config(path):
    with open(path) as handle:
        return json.load(handle)
