"""Verify the Crow Lua source used by the optional overlap command trace."""
import hashlib

# Crow revision b340579d94e57e2b43336611b2c4037cff74bb80.
CROW_FILES = {
    'lua/output.lua': 'd3f5dc47f471db50fc00e8cf4f3f102f1175f6e12e5543d7e840cf762c869a5c',
    'lua/asl.lua': '0d707317a7e1a49a0e3f33692665d8559847bbfb1e97642dbf7cfb9d779e7f7d',
    'lua/asllib.lua': '53f0eb5e79128e96b696c4c44960b33c5f0820717d595c6f14764de98a1bf290',
}


def verify_crow(checkout):
    errors = []
    for path, expected in CROW_FILES.items():
        try:
            actual = hashlib.sha256((checkout / path).read_bytes()).hexdigest()
        except OSError:
            errors.append('missing Crow reference file: ' + path)
            continue
        if actual != expected:
            errors.append('Crow reference file changed: ' + path)
    return errors
