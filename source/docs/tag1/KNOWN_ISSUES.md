# Tekken Tag Rollback · Known issues in 0.1.0-beta.3

Try a short offline fight before your first [online match](ONLINE.md). Keep the ISO in place after building. Close the game and back up the `save` folder before replacing the beta.

## Online matches

- **Rollback is new.** On a poor connection or a slow PC you can see small jumps, slow motion or short pauses. Tekken Tag needs a stronger PC for this than Tekken 5. If a match runs badly, choose **Settings** → **Online netcode** → **Input delay**. Both players then use input delay. Leave **Online input delay** on **Auto**.
- **Two PCs can disagree.** Identical results across all x64 processors and internet connections are still unproven. Compare the game version and build ID before playing. Stop if the screens diverge, a desync ends the match or the winners differ.
- **Some lobby features may be missing.** A working lobby is required. Ranked play, tournaments and spectator controls depend on what the server enables. A relay may be unavailable if a direct connection fails.
- **Online fights skip the normal setup.** Wait for the round to start before pressing buttons. Loading can take up to a minute; keep the window open. Start and Select cannot pause the fight. Closing the game during a match counts as leaving. Online sessions use a separate memory card.

## Tekken Tag Tournament

- Two people play online. Each controls both fighters on one team. Four separate players cannot join a single fight.
- Unknown cannot be picked online. Panda, Alex, Tetsujin, Tiger Jackson and Angel have their own tile, but share a place in the game with Kuma, Roger, Mokujin, Eddy and Devil. Those two cannot form a team. Team order, costumes and stages still need testing in different combinations. Check the opening fighter and tag in your partner. If either looks wrong, record all four picks in order and what appeared.
- Offline we played every mode of the menu, Arcade up to the ending movie and the credits. Saving, unlocking, the Theater and Tekken Bowl work. We have not seen every fighter's ending, nor the Gallery with pictures of your own.
- **Direct3D 11 can be slower.** A graphics card with Vulkan or Direct3D 12 is the better choice. With an NVIDIA card, fights now run at 60 frames per second in our test. With the small AMD graphics unit inside a processor they ran at about 47. Leave **Settings** → **Renderer** on **Auto**: it takes Direct3D 11 only when nothing else works.
- The minimum PC in the [FAQ](FAQ.md) was measured on stand-ins, not on real old PCs. If the game runs slowly offline, try **Settings** → **Internal resolution** → **Native**, then **Low** or **Lowest**. These two make only the 3D picture coarser; life bars, text and menus stay sharp. They help little when the processor is the slow part.
- **16:9 (wider view)** shows more of the stage at both sides during fights. Menus, videos and loading screens stay 4:3 with black bars. On some stages, pieces of the floor or the sky are missing at the edges, because the game does not draw what a 4:3 picture cannot show. **16:9 (stretched)** stretches the 4:3 picture.

## If a match goes wrong

Before playing again, both players should use **Report a problem...** on the **Play offline** tab. Note the build IDs, processors, teams, stage, round and whether the problem followed a tag or rematch. Check the report for private information before sharing. Keep your ISO, game files, memory dumps and saves private. See [Troubleshooting](TROUBLESHOOTING.md) for specific messages.
