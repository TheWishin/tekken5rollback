# Tekken 5 Rollback · Known issues in 0.1.0-beta.3

Try a short offline fight before your first [online match](ONLINE.md). Keep the ISO in place after building. Close the game and back up the `save` folder before replacing the beta.

## Online matches

- **Rollback is new.** On a poor connection or a slow PC you can see small jumps, slow motion or short pauses. If a match runs badly, choose **Settings** → **Online netcode** → **Input delay**. Both players then use input delay. Leave **Online input delay** on **Auto**.
- **Two PCs can disagree.** Identical results across all x64 processors and internet connections are still unproven. Compare the game version and build ID before playing. Stop if the screens diverge, a desync ends the match or the winners differ.
- **Some lobby features may be missing.** A working lobby is required. Ranked play, tournaments and spectator controls depend on what the server enables. A relay may be unavailable if a direct connection fails.
- **Online fights skip the normal setup.** Wait for the round to start before pressing buttons. Loading can take up to a minute; keep the window open. Start and Select cannot pause the fight. Closing the game during a match counts as leaving. Online sessions use a separate memory card.

## Tekken 5

- Online play is one fighter per player. The online choices do not cover every outfit. Kuma and Panda each have one costume choice. If a fight loads the wrong fighter, costume or stage, record both the selection and what appeared.
- Offline we played every mode of the menu: Story Battle, Arcade Battle, Time Attack, VS Battle, Team Battle, Survival, Practice, Customize, Options and saving to the memory card. All of them work. We have not seen every fighter's ending, and of Devil Within only the first level.
- **Arcade History:** Tekken 1, 2 and 3 work. To leave, hold Start and press Select. The first time takes you to the title of the old game, the second time back to Tekken 5. StarBlade is not part of this version.
- The minimum PC in the [FAQ](FAQ.md) was measured on stand-ins, not on real old PCs. If the game runs slowly offline, try **Settings** → **Internal resolution** → **Native**, then **Low** or **Lowest**. These two make only the 3D picture coarser; life bars, text and menus stay sharp. They help little when the processor is the slow part.
- **16:9 (wider view)** shows more of the stage at both sides during fights. Menus, videos and loading screens stay 4:3 with black bars. On some stages, pieces of the floor or the sky are missing at the edges, because the game does not draw what a 4:3 picture cannot show. Where the floor breaks, it can look brighter in the middle than at the sides. **16:9 (stretched)** stretches the 4:3 picture. Keep the game's own widescreen option (**Options** → **Display Settings**) off: it shows less of the stage and does not fit this view.

## If a match goes wrong

Before playing again, both players should use **Report a problem...** on the **Play offline** tab. Note the build IDs, processors, fighters, stage, round and the last thing both players saw. Check the report for private information before sharing. Keep your ISO, game files, memory dumps and saves private. See [Troubleshooting](TROUBLESHOOTING.md) for specific messages.
