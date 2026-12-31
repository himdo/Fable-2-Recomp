# Report malformed control replies as JSON and stop on invalid login responses

**Status:** merged · **Commits:** 58bcf8a (#347) · **Last checked against:** 9233b84

## Implementation

`exchange()` handles malformed UTF-8, invalid JSON and non-object responses at the socket boundary. It raises a connection error with a short message. The existing error handler in `run()` writes the JSON error. It does not echo the original reply or credentials.

The tests use a fake socket to check malformed JSON, invalid UTF-8 and an array returned during authentication. They also verify that a split reply still works and that an invalid login stops after the authentication request.

## Reproduction

Run from the repository root with the dependencies in tests/requirements.txt.

    python -m pytest -q tests/tools/test_fable2_control.py

The original 1 case now runs as ordinary regression tests. I used the existing fake socket tests. No running game or live control server was involved.
