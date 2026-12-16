"""Check `.recomp.json`, the file the project says about itself.

recomp.board (https://recomp.fyi) reads that file from the root of the default
branch and shows the project's own words for the game, the original release, the
type, the status, the toolchain and where it runs, instead of guessing from the
README. Spec: https://recomp.fyi/spec, JSON Schema:
https://recomp.fyi/schema/v1.json (both CC BY 4.0).

The spec asks for one thing above all: a *stale* file is worse than none, since
it speaks with the project's own authority. So these tests keep the fields the
rest of the repository also states in agreement with the file:

- the schema's own rules, which a hand edit is easy to break: the field names
  (the schema allows no unknown ones), the enums, and the id patterns;
- `original` against `constants/game_versions.json`, which decides which disc the
  build accepts: every compatible profile has a line here, and no line for a
  profile the build rejects;
- `sha1` against the `default.xex` in the checkout, when the player's game files
  are there to hash;
- the file stays tracked by git, at the root, where a reader looks for it.

The schema is not fetched: the checks below are the subset a hand edit can break,
and the tests stay offline. The file was validated against the live
schema/v1.json with `jsonschema` once, when it was written.

Nothing here needs the game files, a GPU or an audio device.
"""
from pathlib import Path
import hashlib
import json
import re
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[1]
RECOMP_JSON = ROOT / ".recomp.json"
GAME_VERSIONS = ROOT / "constants" / "game_versions.json"

SCHEMA_URL = "https://recomp.fyi/schema/v1.json"

# What schema/v1.json allows (read 2026-12-13). An "x-" prefixed key is the
# spec's own extension point, so it is never an error.
TOP_LEVEL_KEYS = {
    "$schema", "game", "wikidata", "system", "type", "original", "project", "status",
    "targets", "toolchain", "approach", "started", "maintainers", "links", "mirrors",
    "launchers", "moved", "previously", "help", "tags", "notes",
}
TYPES = {"recomp", "port", "decomp"}
STATUSES = {"exploring", "in-progress", "playable", "released", "complete", "paused", "unknown"}
ORIGINAL_KEYS = {"region", "revision", "serial", "sha1"}
LAUNCHER_KEYS = {"path", "in", "format"}
WIKIDATA = re.compile(r"^Q[1-9][0-9]*$")
SHA1 = re.compile(r"^(?:[0-9a-fA-F]{40})?$")
DATE = re.compile(r"^[0-9]{4}-[0-9]{2}-[0-9]{2}$")
LAUNCHER_PATH = re.compile(r"^(?:\./)?[\w.-]+(?:/[\w.-]+)*$")

# The region name `.recomp.json` gives each profile id in constants/game_versions.json.
# This map is what ties the two files together, so a profile id missing from it
# fails its own test rather than passing unnoticed. `None` means the profile has
# no line in .recomp.json, because the build doesn't accept that disc.
PROFILE_REGIONS = {
    "goty-us-eu": "USA/Europe",
    "goty-german": "Germany",
    "goty-french": "France",
    "goty-italy": "Italy",
    "goty-russia": "Russia",
    "goty-spain": "Spain",
    "german-retail-tu1": None,
    "japan": None,
    "goty-asia": None,
    "goty-latin-america": None,
}


def load_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def profiles():
    """Every disc profile in constants/game_versions.json, by id."""
    return {version["id"]: version for version in load_json(GAME_VERSIONS)["versions"]}


def us_europe_original():
    """The `.recomp.json` line for the release the project names first."""
    data = load_json(RECOMP_JSON)
    return next((item for item in data["original"] if item["region"] == "USA/Europe"), None)


def expected_xex():
    """The `default.xex` this checkout holds, or None when it isn't the GOTY USA/Europe one."""
    xex = ROOT / "default.xex"
    if not xex.is_file():
        return None
    if hashlib.sha256(xex.read_bytes()).hexdigest() != profiles()["goty-us-eu"]["hash"]:
        return None
    return xex


def sha1_of(path):
    return hashlib.sha1(path.read_bytes()).hexdigest()


def unknown_top_level_keys(data):
    """The field names schema/v1.json doesn't have, which it rejects."""
    return sorted(key for key in data if key not in TOP_LEVEL_KEYS and not key.startswith("x-"))


def id_problems(data):
    """The id-shaped fields written a way the schema won't accept."""
    problems = []
    if "wikidata" in data and not WIKIDATA.match(data["wikidata"]):
        problems.append(f"wikidata {data['wikidata']!r}: Q followed by digits")
    if "started" in data and not DATE.match(data["started"]):
        problems.append(f"started {data['started']!r}: YYYY-MM-DD")
    for original in data.get("original", []):
        if "sha1" in original and not SHA1.match(original["sha1"]):
            problems.append(f"sha1 {original['sha1']!r} of {original.get('region')}: 40 hex digits")
    return problems


def link_problems(data):
    """The links that are not https addresses: the spec rules out a game file here."""
    problems = [link["url"] for link in data.get("links", []) if not link["url"].startswith("https://")]
    problems += [mirror for mirror in data.get("mirrors", []) if not mirror.startswith("https://")]
    problems += [data[field] for field in ("moved", "previously") if field in data
                 and not data[field].startswith("https://")]
    return problems


def maintainer_problems(data):
    """The maintainers the schema can't read: no name, or a link that isn't https."""
    problems = []
    for maintainer in data.get("maintainers", []):
        if not maintainer.get("name", "").strip():
            problems.append(f"maintainer without a name: {sorted(maintainer)}")
        if "link" in maintainer and not maintainer["link"].startswith("https://"):
            problems.append(maintainer["link"])
    return problems


def launcher_problems(data):
    """The launcher entries a front end can't follow: an unknown key, a path it can't open."""
    problems = []
    for launcher in data.get("launchers", []):
        if set(launcher) - LAUNCHER_KEYS:
            problems.append(f"{launcher}: unknown key")
        if not LAUNCHER_PATH.match(launcher.get("path", "")):
            problems.append(f"{launcher.get('path')}: not a path from the root")
        if launcher.get("in", "repo") not in {"repo", "release"}:
            problems.append(f"{launcher.get('path')}: in {launcher.get('in')!r}")
    return problems


def describe_the_recomp_json_file():
    @pytest.fixture
    def data():
        assert RECOMP_JSON.is_file(), "recomp.board reads .recomp.json at the root of the repository"
        return load_json(RECOMP_JSON)

    # --- Happy flow -------------------------------------------------------

    def test_should_say_which_schema_it_follows(data):
        assert data["$schema"] == SCHEMA_URL

    def test_should_name_the_game_and_the_project(data):
        named = {key: data.get(key) for key in ("game", "system", "type", "project")}

        assert all(isinstance(value, str) and value.strip() for value in named.values()), named

    def test_should_say_where_it_runs_and_what_it_is_built_on(data):
        targets = data.get("targets", [])

        assert targets and all(isinstance(target, str) and target.strip() for target in targets)
        assert data.get("toolchain"), "toolchain: the recompiler the project is built on"

    def test_should_claim_a_status(data):
        # The point of the file: the board showed "unknown" because nothing said.
        assert data["status"] in STATUSES and data["status"] != "unknown"

    def test_should_use_the_schema_s_field_names(data):
        assert unknown_top_level_keys(data) == []

    def test_should_write_ids_the_way_the_schema_wants(data):
        assert id_problems(data) == []

    def test_should_link_only_https_addresses(data):
        assert link_problems(data) == []

    def test_should_name_every_maintainer(data):
        assert maintainer_problems(data) == []

    def test_should_name_a_file_a_front_end_can_read(data):
        assert launcher_problems(data) == []

    # --- Edge cases -------------------------------------------------------

    def test_should_use_a_type_the_schema_knows(data):
        assert data["type"] in TYPES


def describe_the_checks():
    """The hand-rolled schema rules, against made-up files."""

    def test_should_catch_a_field_name_outside_the_schema():
        assert unknown_top_level_keys({"status": "released", "statuz": "released"}) == ["statuz"]

    def test_should_pass_an_extension_field():
        assert unknown_top_level_keys({"x-board-note": "hi"}) == []

    def test_should_catch_a_bad_wikidata_id():
        assert len(id_problems({"wikidata": "fable-ii"})) == 1

    def test_should_pass_a_release_without_a_hash():
        assert id_problems({"original": [{"region": "France", "revision": "GOTY"}]}) == []


def describe_the_original_releases():
    @pytest.fixture
    def data():
        return load_json(RECOMP_JSON)

    @pytest.fixture
    def regions(data):
        return {original["region"] for original in data["original"]}

    def test_should_have_a_line_for_every_disc_the_build_accepts(data, regions):
        accepted = {PROFILE_REGIONS[profile_id] for profile_id, profile in profiles().items()
                    if profile["compatible"]}

        assert accepted == regions

    def test_should_not_claim_a_disc_the_build_rejects(data, regions):
        # A rejected disc is one a player may own, but the game turns it away.
        rejected = {PROFILE_REGIONS[profile_id] for profile_id, profile in profiles().items()
                    if not profile["compatible"]}

        assert not (rejected & regions), f"not supported yet, so not claimed: {sorted(rejected & regions)}"

    def test_should_map_every_profile_in_the_version_list():
        unmapped = sorted(set(profiles()) - set(PROFILE_REGIONS))

        assert unmapped == [], f"add {unmapped} to PROFILE_REGIONS in tests/test_recomp_json.py"

    def test_should_describe_a_release_without_pointing_at_a_file(data):
        # The spec: "Never in the file: a game file, a ROM or disc image". The schema
        # allows only these four keys, and a sha1 checks a copy, it isn't a place.
        described = [set(original) <= ORIGINAL_KEYS for original in data["original"]]

        assert all(described), [original for original in data["original"] if set(original) > ORIGINAL_KEYS]

    def test_should_name_the_release_the_project_validates_first():
        us_eu = us_europe_original()

        assert us_eu is not None and us_eu.get("revision") == "GOTY"


def describe_the_hash_of_the_expected_executable():
    @pytest.fixture
    def xex():
        found = expected_xex()
        if found is None:
            pytest.skip("no default.xex, or this checkout holds another region's disc")
        return found

    def test_should_match_the_file_in_the_checkout(xex):
        assert us_europe_original()["sha1"] == sha1_of(xex)

    def test_should_be_the_same_file_the_launcher_checks(xex):
        # The launcher validates default.xex against constants/game_versions.json; the
        # schema carries a SHA-1, so both describe the same file.
        assert profiles()["goty-us-eu"]["hash"] == hashlib.sha256(xex.read_bytes()).hexdigest()


def describe_the_file_in_the_repository():
    @pytest.fixture
    def tracked():
        if not (ROOT / ".git").exists():
            pytest.skip("not a git checkout")
        result = subprocess.run(["git", "-C", str(ROOT), "ls-files", ".recomp.json"],
                                capture_output=True, text=True, encoding="utf-8", check=True)
        return [path for path in result.stdout.splitlines() if path]

    def test_should_be_tracked(tracked):
        # A reader reads it from the default branch, so an untracked copy says nothing.
        assert tracked == [".recomp.json"]

    def test_should_be_utf8_json_without_a_byte_order_mark():
        raw = RECOMP_JSON.read_bytes()

        assert not raw.startswith(b"\xef\xbb\xbf"), "no BOM: readers parse it as plain JSON"
        assert json.loads(raw.decode("utf-8"))
