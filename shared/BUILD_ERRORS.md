# Build messages for both games

Open **Build → Open build log** or read `logs\build_game.log`. Find the last
`BUILD FAILED` line, then read just above it. Search this page for the reason
or a few words of the message. Names, numbers, paths and text shown as
`…` can vary. The tool calls the **BUILD GAME** button “Build”.

Before trying again, copy the error text you need. A new build replaces the
log. Remove personal paths, names and any source code before sharing an error.
Keep your ISO, everything under `game\` and `logs\build_game_state.json`
private. The state file includes the path to your ISO.

## Checking your disc

Use your own original USA PS2 disc. Keep the uncompressed ISO in place
during the build and while playing. The two games use separate folders.

| Game | Disc | Exact ISO size in bytes |
| --- | --- | ---: |
| Tekken 5 Rollback | Tekken 5 USA SLUS-21059 v1.00 | 4,483,547,136 |
| Tekken Tag Rollback | Tekken Tag Tournament USA SLUS-20001 v2.00 | 634,030,080 |

| Reason and words to find | What to do |
| --- | --- |
| `missing_iso` · The ISO could not be found | Reconnect the drive. Use **Browse…** to select the file again. |
| `not_iso` · Select an .iso file, not a folder or drive | Open the folder and select the file itself. A mounted drive letter will fail. |
| `not_iso` · Choose the uncompressed .iso file | Make a standard ISO from your disc. Changing the extension cannot convert a file. |
| `packed` · This is an archive or compressed image | Extract your ISO first. For a compressed disc format, export an uncompressed ISO. |
| `bin_cue` · This is a raw disc image or track list (.bin/.cue). | Export the data track as an ISO with 2,048 bytes per sector. This matters especially for the Tag CD. |
| `european` · This is a European disc | The European release has a different program. Check the USA serial above. |
| `japanese` · This is a Japanese disc | The Japanese release has a different program. Check the USA serial above. |
| `wrong_disc` · This is a different disc | Check which game's launcher you opened and compare the serial in the message with the table. |
| `wrong_size` · The ISO has … bytes. This disc needs … bytes. | Check **Size** in file properties. Let any copy finish, then make a new ISO if the size differs. Never add or trim bytes by hand. |
| `bad_dump` · The ISO is incomplete, damaged or missing its PS2 boot files | The reader could not read a complete PS2 image. Check the disc for read errors and make a fresh ISO. |
| `bad_dump` · The ISO checksum does not match | Even a correctly sized image can differ. Check the revision in the table and make a fresh ISO without patches. |

## If the build stops

“Clean extraction” below means closing the game and launcher, extracting the
**whole player ZIP** into a new, empty, writable folder, starting its launcher
and building there from your ISO. Keep the old folder for your saves.
The player ZIP supplies its own tools. Never mix releases or copy another
player's game files.

| Last line or message | What to do |
| --- | --- |
| `BUILD FAILED busy` · Another build is running | Wait for the first build. Its log stays in place. After an interruption, reopen the launcher and try once. Leave the lock file alone. |
| `BUILD FAILED cancelled` · Build cancelled | Press **BUILD GAME** again. The builder rechecks the ISO and can reuse verified work. Do the same after a power cut, even if there is no last line. |
| `BUILD FAILED space` · Free at least 1 GB on the game drive and press Build again. | Leave at least 1,073,741,824 bytes free on the drive with the extracted game, plus room for temporary files. Retry. |
| `BUILD FAILED space` · The drive is full | Space ran out during the build. Free more space on that drive or make a clean extraction on a larger drive. |
| `BUILD FAILED access` · Close the game and check that you can write to the game folder | Close any running copy. Check read access to the ISO and write access to the extracted folder. Try a clean extraction in a folder you own. |
| `BUILD FAILED files` · Check your game files and extract the full release again | Read the Windows error at the end. Check the named file, drive and security history. Try a clean extraction. Leave protection on. |
| `BUILD FAILED extract` · `t5disc.exe stopped (…)` | Tekken 5 could not read or unpack the disc. See the disc reader messages below. |
| `BUILD FAILED translate` · `eerecomp.exe stopped (…)` | The main program could not be translated. Check the translator messages below, then try a clean extraction. |
| `BUILD FAILED translate` · `vurecomp.exe stopped (…)` | The vector program translator stopped. Check space and folder access, then retry with the complete release. |
| `BUILD FAILED translate` · `python.exe stopped (…)` | The builder could not prepare vector programs. Check the VU0 messages below. |
| `BUILD FAILED compile` · `clang-cl.exe stopped (…)` | Close memory-heavy apps and retry. If it fails again, record the first compiler error, excluding any lines of generated code. |
| `BUILD FAILED link` · `lld-link.exe stopped (…)` | Close the game, check space and write access, then retry. If it mentions missing inputs or symbols, try a clean extraction. |
| `BUILD FAILED build` · Build stopped. Check the game files and try again. | Read the detail after this message. See the next table. If the problem repeats after a clean extraction, report the step, version and error. |

The text after a tool's exit number can come from Windows, Python or the
bundled compiler. Only the last part of a failed tool's output may appear.
For an unfamiliar error, keep the tool name, number and first visible error.

## Details after “Build stopped”

| Message | What to do |
| --- | --- |
| `Unknown game` | Start the launcher in the correct game's folder. If this persists, check for a mixed package. |
| `Disc data does not match the VU1 recipe for …` | The extracted program differs from what the translator expects. Retry with a clean extraction and the same verified ISO. Report the program identifier if it repeats. |
| `Bad VU1 program name.` | The instructions included with the release contain an invalid identifier. Restore the complete ZIP contents. |
| `Bad VU1 program source.` | The instructions name an unexpected file. Try a clean extraction for this game. |
| `Invalid VU1 program offsets.` | The instructions and extracted data disagree. Build from scratch in a new folder. |
| `Invalid VU1 recipe.` | Restore the original translation instructions with a clean extraction. |
| `Missing VU1 programs.` | The translation instructions are empty or incomplete. Restore the full release. |
| `Translation does not match this game version.` | The generated files differ from this release's reference. Make a clean extraction. Report repeat failures without sending generated files. |
| `The vector program translation is incomplete.` | Check write access and free space, then press **BUILD GAME**. |
| `Game translation is incomplete.` | Check free space and write access. Press **BUILD GAME** again. |
| `VU0 translation is incomplete.` | The compiler could not find the expected vector programs. Retry in a fresh folder. |
| `Compiler headers are missing or mixed.` | Make a clean extraction. The compiler needs the one matching set of headers included with this release. |

## Disc reader details for Tekken 5

Look for `t5disc:`. If the ISO passed the full check and the same message
returns after a clean extraction, report it with the version and disc serial.
Do not edit extracted files to work around a check.

| Message | What it means and what to try |
| --- | --- |
| `cannot open the disc image` | Check that the file is still readable and the drive is connected. Choose the ISO again. |
| `not an ISO9660 image` | Make a standard uncompressed ISO from the disc. |
| `bad directory record` | The file list is unreadable. Make a fresh ISO. |
| `… lies outside the image` | A file extends past the end of the image. Check for an unfinished copy. |
| `the disc has no …` | A required file is missing. Check the disc serial and make a fresh ISO. |
| `read outside the disc image` | A requested part is outside the ISO. Check the byte count and rebuild. |
| `short read` | The drive returned too few bytes. Check the drive and try a complete local copy. |
| `truncated data` | A data block ended early. Retry from a complete local ISO. |
| `LZSS: truncated stream` | Compressed data ended early. Recheck the ISO with **BUILD GAME**. |
| `LZSS: output over the limit` | Unpacking exceeded the expected size. Recheck the ISO and release. |
| `LZSS: reference before the start` | Unpacking found invalid data. Recheck the ISO and release. |
| `archive: implausible entry count` | The game archive's file count is invalid. Check the disc revision. |
| `archive: entry out of order or outside the file` | The archive's file list is inconsistent. Retry from a fresh ISO. |
| `archive: missing module` | A required program is absent. Check the disc revision and rebuild. |
| `SLUS_210.59 is not the supported executable` | The boot program differs. Use an unmodified image of the exact USA revision. |
| `module … does not decode to the expected image` | Unpacked data differs from the expected program. Recheck the original ISO. |
| `module …: trailing compressed bytes` | Extra data remained after unpacking. Recheck the ISO and release. |
| `boot: not an ELF32` | The boot program has the wrong format. Check the USA revision. |
| `boot: segment outside the file` | The boot program is incomplete. Retry with a fresh ISO. |
| `… does not fit in RAM` | A program section exceeds PS2 memory. Adding PC memory will not fix this. Check the release and report it. |
| `… overlaps …` | Two program sections conflict. Check the release and report both section names. |
| `TK5DATA4.BIN: too short` | The loader is incomplete. Recheck the ISO. |
| `TK5DATA4.BIN: not the expected loader` | The loader differs from the expected revision. Check the ISO and release. |
| `cannot write …` | Check free space and write access in the game folder. Close running copies and retry. |

## Translator and command-line details

These messages can also appear when running a tool separately. Normally
the launcher supplies all arguments and hides successful tools' output.

| Message | What to do |
| --- | --- |
| `eerecomp: cannot open …` | Check access to the extracted folder and run the full build again. |
| `eerecomp: truncated ELF file` | The extracted program ended early. Check space and retry the full build. |
| `… is not a little endian ELF32 file` | The translator received the wrong type of program. Try a clean extraction. |
| `eerecomp: segment outside the file` | The extracted program is incomplete. Check the drive and retry. |
| `eerecomp: no entry for …` | Report the number shown if this repeats with a clean extraction. |
| `eerecomp: no condition for …` | Report the instruction name. The translator cannot handle it. |
| `eerecomp: unexpected control flow` | The translator cannot follow the program. Report the step and release. |
| `rejected seed …` | The translator skipped a possible starting point. Check the final build result before retrying. |
| `…: key mismatch, skipped` | The vector translator skipped a program. Try a clean extraction and report the identifier if repeated. |
| `invalid VU0 image or entry` | Restore the release's translation instructions. Report the line number if this repeats. |
| `VU0 slice out of range` | The instructions and the extracted program disagree. Try a clean extraction. |
| `invalid VU0 recipe` | The translation instructions are malformed. Restore them from the full ZIP. |
| `no VU0 images` | The instructions contain no programs. Try a clean extraction. |
| `SHA-256 mismatch for VU0 image …` | An extracted program failed its check. Rebuild with the complete release and report the identifier if it repeats. |
| `…: not the image its name says, skipped` | A vector program failed a second check. Rebuild in a fresh folder. |
| `… entry … stays interpreted` | This part of the game will run through the interpreter. Wait for the final build result. |
| `disc sha256 … DIFFERENT` | The full Tekken 5 disc check failed. Compare the revision and make a fresh ISO. |
| `cannot read …` from `t5disc` | Check that the release's translation instructions are present and readable. |
| `recipe: bad line: …` | Restore the original translation instructions from the ZIP. |
| `VU1 program …: not the expected bytes (different disc?)` | Check the ISO and restore the matching release files. |
| `0 VU1 programs put back together` | No program was rebuilt. Check the translation instructions and use the launcher. |
| `usage: t5disc` | The disc reader received the wrong arguments. Use **Build** in the Tekken 5 launcher. |
| `usage: eerecomp` | The main translator needs inputs from the builder. Start a full build. |
| `usage: vurecomp` | The vector translator needs inputs from the builder. Start a full build. |
| `usage: build_game.py` or `build_game.py: error:` | Read the argument error. The launcher supplies the game and ISO automatically when you choose **BUILD GAME**. |
| `Unknown step. Choose from verify, extract, translate, compile, link, publish` | Omit the optional step list and let the launcher run the full build. |

## Normal progress

| Line | What to expect |
| --- | --- |
| `[1/6] verify - Checking your disc` | The entire ISO is checked. Leave the drive connected. |
| `[2/6] extract - Reading game files from your disc` | Local files are created from the ISO. |
| `[3/6] translate - Translating game files` | The translators prepare the game's programs for this PC. |
| `[4/6] compile - Compiling game files` | This can take a while. Let the file counter advance. |
| `Compiling … files with up to … workers.` | The builder limits parallel work according to available resources. |
| `File … will be retried.` | Wait for the automatic retry. Check the last line before taking action. |
| `[5/6] link - Linking the game` | The builder combines the compiled files. |
| `[6/6] publish - Finishing the installation` | The game is being installed locally. Keep the launcher open. |
| `PROGRESS …` | The number is a percentage. Even at `100 Ready to play`, wait for the final result. |
| `Elapsed … s. Peak tools memory … MiB.` | Time and memory summary. This appears on failures too. |
| `BUILD OK` | The build succeeded. Keep the ISO where it is and try **Play offline**. |

The builder returns 0 on success, 1 for a general failure, 2 for a disc
problem or invalid command line, 3 for low space and 4 for cancellation.
An individual tool's exit number can mean something else.
