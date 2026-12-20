#!/bin/sh
# Checks that need no X display.
# Usage: cli-test.sh path/to/xterm

xterm="$1"
set -e

"$xterm" -version | grep -q '^XTerm('
"$xterm" -help | grep -q 'usage: xterm'

# An unknown option must be rejected
if "$xterm" -bogus-option 2>/dev/null
then
    echo "unknown option was accepted" >&2
    exit 1
fi

# The shipped default configuration must exist
test -f "$XTERM_TEST_DATA/xterm.conf"
echo ok
