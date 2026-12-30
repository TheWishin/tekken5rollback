# Tekken Tag Rollback · Known issues in 0.1.0-beta.2

Try a short offline fight before your first [online match](ONLINE.md). Keep the ISO in place after building. Close the game and back up the `save` folder before replacing the beta.

## Online matches

- **Rollback is new.** On a poor connection or a slow PC you can see small jumps, slow motion or short pauses. Tekken Tag needs a stronger PC for this than Tekken 5. If a match runs badly, choose **Settings** → **Online netcode** → **Input delay**. Both players then use input delay. Leave **Online input delay** on **Auto**.
- **Two PCs can disagree.** Identical results across all x64 processors and internet connections are still unproven. Compare the game version and build ID before playing. Stop if the screens diverge, a desync ends the match or the winners differ.
- **Some lobby features may be missing.** A working lobby is required. Ranked play, tournaments and spectator controls depend on what the server enables. A relay may be unavailable if a direct connection fails.
- **Online fights skip the normal setup.** Wait for the round to start before pressing buttons. Loading can take up to a minute; keep the window open. Start and Select cannot pause the fight. Closing the game during a match counts as leaving. Online sessions use a separate memory card.

## Tekken Tag Tournament

- Two people play online. Each controls both fighters on one team. Four separate players cannot join a single fight.
- Unknown cannot be picked online. Panda, Alex, Tetsujin, Tiger Jackson and Angel have their own tile, but share a place in the game with Kuma, Roger, Mokujin, Eddy and Devil. Those two cannot form a team. Team order, costumes and stages still need testing in different combinations. Check the opening fighter and tag in your partner. If either looks wrong, record all four picks in order and what appeared.
- A working VS match says little about the rest of the disc. Complete offline playthroughs, unlocks and movies remain unverified.
- **Direct3D 11 alone is too slow.** You need a graphics card with Vulkan or Direct3D 12. With Direct3D 11 one picture took 42 to 72 milliseconds in our test, far too slow for a fight. Leave **Settings** → **Renderer** on **Auto**: it takes Direct3D 11 only when nothing else works.
- There is no verified minimum PC for smooth fights. If the game runs slowly offline, try **Settings** → **Internal resolution** → **Native**.
- **16:9** stretches the 4:3 picture. This beta has no real widescreen view yet.

## If a match goes wrong

Before playing again, both players should use **Report a problem...** on the **Play offline** tab. Note the build IDs, processors, teams, stage, round and whether the problem followed a tag or rematch. Check the report for private information before sharing. Keep your ISO, game files, memory dumps and saves private. See [Troubleshooting](TROUBLESHOOTING.md) for specific messages.
