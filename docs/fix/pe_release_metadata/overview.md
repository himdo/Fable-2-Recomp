# Keep version resources ordered and bound PDB writes to the CodeView record

**Status** · Merged as 4e4371b (#345). Prepared against 9233b84.

Windows can look up the wrong version strings if the language and code page appear in the wrong order. The version writer now uses the same language and code page as the string table. It also emits numeric resource entries in ascending order.

A CodeView PDB path is a UTF-8 string terminated by one zero byte. Reading it as UTF-16 allowed a write past the end of the field and could shorten a path again on each run.

[Implementation and tests](technical.md)
