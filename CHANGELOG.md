# Changelog

## Unreleased

- **Voices** (Sound): Japanese or English for each fighter with both, apart from the game's own Voice option. Heard from
  the next time the fighter loads; online matches use the game's option.
- **Swimsuits speak the right language**: a fighter in one had the Japanese sounds loaded with the voices in English.
- **Chest movement and Chest size** (Graphics) work for more fighters: Cassandra, Xianghua, Mina, Ivy, Astaroth and
  Berserker, beside Taki and Sophitia, in the costumes the game moves their chests in.
- **Link's two outfits are in Castor's shop** (Weapon Master), as on the GameCube: New Costume1 and New Costume2, the
  second on sale once you have the first, at the GameCube's price. Link's and Heihachi's prices now go up the more you
  play them, as everyone else's do.
- **Link wins to The Legend of Zelda's item jingle**, as on the GameCube, in place of the winner's music; not in Weapon
  Master (issue #213). Build the guests again on the launcher's Guest page to get it. Online, both players need to.
- **Character Profiles no longer all play the Zelda theme** after a fight with Link: only Link's does.
- **Inferno appears to his own music** when you play as Link in Arcade, in place of the Zelda theme.
- **Raphael's Character Profile has his lines against Link and Heihachi**, for the guests you have.

## 1.5.0

Swimsuits from your own Dead or Alive Xtreme Beach Volleyball disc, smoother online play, new shaders and fighter
graphics options, and fixes for freezes on Macs and for Windows PCs without Vulkan.

- **Cathode shader** (Shader): Jeffrey Wilbur's slot-mask TV from [nativeshvc](https://github.com/jeff-strutb/nativeshvc). Scanlines
  widen as they brighten, colors keep their brightness, and dithered shadows turn see-through.
- **Online: smoother with a high ping.** The input delay fits the connection by itself, so the menus no longer slow down
  (a 200 ms ping ran them at a third of their speed), and the two games are kept level, so one player no longer gets all
  the rollbacks. Both players need this version to play each other online.
- **Online: fewer desyncs at the character select**: the two games could load different things as the title screen came up,
  and the match then stopped as the character select began.
- **Online: Netcode** (the launcher's Online page, for the matches you host): **Rollback**, as before, or **Delay-based**,
  which never corrects a move but waits when the connection does; for a steady, low ping or a slow device. **Input delay**
  is Automatic unless you choose a number.
- **CRT output on Linux** (X11: a CRT on Batocera, say): the game makes its own mode at the Xbox's exact rate as it starts, as on
  Windows, and puts the desktop back at the end. CRT picture works there too. Before, it only took a mode the system listed.
- **Launcher: IP addresses are hidden** on the Online page until you turn on **Show IP addresses**.
- **Skin shading, Contact shadows and Polygon smoothing** (Graphics, off by default): the fighters' skin lit at every pixel,
  soft dark where things are close together, and rounder limbs. They work with the game's own outfits, on both discs.
- **Chest movement and Chest size** (Graphics): Taki's and Sophitia's, as the game has them unless changed.
- **Suits** (USA disc; Windows, macOS and Linux): the launcher's new Suits page makes them for six of the fighters from your own
  *Dead or Alive Xtreme Beach Volleyball* disc. Chosen on character select or in a fight, with favorites and colors, and
  switches in the Costume tab to go through the favorites alone or turn them all off. Not in online matches.
- **A damaged save journal can no longer change your save**: one that names a file wrongly is refused before anything is
  restored. Thanks to GUMMIBRI.
- **Macs: the game no longer freezes on a frame, or on quitting**: the thread that keeps frames in step with the display
  could free a frame the game was still waiting for, and that wait never ended.
- **Windows: Direct3D 11 is used by itself when Vulkan can't start**, as on a graphics driver without it, where the game
  stopped with a message until Direct3D 11 was chosen on the Settings page.
- **CRT DOS shaders** (Shader): three of Retro Crisis' presets, a sharp computer monitor made for a 4K screen: clean, dirty
  (softer, the colors bleeding) and with scanlines.
- **The in-game menu in your own colors**: a cog beside Resume opens eight themes and every color of the menu, each set on
  a color wheel or typed as red, green and blue or hex. **Export theme** writes them to a JSON file, which works in any of
  these ports; to import one, put it in the `menu_themes` folder or drop it on the open menu.
- **LB and RB change the in-game menu's tab**, and Q and E on a keyboard: neither did anything in this game's menu.
- **Mono sound** (Sound): left and right played together, the same in both ears, so that with one earbud in nothing is
  missed. Not with Surround sound.
- **The sticks can be given to any action**: each way of the right stick, and of the left one, in the launcher's
  Controllers page. The right stick was not heard at all. A way of the left stick
  given to something does that alone, so a stick can be turned a quarter for a screen held upright.
- **A controller's layout set up in the launcher works in the game**: Set up buttons (Controllers) was kept for the
  launcher alone, so the game played the controller as if it had not been set up. The layout keeps the right stick now
  too (one saved before has none: Reset to default, or set it up again).
- **Frame time graph** (Graphics page and the in-game menu, off by default): how long this machine works on each frame, as
  bars against the 16.7 ms the game gives one, in the top right corner: green with time to spare, yellow, then red at the
  line where frames begin to drop.
- **A red close button in the launcher**, always at its top right: with a gamepad, Right along the tabs gets to it. It was
  there only in full screen, and not in Steam's game mode, so a gamepad alone could not close the launcher.
- **Menu button (launcher, Controllers) is followed in the game** (issue #142): with Start+Select only chosen, the left
  stick's click and Guide still opened the menu in the middle of a match.
- **Windows: a disc or a folder named in any language opens** (issues #223, #240): a path with hangul, kana or an
  accented letter in it ("can't open ...", or the saves' "invalid save journal or path"). Windows 10 1903 and later.
- **Android TV**: the app is listed among a TV's apps, with a picture of its own.
- **The log says more about a stop with `xapi:launch-new-image:dashboard`** (issues #57, #236, #246): which request the game
  made and from where, and why its save could not be set aside.
- **Frame data: the advantage on guard no longer depends on how long guard is held** (issue #218): the same guarded
  attack read anything from -9 to +4. The defender counts as free when the guard stun is over.

## 1.4.1

Menu sounds that no longer crackle, menu fades at the Xbox's speed, the movies at full speed on slower processors, and HD textures back in the in-game
menu.

- **The movies at full speed on slower processors** (issue #227): the opening fell to under 30 frames a second on an
  older 4-core PC that holds 60 in a fight, with the sound slow and crackling. The movies' decoding is now done
  natively, at about a quarter of the work it was, and the picture is the same to the bit.
- **No more crackle in the menus' sounds**: scrolling the main menu, the character select, the shop and other places
  where short sounds follow one another popped in 1.4.0, as each new sound began without its cushion and ran dry
  between frames.
- **The menus' fades at the Xbox's speed**: a screen fading out took twice as long as on the Xbox, about a second in place
  of half of one.
- **HD textures in the in-game menu again**: on its Display tab, so the pack can be switched against the game's own
  textures while playing. It stays on the launcher's Settings page too.
- **The launcher's window shows at once**, with a loading screen while the game answers (on Windows it could take half a
  minute to appear), and a variable refresh rate screen no longer flickers while it is open.

## 1.4.0

Shader settings while playing, save states and quit from a gamepad button, the reverb back in the sound, the
European disc on Android, and less waiting on the heavier stages.

- **Shader settings while playing**: Display > Shader settings lists the shader's own settings (scanline strength, mask,
  curve, brightness and the rest, as its maker named them) and changes the picture as you step them. Each shader keeps
  its own, and Default puts a row back to the shader's value.
- **The reverb is back, and sounds are no longer cut short**: the game's reverb (its sound processor's effects) now
  plays as on the Xbox, and sound effects that stopped early now play to their end.
- **Android plays the European disc**: the launcher took it, but the app held only the USA game, which quit as soon
  as Play was pressed ("stopped with code -1"). The app now has the European game too, with its Language feature.
- **Android: why the game stopped**, when it ends with no word of its own: the system's reason (out of memory, a crash
  and the like) is written to the game's log and named in the launcher's message.
- **Save states from a gamepad button, and what each slot holds**: Save state, Load state and the slot before and after
  are rows on the launcher's Controllers page (empty until you give them a button; F5, F9, F6 and F7 still do). Changing
  slot says what it holds ("SLOT 3: DEC 15 20:41"), and the menu shows each slot's time and a small picture of the
  screen with Save state, Load state and Slot. Right face button confirming in the menu comes with the same update.
- **Quit to launcher, one key or button**: the launcher's Controllers page has a new row for it, empty until you give it
  one. Pressed, the game quits at once and the launcher is back, as the menu's Quit game does.
- **The mouse pointer hides while it is still**: two seconds after it last moved, in the game; it comes back as soon as
  the mouse moves, and stays while the menu or the CRT picture adjustment is open.
- **Windows: less work for the processor on the heavier stages** (issue #214): the drawing is now prepared on a second thread on Windows too,
  as it has been on Linux and macOS since 1.3.0. South France Mansion, Ostrheinsburg Chapel, Eurydice Shrine and
  Ayutthaya dropped to 55-57 on a 4-core processor with the graphics card mostly idle; the game's own thread now has
  about a fifth less to do there. `RECOMP_RENDER_THREAD=0` turns it off.
- **A shorter wait at the end of each frame** (issue #214): a frame's vertices go straight into the graphics card's
  upload memory instead of being copied there in one go at the end of the frame, while the game waited. In a South
  France Mansion fight that wait is about a fifth shorter.

## 1.3.0

A steady 60 frames a second in a fight on the Steam Deck, and less work for the processor on every system: the drawing
is now prepared on a second thread on Linux and macOS.

- **Less work for the processor in a fight** (issues #78, #182, #202): the game's main thread has about a third less to
  do for each frame, for processors that could not keep up. On a Steam Deck a test fight that missed about 50 frames in
  1.2.0, its start dipping to 47, now holds 60, on a third less power. Vertices are gathered, and the Xbox's SSE loads
  and stores made, without a function call for every few bytes; and on Linux and macOS the drawing is prepared on a
  second thread while the game makes the rest of the frame, with no frame of delay added (`RECOMP_RENDER_THREAD=0` turns
  that off, `=1` tries it on Windows and Android).
- **Launcher: messages from the developer**: news about the port (online play being down, say) in a strip like the new
  version's, with Dismiss until the launcher is next opened, or for good with "Do not show again". Read from GitHub when
  the launcher opens, with the update check, and switched off with it.

## 1.2.0

Shadows that no longer flicker on slower computers, a steadier speed on the Steam Deck, anisotropic filtering and
anti-aliasing, a borderless window, the opening movie and the widescreen effects as they should be, and a launcher that
can start with the computer.

- **Fighters' shadows on slower machines** (issue #78): the game fades its shadows out when a frame runs past the Xbox's
  budget, and it measured the computer's frame times, so on the Steam Deck and older PCs the shadows went faint or
  flickered. They now stay as dark as on a console at full speed.
- **Fewer dropped frames on the Steam Deck** (issue #78): between frames the game waited in a sleep, which let the Deck's
  CPU slow down, and the next frame then ran late. On Linux the wait now keeps the CPU busy: about a third fewer
  dropped frames in a fight on the Deck. Not all of them: the start of a fight still dips below 60 there.
- **The launcher rests behind the game** (issue #78): it redrew its window at the screen's rate the whole time, behind
  a running game too (about a tenth of a CPU core on the Steam Deck). It now draws only when something changes, a few
  times a second while a game runs (recomp-common #171 and #173).
- **Full screen as a borderless window** (the launcher's Graphics page, **Full screen as**: Full screen, Borderless
  window; recomp-common's borderless.h, as sf3comp has it): a window with no edges as large as the screen, for NVIDIA RTX
  HDR, overlays and recorders, and switching to other windows at once. The launcher's Full screen, F11 and Alt+Enter all
  go to whichever is chosen. Not with the CRT output on, which always takes the screen over.
- **Start up** (the launcher's Settings tab): open the launcher with the computer, open it full screen, and start a game
  full screen as soon as it opens (while the launcher is full screen it has a close button); quitting the game comes back to the launcher. With Restart and shut down on, the
  game's menu has a System tab with Restart the computer and Shut down the computer, in red, each asking for a second
  press, and the launcher has the same buttons.
- **Card size** (the launcher's Filter & Sort): Small, as the game cards were, Medium or Large.
- **Anisotropic filtering and Anti-aliasing** (the launcher's Settings tab, under Graphics): textures at a slant (the floor further
  off) kept sharp at up to 16x, and the jagged edges smoothed with MSAA 2x, 4x or 8x, or SMAA.
- **The opening movie in its right shape**, in 4:3 and in widescreen: 394 lines high in the middle of the screen, as an
  Xbox shows it. It was a little flat in 4:3 and far too tall and narrow in widescreen.
- **Widescreen: effects stay on the fighters.** Inferno's and Charade's flames, Link's bomb smoke, sparks and the other
  effects drawn as sprites slid toward the middle of the screen, off whoever they belonged to.
- **Steadier speed on the Steam Deck.** Shaders are kept once made (shader-cache beside the settings), so the
  hitches the first time a fighter, stage or effect appears happen only on the very first launch, not every launch
  (issue #182). The game thread also does a little less work in fights.
- **Windows: no empty console window behind the game** (issue #203): closing that window ended the game, and the launcher
  then called it a crash ("stopped with code -1073741510"). It no longer opens, and a game ended from outside counts as
  quit (recomp-common #187).
- **Shoulder buttons change tabs** (the launcher's Controllers page, on as before): off, LB and RB no longer change the
  tab in the launcher and the in-game menu, for sticks and cabinets whose game buttons are wired to them.
- **In-game menu**: a name or choice too long for its row scrolls while it is the one chosen, long descriptions scroll,
  and Training and Cheats have Reset all at the top.
- **Launcher**: the search box is at the top of Settings, the buttons come right after Connected on the Controllers page,
  and the open tab is marked by its underline alone.

## 1.1.0

The game on a real CRT, a cheat that opens all of Weapon Master, Link and Heihachi in the rankings and among Weapon
Master's opponents, Lizardman, Assassin and Berserker with their own scenes at the end of Arcade, and fixes for
widescreen and for online matches that wouldn't connect. Build the guests again after updating (the launcher asks).

- **Online: fewer matches that connect only when the other player hosts.** A player joining a host on a strict network now
  answers the address the host is really heard from. A host that has waited a while stays reachable, and its code works
  again after someone joined but couldn't connect.
- **Weapon Master: Link and Heihachi are met as opponents too** (issue #167), where the missions only ever had Spawn:
  with their discs added, his place is one of the three at random.
- **Unlock Weapon Master** (the in-game menu's Cheats): opens every chapter and stage of Weapon Master, with the
  stages' second missions, and leaves the characters, weapons and Museum as they are. Choose it before
  going in or on the map itself; Save Data there keeps it.
- **Squished pictures and fighters in widescreen**: the fighters on the character select and versus screens, the team's
  faces, the round spheres, Survival's weapons and results and the character endings' pictures came out a fifth too
  thin, and the fighters in a fight 6% too wide for their stage. All are now in their right shape. The endings are
  shown 4:3, as the menus are.
- **From the versus screen into a fight in widescreen**: the stage began 4:3 and jumped to 16:9 a second later, in every
  mode, in Weapon Master and in Character Profiles. It is now 16:9 from its first frame, and the screen before it fades
  out in its own shape, the black at its sides with it.
- **Link and Heihachi after beating Inferno**: in the chapel the camera went to the place where the sword would lie,
  though neither of them takes one. It now pans up to the windows, as on the GameCube and the PS2.
- **Lizardman, Assassin and Berserker at the end of Arcade**: they had Spawn's scene before the fight with Talim, and
  Cassandra's, Yunsung's and Astaroth's motions after it and round the fight with Inferno. The seventh fight is now an
  ordinary one for them, they use their own intros and win poses, they are heard as Inferno appears, and the chapel's
  camera pans up to the windows instead of to a sword that isn't there.
- **Berserker's Arcade ending** was Astaroth's, as on the GameCube and PlayStation 2. There is none now, as with
  Lizardman and Assassin: after Inferno the game goes on to Game Over.
- **Link and Heihachi in the rankings**: in Arcade, Time Attack, Survival and the other modes they had no place in the
  ranking, so a record of theirs was never taken and they were missing from those lists in Options > Records. They
  now start just after Spawn in each and move up with their results, which are kept in the save.
- **Link's and Heihachi's Character Profiles**: the viewer showed them with Spawn's camera (Link too low in the picture,
  his close-up only sky) and listed Spawn's voice lines. They have their own, from the GameCube and PS2 discs. Build the
  guests again after updating (the launcher asks).
- **Link's bow, arrow, bomb and boomerang** showed when he wasn't using them: under his feet in a jump, and for a moment
  between two moves. They are now hidden until he takes them out, as on the GameCube, in replays too.
- **A real CRT** (the launcher's Settings page, under Arcade monitor, as in CPS-2 Recomp): CRT output *TV* or *Arcade
  monitor* puts the game full screen on a TV or arcade monitor of 15 kHz at the Xbox's own picture, 640 x 480
  interlaced at 59.94 Hz. On Windows the mode is made as the game starts (Switchres, with CRT Emudriver: nothing to
  install beforehand) and taken away at the end; elsewhere a mode the system lists. The game is synced to the CRT's
  refreshes, with a frame delay on Windows, drawn at 640 x 480 whatever the resolution, and the in-game menu is
  compact on it. CRT screen chooses which screen is the CRT (Auto finds it). CRT picture (in the in-game menu,
  Display > Arcade monitor) moves the picture and sets its width on the CRT itself, kept for every recomp port on
  the computer.

## 1.0.0

The first release out of beta. New in it: the in-game menu in tabs, 5.1 surround sound, Direct3D 11 on Windows,
the picture filling the screen's height, the select screens and the versus screen in their right shape in
widescreen, Link and Heihachi in the Records, Team Battle and Weapon Master's shops, Link's own Zelda theme, and an
icon. Build the guests again after updating (the launcher asks).

- **An icon**: a steel II with a hero's sword laid across it, on a dark tile. On macOS, Windows (the launcher's
  program), Linux and Android, on the game's window, beside the name in the launcher and at the left of the in-game
  menu's top row.
- **Weapon Master with Link in his fourth outfit**: choosing Character Select from the map's Command Menu while
  playing as Link in his fourth outfit stopped the game (code 2, memory:0x206050d0). The select now opens on him.
- **The in-game menu in tabs, and the launcher to match**: Back, Save state, Load state, Slot, Reset game, Quit game
  and Resume stay in a row at the top; every option is under a tab (Game, Display, Sound, Online, Training, Modes,
  Cheats, Capture), changed with Q and E or LB and RB, and X (or Delete) puts an option back as the Enhanced preset
  has it. The launcher has tabs along its top, and shows only what is set before the game starts (the resolution,
  surround sound, the European disc's language and, on Windows, the renderer) on its Settings page; every other
  option is in the in-game menu.
- **The in-game menu keeps what you change while playing**: the shader, the picture's height and the FPS counter on
  Display, the Training readouts and Dummy, Endless battle, the cheats, Host a match on Online, most often changed
  first. HD textures, Dump textures and the online display options (Ping, Input delay, Hide names) are set once and
  are on the launcher's Settings page now; joining a match is on the launcher's Online page. Hotkeys for the menu's
  options are off for now (the code is kept), as in CPS-2 Recomp.
- **The tabbed menu on a narrow picture** fits its command row (recomp-common).
- **Renderer on Windows** (the launcher's Settings page): the game can now be drawn with Direct3D 11 instead of
  Vulkan, for a graphics card or driver that has trouble with Vulkan. Vulkan stays the default, and the game falls
  back to it if Direct3D 11 can't start. The Shader feature still draws with Vulkan only. Takes effect when the game starts.
- **Surround sound**: a new Surround sound feature on the launcher's Settings page gives the game 5.1 sound, as the Xbox
  did with its dashboard set to surround and Dolby Digital, each sound placed front or back by where it is. It was
  always stereo before.
- **Select screens and galleries in their right shape**: in widescreen the character select's icons and portraits
  and the Museum's pictures came out a fifth too narrow, laid out for a 16:9 television but shown 4:3. They are now
  laid out as the game does in 4:3. In 4:3 the menus, select screens and the fights' writing came out a ninth too
  flat, with a black band under them: the game draws them shorter for the Xbox to stretch to the whole picture,
  and now they are.
- **The versus screen in 4:3**: in widescreen the screen before each fight, with the two fighters facing each other,
  was stretched across the 16:9 picture. It is now shown 4:3 like the select screens, through its fade into the
  stage; the fight itself stays 16:9.
- **The subtitles' bar in widescreen**: the see-through bar behind the fights' subtitles had gaps near its ends.
  It now runs whole from edge to edge.
- **Link's and Heihachi's weapon demonstrations and Link's outfits as on their own discs**: Link's and Heihachi's
  weapon demonstrations were open in the Exhibition Theater from the start, but missing from the Collection History
  and not on sale in Weapon Master's shops; Link's two outfits were missing from both. Each is now an item of its
  own, sold in the shops after Spawn's demonstration and shown in the Collection History beside the guest's
  profile, with its picture from the guest's disc. As on the GameCube, Link's third and fourth costumes are bought.
  Build the guests again after updating (the launcher asks).
- **Fill the screen's height** (Graphics, also in the in-game menu): the Xbox draws the game on 448 of its 480 lines,
  black above and below, where the GameCube and PS2 versions fill the screen with the same picture. With this on
  the bars are gone and the picture fills the height as on those consoles (a little taller than the Xbox's). Not
  yet on Windows.
- **Extra Time Attack's guest is Heihachi**: the guest's fight in Extra Time Attack (stage 6 of Standard, and the
  Extreme course's) was drawn between Spawn, Link and Heihachi, and the draw came out Link every run. The mode's fights
  are set, to race the clock, so it is now Heihachi, as in Soulcalibur II HD Online (Spawn without the PS2's disc).
- **The Legend of Zelda's theme for Link**: the GameCube version plays Link's own music, the Zelda theme, in his
  character profile and the Exhibition Theater, in Arcade's destined battle against him and in several modes'
  fights; the Xbox's music has no such track. The guests' file now takes it from the GameCube disc, and it plays where
  the GameCube plays it. Build the guests again after updating (the launcher asks).
- **Link and Heihachi in the Records**: the Records' character usage page ranked the 24 characters of the Xbox's
  roster, and the guests' plays were counted as Spawn's. They now have records of their own, ranked on the usage
  and win ratio pages with everyone else, and kept in the save (records from before count as Spawn's, as they were).
- **The guests' loading picture**: while a guest's fight or profile loads, the picture shown was the Raphael, Talim
  and Yunsung one, which the game shows for anyone it has no picture for. They now have the black-and-white
  Soulcalibur II picture, the guest slot's, as Link has on the GameCube.
- **Link and Heihachi in Team Battle**: the computer's teams in Team Battle and Extra Team Battle never had a guest.
  The rows that have Spawn are the rows where the GameCube's teams have Link and the PS2's have Heihachi; with the
  guests built, Spawn's place in those teams is now Link, Heihachi or Spawn.
- **Touch controls on Android**: Guard (G) and A+G could stay held after their finger came up, or when fingers
  crossed over the buttons; they now let go, and every button lets go when the menu opens or the app goes to the
  background. Quitting from the menu no longer shows the "stopped" message (EkoSaputro14, #152).
- **The bonus fighters locked in the Museum's selects**: Lizardman, Assassin and Berserker have no profile and no
  ending; Character Profiles' and Character Ending's selects left their cells empty. They now show the metal locked
  box there, as in the Exhibition Theater and on the other consoles.

## 0.8.0-beta.1

Fixes, most from players' reports: Link and Heihachi in Extra Arcade, the menus in 4:3 in widescreen, the frame
meter while paused, a stray card on the stage select, and the stripes on Android handhelds with Qualcomm graphics.

- **The frame meter holds while paused** ([#37](https://github.com/tmcleroy/soulcalibur2-recomp/issues/37)): with
  Frame data on, pausing (Start) in the middle of a move kept the meter running, and the move's startup, active or
  recovery frames came out longer by the time spent paused. The meter and the numbers now count only frames the
  fight moved on.
- **No spinning card on the stage select**: with the guests built, choosing the same fighter for both sides from
  the grid's right-hand column (Raphael twice in Practice, for one) left that fighter's grid card turning beside
  player 2's portrait on the stage select. It now slides off with the others as the grid closes.
- **Link and Heihachi in Extra Arcade**: stages 3 and 6 of Extra Arcade can bring Spawn, where the GameCube's bring
  Link and the PlayStation 2's Heihachi, but Link and Heihachi never came up. Spawn's place in those draws is now one of
  the three, one not met yet in the run first.
- **Widescreen: the menus in 4:3**: in widescreen the menus and select screens were drawn across the 16:9 picture,
  so the character select's portraits came out squashed, its fighters stretched, and Survival's panels out of place.
  Everything but the fights (and the attract mode's fights and the Arcade ending) is now shown 4:3, black at the
  sides, as the game draws it; the fights stay 16:9.
- **Android with Adreno graphics**: the screens held while the game loads (the opening's notices and the namco
  logo) could show stripes and scattered specks on phones and handhelds with Qualcomm graphics, such as the Retroid
  Flip 2. On Android the shown frame is kept again only once the game reads it back, as before 0.6.

## 0.7.1-beta.1

Fixes from players' reports: the character select screen's frame in widescreen, and sharper pictures from the
PlayStation 2 and GameCube discs. Build the guests again after updating (the launcher asks).

- **Widescreen: the select screen's frame at the edges**: the gold pillars at the sides of the character select
  screen (and the menus' corner ornaments) stood a sixth of the way in from each edge in widescreen, as bars across
  the background. They are at the edges again, as in 4:3.
- **Sharper PlayStation 2 and GameCube pictures**: the PlayStation 2's title screens, Heihachi's portraits and
  illustrations, and his model's 8-bit textures had specks along every edge: a mistake reading the PS2's 8-bit
  image layout put some pixel pairs in each other's places. The GameCube's and PlayStation 2's title screens (640x448)
  were also shrunk to the Xbox's 512x512 by dropping columns and doubling rows, which made lettering jagged; they are
  now filtered. Build the guests again after updating (the launcher asks).

## 0.7.0-beta.1

Fixes and additions from players' reports: Link and Heihachi in Survival's and Time Attack's guest battles,
widescreen in its right shape, the other consoles' title screens, a choice of which gamepad plays which player, and
clearer messages when the guests can't be built. Build the guests again after updating (the launcher asks): the
other consoles' title screens come from them.

- **Which gamepad is which player's**: the launcher's Controllers page gives each connected gamepad Automatic,
  Player 1, Player 2 or Not used, and the game plays them so. A Steam Deck's own controls can be Not used, so two
  gamepads plugged into it play each other. With nothing chosen the gamepads play in the order connected, as before
  (recomp-common [#99](https://github.com/tmcleroy/recomp-common/pull/99)).
- **Link and Heihachi on their own stage in Survival** ([#112](https://github.com/tmcleroy/soulcalibur2-recomp/issues/112)):
  Extra Survival's courses fight Spawn at battles 10 and 40, on his stage, where the GameCube's fight Link and the
  PlayStation 2's Heihachi. Those battles are now one of the three, one not met yet in the run first, on that stage.
  As on the consoles, they are not drawn as Survival's other opponents, so the guests are met only in those
  battles, in the Chapel ([#112](https://github.com/tmcleroy/soulcalibur2-recomp/issues/112)).
- **Link and Heihachi on the Survival results** ([#112](https://github.com/tmcleroy/soulcalibur2-recomp/issues/112)):
  the results screen's beaten characters now show them when they were beaten.
- **Link and Heihachi count in the results' wins**: a run's total of wins on the results screen (Survival's and the
  others') left out the wins over Link and Heihachi, so 8 wins with one over Link showed 7.
- **Link and Heihachi in Extra Time Attack**: two of its courses fight Spawn at one battle, where the GameCube's
  fight Link and the PlayStation 2's Heihachi. That battle is now one of the three, as in Extra Survival.
- **Building the guests says what is wrong with a disc**: a GameCube or PlayStation 2 disc image that is another
  version, changed by a tool (trimmed, NKit, re-packed) or cut short now gets a message saying so (and, for a
  GameCube image that fails to convert, how it differs from the retail disc), where it stopped with "not a VGT bank"
  or "olnk entry cut short". On Android, a disc the system could not read whole is no longer taken as copied.
- **Widescreen in its right shape**: in the game's 16:9 mode the menus, screens and the fight's HUD were stretched by
  a third, and the fights about 6% too wide. The 2D now keeps its 4:3 shape in the middle of the picture (backgrounds
  and fades still fill it), and fights are shown at true 16:9.
- **The GameCube's and PlayStation 2's title screens**: with the guests built from those discs, the title screen
  shows the Xbox's, the GameCube's or the PS2's version of its picture at random, each with its own logo and
  copyright lines. Which of the three pictures it is still follows your save, as on every console. The guests need
  building again for it (the launcher asks).

## 0.6.0-beta.1

Fixes from players' reports.

- **No more "code 2" saving in Weapon Master** ([#103](https://github.com/tmcleroy/soulcalibur2-recomp/issues/103)):
  the game could stop with `kernel:user-apc-queue-full` as it saved. A part of the game that reads files kept up to 64
  finished reads waiting to be handled, and stopped at the 65th; like the Xbox, it now keeps as many as come.
- **The mouse cursor hides** ([#102](https://github.com/tmcleroy/soulcalibur2-recomp/issues/102)) over the game's window
  once the mouse has been still for 2 seconds, and comes back when you move it.
- **A Discord link** at the top of the launcher's Online page: where to find players for a match, tell us what to fix
  or add, and hear about new versions first.
- **The Museum's Character Ending and the bonus fighters** ([#91](https://github.com/tmcleroy/soulcalibur2-recomp/issues/91)):
  Lizardman, Assassin and Berserker have no endings of their own, but with Heihachi's last weapons had (or everything
  unlocked from the menu) the Museum offered Lizardman's, and choosing it showed nothing. Clearing Arcade with Lizardman also no longer gives Heihachi a weapon.
- **The bonus fighters in the Museum** ([#96](https://github.com/tmcleroy/soulcalibur2-recomp/issues/96)):
  Lizardman, Assassin and Berserker are left out of Character Profiles' and Character Ending's character select (their
  cells empty, as on the other consoles). They have neither a profile nor an ending; Character Ending showed them
  greyed, as if still to be unlocked, and Character Profiles let them be chosen.
- **Link's and Heihachi's pictures in the Art Gallery** ([#96](https://github.com/tmcleroy/soulcalibur2-recomp/issues/96)):
  Heihachi's two illustrations are in Illustrations (a tenth column), as on the PlayStation 2, not in Hi-Res. Special
  has a third row with the GameCube's and the PlayStation 2's own versions of the two black-and-white pictures with
  Soul Edge and Soul Calibur (Link's and Heihachi's, where the Xbox has Spawn's). **Build the guests again** on the
  launcher's Guest page to get them.
- **Inferno against Link and Heihachi** ([#90](https://github.com/tmcleroy/soulcalibur2-recomp/issues/90)): the
  final boss fought both guests in the style it has for Spawn. It now takes the form each guest's own disc has for
  them (the GameCube's for Link, the PlayStation 2's for Heihachi). **Build the guests again** on the launcher's
  Guest page to get it; until then it fights as before. Online, both players need the rebuilt file.
- **The European disc stopping in fights and in Records**: on the European (PAL) disc, Arcade and Survival stopped with
  "unresolved indirect call to 0x0014baef" as fighters attacked, and so did opening Options > Records. The C
  library's memmove, whose last bytes go through a jump table that the European program's translation had one arm
  short of, is now copied natively on both discs.
- **Weapon Master's character select on the European disc** ([#97](https://github.com/tmcleroy/soulcalibur2-recomp/issues/97)):
  the 1P frame stayed on the original fighters with Link or Heihachi chosen, and opened on Raphael when one of them
  was the character already. The select's sprites were looked for at the US program's place; on the European disc
  that also wrote into memory nearby.
- **Total play time in Records** ([#97](https://github.com/tmcleroy/soulcalibur2-recomp/issues/97)) counts again. It
  stayed at 0:00:00: the game's count of vertical blanks, its clock, was kept by a callback the Xbox's graphics chip
  ran and the port did not. The effects that blink or cycle by that clock move with it.
- **Unlock everything** ([#97](https://github.com/tmcleroy/soulcalibur2-recomp/issues/97)) now also unlocks the
  characters' endings in the Museum's Character Ending.
- **Fades between screens** ([#97](https://github.com/tmcleroy/soulcalibur2-recomp/issues/97)): leaving a screen, the
  game keeps its last picture up and fades it to black while the next one loads. Until the first fight the port had
  no copy of that picture to keep, so leaving the title screen (and the other screens before a fight) cut to the next
  screen's first, half-drawn frame (the title's "PRESS START" alone on black) and faded that. Not yet on Windows.
- **Sounds fading out instead of cutting off** ([#97](https://github.com/tmcleroy/soulcalibur2-recomp/issues/97)):
  most of the game's sounds, voices among them (Inferno's death cry was the one noticed, its tail heard as reverb),
  are stopped by letting them fade over about two thirds of a second, the Xbox sound chip's volume envelope. The port
  had no envelope and cut them off at once. The envelope's other shapes (a slow fade to a lower level) are heard too.
- **The launcher's "Rebuild the guests" notice** now looks only at the guests built for the Xbox disc chosen. A file
  left from the other release's disc, chosen before, kept asking for a rebuild after this one was rebuilt.
- **Inferno's moves against Link and Heihachi** ([#90](https://github.com/tmcleroy/soulcalibur2-recomp/issues/90)):
  as against Spawn and Necrid, Inferno now fights them with Nightmare's moves, as it does on the GameCube and the
  PlayStation 2. It took each guest's own moves.

## 0.5.0-beta.1

The European disc on Windows and Linux and with the guests, online play with a chosen input delay and country flags,
stages drawn sharp and moving as on the Xbox, the shine on metal, the Art Gallery's pictures as files, and fixes for
Link's and Heihachi's weapons, the bonus fighters' endings and the European disc. Both players need this version to
play each other online.

- **The European disc on Windows and Linux, and with the guests** ([#60](https://github.com/tmcleroy/soulcalibur2-recomp/issues/60)):
  the PAL disc plays on Windows and Linux as on the Mac (it stopped with "soulcalibur2-pal isn't here"), and Link
  and Heihachi can be built for it too. Not yet on Android.
- **Android: the guest discs' copy** shows its progress, and says why when it fails.
- **Input delay for the matches you host**: the launcher's Online page has an **Input delay** choice under Host (0 to
  8 frames; 2 unless chosen), which the one who joins plays with too.
- **Country flags in the waiting room**: choose **Your country** on the Online page (none unless you do), and the
  others there see its flag and name beside yours. Flags from flag-icons (MIT).
- **Export pictures** ([#82](https://github.com/tmcleroy/soulcalibur2-recomp/issues/82)): the menu's new Pictures
  page writes the Art Gallery's pictures (all three galleries, the guests' too) as JPEG files to `pictures/` in your
  user folder, and opens that folder.
- **Stage textures stretched and blurry** ([#23](https://github.com/tmcleroy/soulcalibur2-recomp/issues/23)): floors,
  walls, grass and water on almost every stage were drawn with one copy of their texture pulled across the whole
  surface, where the game repeats it many times. They are now tiled, placed and scrolled as on the Xbox, so the
  stages are as sharp as the original's and their water moves.
- **A thin strip along the bottom of the select and versus screens**: above the Xbox's resolution the last
  half line of the picture showed the fighters' portraits without the screen's frame and fade over them. In a
  match the black bars above and below the picture had a thin line of the stage's backdrop colour along their
  edges. Both are gone.
- **The shine on metal** ([#23](https://github.com/tmcleroy/soulcalibur2-recomp/issues/23)): armour, blades,
  shields and other polished surfaces have their reflection highlights, which follow the camera. They were drawn
  flat, the reflection picture stuck to the surface like paint.

Fixes from the European disc and Linux test builds ([#77](https://github.com/tmcleroy/soulcalibur2-recomp/issues/77)).

- **Link's and Heihachi's weapons in Weapon Master's shops and the Museum's Weapon Gallery**: each of their weapons
  is for sale beside Spawn's and has its row in the gallery. They are now their own: a weapon bought for one guest
  is no longer had by the other two, so **weapons Link and Heihachi had through Spawn's have to be bought again**
  (or use *Unlock everything*). What is bought is kept in the game's own save.
- **Weapon Master's character select**: its frame takes Link and Heihachi in, where they stood outside it.
- **A weapon effect icon drawn as noise** (European disc, with the guests): one of the effect icons on the Extra
  modes' weapon choice was a square of static for every character whose weapon has it.
- **"Press B to delete unusable data" ended in a black screen**: the game left for the Xbox Dashboard, which is not
  there. The save it cannot read (the other release's disc's) is now moved to a `saves set aside` folder beside the
  saves and the game starts over.
- **The in-game menu with a keyboard**: each key worked once, then not again until the window lost and regained the
  keyboard (seen on Linux; the same on every system). A gamepad was not affected.
- **Weapon Master above full speed**: starting a mission with the speed above Full stopped the game.
- **Arcade endings for Lizardman, Assassin and Berserker** ([#65](https://github.com/tmcleroy/soulcalibur2-recomp/issues/65)):
  all three got Spawn's ending. As on the GameCube and PlayStation 2, Lizardman and Assassin now have none (the game
  goes on to Game Over and the name entry), and Berserker gets Astaroth's.

## 0.4.0-beta.1

The bonus fighters unlock as on the Xbox, the menus' lettering in HD from the texture pack, weapon swing sounds, and
fixes for stuttering and repeating sound. Both players need this version to play each other online.

- **Assassin, Berserker and Lizardman** ([#47](https://github.com/tmcleroy/soulcalibur2-recomp/issues/47)): once
  unlocked (in Weapon Master), they can be picked in every mode, and their Arcade plays to the end. The character
  select screen's small portraits no longer show a seam and a doubled step beside Random in widescreen.
- **Sound stuttering** ([#54](https://github.com/tmcleroy/soulcalibur2-recomp/issues/54)): sound could stick on one
  short piece and repeat it for several seconds (most often after a pause, in busy fights). It plays on now.
- **HD menu lettering** ([#56](https://github.com/tmcleroy/soulcalibur2-recomp/issues/56)): the HD texture pack
  import now covers the menus' lettering (the titles, choices and help lines on every screen), in all 16 of its
  colours: 9 from the pack, the rest made from the pack's grey lettering in the game's own colours, read from your
  Xbox disc. Import the pack again on the Textures page to get it.
- **Weapon swing sounds**: the whoosh of a swing is heard again. Its pitch moves every frame, and each change started
  the sound over on silence, so it never played (on every system).
- **Music repeating a phrase** ([#32](https://github.com/tmcleroy/soulcalibur2-recomp/issues/32),
  [#34](https://github.com/tmcleroy/soulcalibur2-recomp/issues/34)): when the game was held up for a moment (the
  Steam overlay opening, a slow card, the system taking a while to hand back the window's picture), the music went on
  from part of the track it had already played and repeated it. Now the music waits and goes on from where it was.
- **Link's hair**: the locks framing his face are drawn again, fixing the dark gaps near his temples in character select and fights. The guests' file is rebuilt once.

## 0.3.0-beta.1

The GameCube HD texture pack, the European disc in its five languages on the Mac, and fixes: Linux starts without
shaderc installed, Heihachi's hair, and a Museum freeze. Both players need this version to play each other online.

- **HD textures** ([#11](https://github.com/tmcleroy/soulcalibur2-recomp/issues/11)): the GameCube version's HD
  texture pack for Dolphin (*Soulcalibur 2 Complete HD Textures*), imported from your own download on the launcher's
  new Textures page and matched to the Xbox's textures (about 4,300 of them: characters, Link included, stages,
  menus), drawn while **HD textures** is on (it also switches in the in-game menu, while playing). **Dump textures**
  writes each texture the game draws to a folder, for making your own pack.
- **The European disc** ([#17](https://github.com/tmcleroy/soulcalibur2-recomp/issues/17)): the launcher also takes
  the PAL (Europe, Australia) disc, which plays in English, German, French, Spanish or Italian (the **Language**
  feature). For now on the Mac only, and without the guests.
- **Linux: the game starts without shaderc installed** ([#40](https://github.com/tmcleroy/soulcalibur2-recomp/issues/40)):
  on a system without the shaderc library (Debian and Ubuntu without `libshaderc1`, Arch without `shaderc`) the
  game stopped at once with "code 2". The Linux folder now carries its own `libshaderc_shared.so.1`.
- **Heihachi's hair**: his white hair no longer shows teal and yellow highlights (the PlayStation 2 disc's material
  colours were read from the wrong place). The launcher asks to rebuild the guests' file once. Thanks to Unitghit
  ([#24](https://github.com/tmcleroy/soulcalibur2-recomp/pull/24)).
- **No more freeze in the Museum on a new save**: with the guest characters loaded, Mode Select showed Museum
  before anything in it was unlocked, and pressing Down in its empty menu froze the game. The Museum now shows once
  something in it is unlocked, as on the Xbox.

## 0.2.2-beta.1

A fix for the game closing with "The game stopped with code 2" as a fight loads, and clearer messages when the game
stops: what happened, in plain words, which log to send and where. Both players need this version to play each
other online.

- **No more "code 2" as a fight loads** ([#20](https://github.com/tmcleroy/soulcalibur2-recomp/issues/20),
  [#22](https://github.com/tmcleroy/soulcalibur2-recomp/issues/22)): the game closed itself when a sound reached a
  piece of data it couldn't decode (seen before Inferno in Arcade and in Weapon Master). That piece now plays as
  silence, as on the Xbox, and the game goes on.
- **When the game stops, the launcher says why and what to do**: what the code means in plain words (a part of the
  game this version can't handle yet, or a crash), the log of that run kept as `logs/stopped-<date-time>.log` (the
  game's log is written over at every start), **Show the log**, and **Report on GitHub**, which opens a new issue
  with its title filled in. Started straight from a Steam shortcut, the game shows the same in a box.

## 0.2.1-beta.1

Online play on Windows works: hosting no longer closes the game when the other player comes. Both players need
this version to play each other online.

- **Online on Windows**: hosting closed the game when the other player came, and no match began. The host's game
  starts over for the match, and on Windows the new copy was given its arguments without quotes, so a path with a
  space in it (the game's own save folder has one) came apart and the copy never started. It now starts with each
  argument quoted, and waits a moment for the copy before it to let go of the save.

## 0.2.0-beta.1

Soulcalibur II on Android phones and tablets, sharper pictures for 4K screens (up to 8x the Xbox's resolution),
steadier frames on 120 Hz Macs, an FPS counter, the character select laid out around the guests, and *Unlock
everything* now kept in your save. Both players need this version to play each other online.

- **Unlock everything is kept** ([#5](https://github.com/tmcleroy/soulcalibur2-recomp/issues/5)): the cheat
  unlocked everything only until the game was closed. The game saves its unlocks from a packed copy, which the
  cheat left as it was; it now updates that too, so the next save keeps everything.
- **Resolutions up to 8x**: 5x (3200x2400), 6x (3840x2880) and 8x (5120x3840) on the Graphics page, for 4K
  screens and fast graphics cards.

  ![Link and Heihachi at 8x (5120x3840), a part of the picture at full size](https://raw.githubusercontent.com/tmcleroy/soulcalibur2-recomp/v0.2.0-beta.1/docs/screenshots/resolution-8x.jpg)
- **Steadier on 120 Hz screens (Mac)**: the game's 60 frames a second now follow the display's refreshes, so on a
  120 Hz (or 60, 180, 240 Hz) screen each frame stays up for the same number of refreshes. Before, about one frame in
  thirty was shown for one refresh and the next for three, a small hitch every second or two.
- **FPS counter**: frames shown each second in the top right corner, on the Graphics page and in the in-game menu
  (off at first).

  ![The FPS counter in the top right corner of a fight](https://raw.githubusercontent.com/tmcleroy/soulcalibur2-recomp/v0.2.0-beta.1/docs/screenshots/fps-counter.jpg)
- **Android**: the launcher and the game in one app (`Soulcalibur2Recomp-android.apk`, 64-bit, Android 10 or later),
  with touch controls that are player 1's pad and work the in-game menu; Android's Back opens the menu. The discs
  you choose are copied into the app's folder.

  ![Soulcalibur II on Android with the touch controls](https://raw.githubusercontent.com/tmcleroy/soulcalibur2-recomp/v0.2.0-beta.1/docs/screenshots/android-touch.jpg)
- **Character select centred with the guests**: the grid, which the guests' fifth column made half a column
  wider on the right, is centred again, clear of player 2's model.
- **Character select in rows of five** ([#6](https://github.com/tmcleroy/soulcalibur2-recomp/issues/6)): with the
  guests, the 25 characters fill five rows of five, Link and Heihachi beside Spawn, and Random sits alone under the
  middle column. Down from the bottom of any column, or Up from the top row, goes to Random.

  ![Link and Heihachi on VS Battle's character select, the grid in rows of five](https://raw.githubusercontent.com/tmcleroy/soulcalibur2-recomp/v0.2.0-beta.1/docs/screenshots/select-link-heihachi.jpg)

## 0.1.0-beta.2

The first public release. Online play is smoother and easier to start: fights run at full speed on a Steam Deck, a host keeps playing while waiting for someone to join, and joining explains itself when the two players' guests differ. Also new: RetroArch's CRT and scanline shaders. Both players need this version to play each other online, and guests built by beta.1 should be rebuilt (the launcher's Guest page asks).

- **Licenses in every download**: each archive carries `THIRD_PARTY_NOTICES.md` and the third parties' license texts.
- **Online: a host plays while waiting**: hosting (from the launcher or the menu) no longer takes the controls away
  until someone joins; the game starts over for the match when they do.
- **Online: guests that differ are named**: joining a match whose guest characters were built differently (or on one
  machine only) says so, instead of "different builds".
- **Online: full speed in fights**: a fight saved the whole game's memory every frame for rollback, which held a Steam
  Deck (and its opponent) to about 48 frames a second; it is now saved only on frames played on a guess of the other
  player's controls.
- **Online: T opens the chat again**: the key was taken as already held before it was looked at.
- **Guests: a version stamp**: the guests' file records which release's converter built it, and the Guest page asks
  for a Rebuild when it is from an earlier one (online play needs both players' guests from the same).
- **Shaders**: RetroArch's CRT, scanline and edge-smoothing shaders (CRT Royale, CRT Guest, CRT Lottes and more),
  or your own preset, on the Graphics page and in the in-game menu.
- **Run-ahead removed**: it cost too much speed, even on fast machines. A `run_ahead` line left in `settings.ini`
  does nothing.

## 0.1.0-beta.1

The first release: Soulcalibur II (Xbox) as a native program for macOS and Linux (Steam Deck and Steam Machine
included), with the GameCube's and PlayStation 2's guests beside Spawn, a training mode, online play with
rollback, a free camera and widescreen.

- **Guests**: Link (from your GameCube disc) and Heihachi (from your PlayStation 2 disc), converted on your machine,
  stand beside Spawn on the select screens, in Arcade (to their own endings), VS, the Extra modes, Weapon Master and
  the Museum, with their profiles unlocked by clearing Arcade.
- **Training**: hit boxes, frame data with a frame meter, an input display, a combo readout, start over, a dummy
  that records and replays, health refill and infinite time; save states, pause, frame advance and speeds from 1/8
  to 8x.
- **Online play**: host from the launcher or the in-game menu, join with a code, from the lobby or by invitation
  from the launcher's waiting room; rollback in fights, the players' names, ping, chat (T), win streaks, and
  reconnecting after a drop.
- **Run-ahead** (1 or 2 frames): fights shown sooner after a press.
- **Free camera and photo mode**: fly the camera in fights and menus, pause and step the fight, hide the HUD (the
  picture then fills the screen) and take screenshots.
- **Widescreen** (the game's own 16:9) and resolutions up to 4x; an endless CPU battle; cheats; an in-game menu; a
  launcher that checks your disc, builds the guests, sets features and controls, and updates itself.
