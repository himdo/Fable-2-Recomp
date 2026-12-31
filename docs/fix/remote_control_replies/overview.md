# Report malformed control replies as JSON and stop on invalid login responses

**Status:** merged · **Commits:** 58bcf8a (#347) · **Last checked against:** 9233b84

A script calling `fable2_control.py` expects a JSON reply even when the command fails. Malformed data previously produced a Python traceback. The client now reports the error in a JSON object and exits with status 1.

Login and command replies use the same decoder. A valid JSON array is still an invalid protocol response because both callers expect an object. A bad login response must stop the command from being sent.

[Implementation and tests](technical.md)
