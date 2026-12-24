#!/bin/sh
# Runs one test for "make check", used as Automake's LOG_COMPILER. A test
# listed in $SKIP_TESTS is not run: exit status 77 reports it as skipped.
# This is for tests that fail only sometimes, which XFAIL_TESTS cannot
# express.

case " $SKIP_TESTS " in
  *" $(basename "$1") "*)
    echo "skipped: listed in SKIP_TESTS"
    exit 77
    ;;
esac
exec "$@"
