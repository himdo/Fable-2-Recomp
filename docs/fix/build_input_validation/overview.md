# Validate SDK checkouts, runtime paths and game profiles before building

**Status** · Prepared for review against 9233b84.

A missing SDK checkout used to surface later as a missing dependency. The build now reports whether the selected folder is a checkout with a commit. An invalid default game profile also produces an error that identifies the setting.

Git may report the parent project when an SDK submodule has never been fetched. Checking only the output of `rev-parse HEAD` can also accept a repository with no commits. Both cases should stop before dependency setup.

[Implementation and tests](technical.md)
