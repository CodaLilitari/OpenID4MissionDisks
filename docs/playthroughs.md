# Mission playthroughs

The development build reaches the scripted exits on all eleven disks. Nine games have a victory route. Disks 8 and 9 are interactive aircraft viewers, so their routes finish a tour and confirm the exit. The [v0.3.0 downloads](../README.md#download-v030) predate these changes.

Use the [mission sweep](traces.md#check-all-eleven-disks) with fresh external build and trace folders. It uses the catalog to identify the supplied copies and checks both execution modes. Each [route entry](../tests/inputs/mission-routes.json) specifies its [input file](../tests/inputs/missions), step count and expected observations. The events are mouse coordinates and button states. The routes need the original projectors.

## What the routes exercise

A tick counts one call to advance the engine. A score frame belongs to the movie and can recur. Checkpoints include both, followed by selected fields such as button state, clicked channel, sound, pixel checksum or quit state. One tick can dispatch many handlers or present several intermediate images.

| Disk | Route | Ticks | Events | Checks | What to look for |
| ---: | --- | ---: | ---: | ---: | --- |
| 1 | `supreme-win` | 1,129 | 18 | 25 | Select destinations, reach Earth and fire in time. |
| 1 | `supreme-retry` | 2,309 | 29 | 20 | Two late launches, infection, retry, victory and exit. |
| 2 | `science-win` | 1,739 | 75 | 59 | Identify three symbols, operate the slide, move the samples, reject one mixture, return both samples and finish three pairs. |
| 3 | `warrior-win` | 942 | 41 | 31 | Give a wrong response, restart the sequence, repeat five prefixes and fit three pairs. |
| 4 | `nav-win` | 649 | 53 | 40 | Select three destinations, try an incorrect code, enter the displayed digits and reach splashdown. |
| 5 | `steve-win` | 712 | 41 | 38 | Fail on power, retry, connect three wires, enter the code, align, launch and decline another round. |
| 6 | `dave-win` | 1,079 | 62 | 21 | Match the waveform, aim the dish, complete the upload and dial the link. |
| 7 | `prez-win` | 1,507 | 24 | 22 | Get an initial denial, eject and reinsert the card, then select three targets. |
| 8 | `alien_f-tour` | 528 | 40 | 50 | Hold all four rotation buttons in turn, visit the pages in both directions and check help, cancel and exit. |
| 9 | `f18-tour` | 620 | 52 | 62 | Run the same controls against the second viewer and its own set of pages. |
| 10 | `bomber-move` | 320 | 6 | 11 | Move across the two approaches without pressing. |
| 10 | `bomber-hits` | 320 | 10 | 11 | Repeat those moves with two press/release pairs. |
| 10 | `bomber-retry` | 456 | 8 | 12 | Let damage reach the limit, restart at wave one and exercise manual reset and exit. |
| 10 | `bomber-win` | 1,347 | 185 | 34 | Clear all six waves, reach the result and exit. |
| 11 | `area51-win` | 1,085 | 14 | 21 | Reject a cargo choice, retry, fly the mission and reach the successful report. |

The eleven primary routes use 11,337 steps. All fifteen use 14,742 steps, 658 events and 457 checks. Thirteen end with a scripted quit. The two short Disk 10 comparisons deliberately end in flight. The primary routes invoke 7,159 handlers. With the extra comparisons and retries that rises to 9,032 calls. Both totals count repetitions. Static dispatch counts show how much compiled code ran. They do not establish that the original player did the same thing.

## Original-player evidence

The [sample manifest](../tests/inputs/mission-windows.json) records the catalog SHA-256, the native tick, the elapsed time in the original Windows run and a SHA-256 of the observed RGB bytes. Coordinates are left and top inclusive, right and bottom exclusive. A sample without a rectangle covers `[1,1,639,479)`, the 638 × 478 interior outside the host border. Of the 434 samples, 385 cover the full interior and 49 check a specific region. They contain 378 distinct RGB hashes. Different runs have separate clocks. Compare the run label and the input landmark before comparing times.

The [reference tests](../tests/test_mission_reference.py) can reproduce the native side from installed disks with Pillow. The original side used the [isolated Windows host](windows-reference.md#how-the-reference-was-made) with verified disposable copies. Inputs were posted to its game window and aligned to visible prompts. Where a prompt varies, the original run responds to its own display. Repeated appearances of an identical image are useful for checking state, but cannot locate a unique moment in the original run.

To investigate a difference, first reproduce the event sequence with enhancements off. Compare the first differing field, the score frame, the input phase and the corresponding region. A full interior match says nothing about offscreen state, unobserved frames, wall-clock speed or sound at the speakers. Keep the movies, translations, full traces and captured images private.

### What the original players showed

**Disk 1.** The radar, travel and Earth recordings use separate starts. At tick 102 the [radar edge](windows-reference.md#oval-boundaries-and-film-loops) agrees with the four bands around the moving target at 2,711 ms. In a second comparison at tick 1298 on the retry route, clipping removed 660 differences. The two recorded regions agree and 4,336 pixels still differ elsewhere. The travel run follows the selected ship to Earth. The native route keeps the scripted selection through the next movement at tick 368. On Earth, firing at the same control at 99,780, 104,480, 108,150 and 111,962 ms in response to the changing sky reached victory at 122,468 ms and credits at 133,819 ms. In the retry recording, infection followed two launches, before the attempted third shot. The success condition depends on elapsed time even when the user keeps clicking. The original host's speed varies with capture frequency. Do not use these times as a fixed input schedule.

**Disk 2.** The title and lab samples have separate clocks. Compare the sample tray before the first grab and after each return. At native tick 670 the press at (144, 343) lands inside a visually empty corner of the front sample. The press at (167, 380) at tick 856 falls outside its matte and selects the rear sample. This difference determines which colors the player moves. In the Windows lab run, the three flashes repeated a symbol. The native route has different prompts and rejects one pair. The original run rejected two before the successful sequence. The lower animation repeats. Tick 183 matches the entire title view at 17,561 ms, also seen at tick 129.

On the result screen, [reverse ink](windows-reference.md#indexed-color-and-resizing) corrected the figure. Waiting 189 more steps before the exit press exposes two complete matches. Compare ticks 1692 and 1696 with 595,697 and 603,730 ms in the lab. At the second match, the last seven differences came from pointers drawing below their [film loop](windows-reference.md#oval-boundaries-and-film-loops). Tick 1697 clicks Exit. The next image check at 1712 matches 604,998 ms. These observations establish the image sequence. The display rate depends on the host.

**Disk 3.** After a deliberate mistake, the original sequence was 22232, while the native route saw 13323. Each reached the pairing stage and completed three pairs. The blinking lights and the small oval agree at seven early samples, including tick 116 at 29,522 ms. The [vertical stripe pattern](windows-reference.md#oval-boundaries-and-film-loops) agrees during pairing. The success animation matches at ticks 881, 883, 887, 888, 891 and 893. The original closed after 323,215 ms.

**Disk 4.** The original displayed 379, 937 and ultimately 929 for the three satellites. A delayed 864 failed as the prompt changed. The native route uses a deliberately wrong 111 before entering 439, 866 and 729. The keypad matches in the middle encounter. Both players went through splashdown, the success message and credits. The original closed at 408,088 ms. The sampled pictures do not establish how long a code remains valid.

**Disk 5.** The [separate cockpit comparison](windows-reference.md#disk-5) checks all 51 panel images. In a longer run the original accepted the password from its own display and four adjustments to the targeting controls. After the final confirmation at 117,915 ms, four distinct result images match through the whole interior. The same image at 122,066 and 124,650 ms appears at ticks 465 and 498. A [collapsed text field](windows-reference.md#collapsed-text-field) accounted for the previous 12-pixel difference. The failure at tick 219 and a frame during the credits at 590 also match across the interior, including the upper edge. The original closed at 150,958 ms.

**Disk 6.** The waveform, satellite target, signal panel, upload and terminal sequence led to the replay prompt and credits. The original target was in slot 7, the native target in slot 3. Compare the signal panel after acquisition and the six terminal samples. The original closed at 335,804 ms.

**Disk 7.** The 12 × 11 indicator in the opening flashes between two states. Compare ticks 52, 53 and 54 with 7,464, 7,698 and 8,432 ms in the indicator run. All four lit ticks in the idle test match the lit region. Elsewhere the closest full picture at 53 still differs by three pixels. The original denied the first attempt, then accepted the reinserted card and three targets. The references include the change from ready to selected and later result and exit states. See the [display and cursor measurements](windows-reference.md#disk-7-display-and-cursor).

**Disks 8 and 9.** The two original tours used 31 and 43 presses and closed at 128,082 and 142,083 ms. The 39 alien fighter and 51 F‑18 samples include rotation, gallery navigation, technical pages, help, cancellation and exit. The move at tick 146 clears the menu highlight before the first turn. That state matches the original at 24,620 ms and 24,093 ms, respectively. Each viewer has six full interior matches during rotation. The [stage test](../tests/stage_test.cpp) also follows eight successive views on a single held press and checks two against the Windows images before releasing the button. The samples identify orientations in order. They do not measure the exact rotation rate.

The gallery checks start at tick 209 on Disk 8 and tick 206 on Disk 9. Compare five images 15 steps apart. Going back brings up the same second page again. The first and last images on page one differ because the pointer initially highlights a menu button.

**Disk 10.** The paired controls use the same moves. The additional two presses in the firing run were tied to aircraft positions in the original Windows view. In the move-only run the damage meter changed by 69,518 ms and remained changed through 115,817 ms. With presses at 63,793 and 67,128 ms it retained its starting value through 105,621 ms. Check the strip `[6,428,146,464)` at ticks 304 and 320 in both runs. The separate [beam comparison](windows-reference.md#disk-10-beam) checks the first hit during an input handler. The meter alone cannot show which shot hit a particular aircraft. The [ground attack comparison](windows-reference.md#disk-10-ground-attacks) checks which buildings remain standing.

In a continuous Windows run, the first five promotion panels matched, including the rank, countdown and shield display. Compare ticks 354, 547, 740, 935 and 1126 with 130,943, 245,129, 325,981, 426,080 and 516,282 ms in `promotions`. That run reached level six and lost. The separate `selector` run used the shield selector at (63, 413) to start at level six. After a reset it selected six again at 285,330 ms. The study grid at 389,452 ms showed two remaining buildings. The final two attacks at (235, 220) and (517, 236) led to Bladecommander. All twelve interiors at ticks 1290–1301 matched the original between 407,436 and 412,670 ms.

The first exit press in that run arrived early. The original began another simulation, took a manual reset, accepted the next exit press at 444,114 ms and closed after the credits at 454,728 ms. The native route wins all six waves in one run and exits on the first attempt. The original observations establish the promotions, final result and exit across separate attempts. A single uninterrupted original win from level one remains unverified.

**Disk 11.** An early selection led to the unsuccessful report. A separate run reached the successful report after a retry. The replay at tick 940 matches the original at 162,923 ms. The credits also agree at five checkpoints from ticks 952 to 960. That original run closed at 183,561 ms.
