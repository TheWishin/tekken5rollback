# Preparing the two public betas

Each release has one game, one standalone launcher and one copy of the shared support pages.
The private checkout README stays in place. The public landing page is generated from the
selected game's README with its relative links adjusted.

| Game | Player documentation | Release notes | Social copy |
|---|---|---|---|
| t5ps2 | [Tekken 5 Rollback](../docs/t5ps2/README.md) | [0.1.0-beta.3](t5ps2/RELEASE_NOTES.md) | [Discord and tweet](../texts/t5ps2/ANNOUNCEMENTS.md) |
| tag1 | [Tekken Tag Rollback](../docs/tag1/README.md) | [0.1.0-beta.3](tag1/RELEASE_NOTES.md) | [Discord and tweet](../texts/tag1/ANNOUNCEMENTS.md) |

## Before packaging

1. Resolve the [source and licence checks](SOURCE_RELEASE.md). Check the
   [notices](THIRD_PARTY_NOTICES.md), [Apache changes](APACHE_CHANGES.md) and
   [manifest instructions](MANIFESTS.md). The scripts deliberately read original attributed
   texts from the reviewed local inputs. No redacted substitute is valid in a public package.
2. Prepare the integrated source and a clean public export. Use the reviewed
   `release/<id>/recomplauncher.json` as `games/<id>/recomplauncher.json`.
   Keep `release/<id>/release.json` for the install root. Without it the launcher can report
   `dev`. The two lowest resolution settings currently resolve to native. The manifest
   backs up the entire `save/` folder and leaves personal launcher settings local.
3. Add individual change notices to the independent export before building, using
   `release/licenses/engine/changes.py` as described in [Engine](legal/ENGINE.md).
   Review changed IronGS and other Apache files separately. Apply changes before producing
   game build IDs. Preserve the exact marked source alongside the binaries.
4. Verify the approved server configuration. The lobby reads `lobby/servers.json` beside
   the client package. The packaging loop over `lobby/ps2lobby/` alone misses this file.
   Supply the reviewed public list separately or give testers the operator's connection
   details. No public address, active lobby, updater or relay is assumed here.
5. Build the correct `ps2play.exe` with the DLL-host, game driver and network module.
   Test both packaged releases on two separate PCs. The pages describe rollback as the default and
   input delay as a setting. Check both on the packaged build before publishing. No cross-CPU guarantee is made.

## Stage the pages and original notices

Run in the integrated tree, once per game. Use the identical portable tools ZIP as the
player packager. `$inputs` is the directory containing `read/t4nr_030_source` and
`work/ext`. `$dest` is the independent distribution root. Omit `--dest` to check the
inputs in memory. Only pass the optional `--extra` and `--chromium` references listed in
[Tools](legal/TOOLS.md) after reviewing their applicability.

```powershell
python -B release/check_docs.py --schema $schema
python -B release/stage.py --game $id --references $inputs --t4 $tools
python -B release/stage.py --game $id --references $inputs --t4 $tools --dest $dest
python -B release/stage.py --game $id --references $inputs --t4 $tools --dest $dest --check
```

The check supports `--worktrees` with the parent of the five parallel source trees before
integration. Schema validation uses the local draft-07 file and Python jsonschema. It opens
no UI. It checks key labels, disc and profile facts, links in each staged tree and release copy.
It cannot establish that the whole install works or classify every operating system message.

**Integrate before archive creation and scanning.** The reviewed player packager creates
`docs/` but does not populate it. In the integrated `tools/player/package_release.py`,
after `stage_front_end(args, dest)` on the public path, call the following with
`references` set to the same local input root used by the notice collector.

```python
import runpy
collect = runpy.run_path(str(ROOT / "release/stage.py"))["stage"]
collect(args.game, dest, ROOT, references, args.t4)
```

The helper refuses to overwrite conflicting manifests or licences. It includes the selected
game's 63 pages, the four shared English message lists, root README, release metadata,
notice indexes and original texts. Include the same legal material in the public source
export. For a combined source tree preserve both games' subdirectories and keep each
game's root files in its own release area. Keep packaging instructions and social drafts
out of the player-facing navigation. Run the final byte scan on the exact distribution,
including the added files. Changing a scanned ZIP invalidates the check.

## Review record

The seven catalog languages have the same nine page types. The full diagnostic tables
use the English strings and stable codes from the programs. Each language has local help
for common failures. Independent reviewers checked German, French, Spanish, Brazilian
Portuguese, Japanese and Korean setup and troubleshooting against the catalogs. The
Korean display path was corrected during review.

Use the profile's archive template and the standalone version file for the release name.
The profile and player agree on the offline card name. Preserve the entire save directory
so that backups include controls and any recovery copies. Code 13 can mean graphics
initialization or a session desync. Check the log before choosing a remedy. Wait for a
working lobby and matching test results before posting the announcements.
