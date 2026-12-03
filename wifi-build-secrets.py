#!/usr/bin/python3

# Pre-build script: turns environment variables into C string defines, so WiFi credentials and
# API URLs/keys can be supplied at build time without being committed to platformio.ini.
#
#   MC_WIFI_SSID          -> WIFI_SSID
#   MC_WIFI_PWD           -> WIFI_PWD
#   MC_HTTP_FORWARD_URL   -> HTTP_FORWARD_URL
#   MC_HTTP_FORWARD_AUTH  -> HTTP_FORWARD_AUTH
#
# A variable that is unset (or empty) adds nothing, so the firmware's own default applies.
# Don't also define these macros in build_flags: those are added after this script runs and
# would override the value from here. Values may contain spaces, quotes, $ etc.
# Note: the values end up in the firmware image, and in the output of `pio run -v`.

import os

Import("env")

SECRETS = {
    "MC_WIFI_SSID": "WIFI_SSID",
    "MC_WIFI_PWD": "WIFI_PWD",
    "MC_HTTP_FORWARD_URL": "HTTP_FORWARD_URL",
    "MC_HTTP_FORWARD_AUTH": "HTTP_FORWARD_AUTH",
}


def c_string(value):
    # C string literal, with every non-alphanumeric byte as an octal escape. That leaves nothing
    # for the shell (quotes, spaces) or SCons ($) to interpret on the compiler command line.
    out = []
    for b in value.encode("utf-8"):
        c = chr(b)
        out.append(c if c.isalnum() and b < 0x80 else "\\%03o" % b)
    return '"' + "".join(out) + '"'


def shell_quote(s):
    return "'" + s.replace("'", "'\\''") + "'"


for var, macro in SECRETS.items():
    value = os.environ.get(var, "")
    if not value:
        continue
    # single quotes stop the shell touching the backslashes and quotes of the C string literal
    env.Append(CCFLAGS=[shell_quote("-D%s=%s" % (macro, c_string(value)))])
    print("wifi-build-secrets: %s set from %s" % (macro, var))
