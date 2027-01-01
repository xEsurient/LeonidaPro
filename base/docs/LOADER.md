# Loader

The payload is a small program that runs beside the game. It puts the menu's code, the *core*, into the
game, and stays until the game closes to keep the log and the settings file, and to read songs.

```
  loader (its own process)                  game
  ------------------------                  -----------------------------
  picks the offsets, checks them            core and its table of addresses
  maps memory, copies the core    ------>   header and footer images
  points three slots at the core            the core's trampolines
  saves log lines and settings    <------   shared block
```

Before it touches the game, the loader also reads `themes.txt` and `header.bmp` from its folder (`own_look.cpp`). It checks
their sizes and everything in them, turns the picture into 256 colors like the built-in ones, and leaves out what is wrong.
The header stays with the loader, and goes to the room of the banners when the menu asks for it. That room is larger only when
the header and the largest footer need more than the largest banner (`banners.hpp`), within the limit in `map.cpp`.

The core runs inside the game, so a native call or a memory read is an ordinary call or read.

Newer systems (seen on 14.42) let nobody read or change the game's code, and refuse the usual writes from outside while
the game runs. Attaching as a debugger does allow writes, but it breaks the loading of the game: afterwards the map, the
pause menu, cars and far places do not load any more, even when nothing is left in the game. So the loader **never
attaches**, and the game never stands still:

1. It writes a small routine to the last 256 bytes of the game's data, which nothing uses, and lets that data run for a
   moment. This is the only time that memory is both writable and executable.
2. It points the controller slot at the routine. The next time the game reads the controller, its own thread asks the
   system for the menu's memory, fills it, and makes the part for the code read-only.
3. It puts the slot, the room and the protection back, and waits until no thread is in the routine.
4. It writes the menu to the new memory, makes its code executable, and changes the three slots.

Writes go to the place that the game's page tables give for an address (`direct_memory.cpp`), and only to pages of the
game's data or of the new memory that are there. Before the first one, the pages of the slots must look the same that way
and through the system. Each part is compared before it is written, and read back after. The game's code is never changed.

## What happens, in order

| Step | File | |
|---|---|---|
| Wait for the game | `wait.cpp` | Up to five minutes for it to start, then a minute for its modules to load. A game that closes before story mode may be started again; the chosen resolution is then not set a second time. A lock file stops a second loader while the first is at work. |
| Pick the offsets | `game.cpp`, `builds.cpp` | By the addresses of functions in the game's data, see [OFFSETS.md](OFFSETS.md). The version in the game's `param.json` only says which one is tried first. |
| Check them | `game.cpp`, `slots.cpp`, `verify.cpp` | At least nine of ten natives have their uid at their address, and the controller slot is filled. Where the code cannot be read: three known slots hold their routine or one from outside the game, and natives without an address stay grey. Only reads. |
| Wait for story mode | `wait.cpp`, `story.cpp` | The player exists, the HUD is loaded and frames advance. Loading earlier can leave a black screen. |
| Make room | `handover.cpp`, `leaving.cpp` | Only when a menu of an earlier loader is in the game, see below. |
| Put the menu in | `map.cpp`, `errand.cpp`, `direct_memory.cpp`, `stub.cpp` | As above. If a step fails, the slots are put back; new memory stays until the game ends. |
| Stay | `main.cpp` | Copies new log lines and saved settings to `/data/<id>/`. |

## Sending another version

A newer menu can take the place of the one in the game, without a restart. A loader has a lock on `/data/<id>/loader.lock`, and
writes into that file where its menu is: its memory, its parts, and the three slots with what they held before
(`loader_lock.cpp`). A second loader first checks the game like any other, waits for story mode, and then (`handover.cpp`):

1. compares all of that record with the game, and looks for everything that the new menu will need. Nothing has changed yet.
2. asks the menu to leave. The core agrees only while the player can play, and does not type or travel. After 20 seconds
   without an answer the loader takes the question back, and the old menu goes on.
3. waits while the core leaves (`leaving.cpp`): it saves the settings, turns everything off (`MenuDefinition::turnOff`), gives the features
   two seconds and as long as they are busy (`Feature::isBusy`) to undo what they did, takes its objects out of the HUD, and puts
   back each pointer to its memory that it wrote into the game. The engine of the HUD keeps a list of the values it gave out, so the core
   also follows the lists of all movies it was in (`isAnyValueLinked` in `gfx.cpp`).
   From then on its hooks do nothing.
4. waits for the old loader to end, which it does when its core is gone. If that loader ended before, nothing has to be waited for.
5. points the slots at what they held before, and waits until no thread was in the menu for a second. The trampolines count.
6. looks through the data of the game for anything that still leads to the menu.
7. lets the game's own thread give the memory back, with a small routine like the one that asks for it.

After that the game is as it was before the first menu, and the new one goes in the usual way. 
When something may still lead to the old menu after 5 or 6, or the system does not take the memory back in 7, that memory stays until the game
ends. This harms nothing: the slots do not lead there any more, and whatever still does finds a menu that does nothing, where a freed page
would end the game. The new menu then goes beside it (`Handover::Parked`, `isBesideAnother` in `map.cpp`), at the next free place like
`oddRegion`, and only in memory of the loader, as the game may not have enough of its own for two. A loader that is sent later does the same.
When a slot or the room of the routines cannot be put back, no other menu goes in, and the game has to be restarted.

Menus up to 1.48.0 cannot leave; for them the loader only says so. The first line of a `LeaveBox` and the record in the
lock file are used between versions, so their layout must not change. A new layout needs another `expectedMagic`.

A feature that gives the game a pointer to the menu's memory must do it with `memory::write`, so that the core knows of it, and one that
makes objects in the HUD needs `leaveHud`. One that needs more than two seconds to undo something, or may have to wait for it, needs `isBusy`.
A routine that the game calls through such a pointer begins with a `Visit` (`ol/visit.hpp`), so that the memory waits for its thread.
What does not end within 30 seconds of play, or a HUD that is not drawn for 10, counts as left behind, and the memory stays.

## Memory of the loader

The menu goes into memory of the loader, which does not count for the game: on firmware 14.42 the game keeps the 2 MB of flexible memory that
it has left, while the old way takes all of it. The idea is from OpenLeonidaMenu 0.7. `make SHARED_STEP=0` builds the old way only, and
`make shared-tests` builds three payloads for a console on which it does not work. Each goes further than the one before:

| Build | What it does in the game |
|---|---|
| `shared1` | opens and maps the memory, compares all of it, gives its code the right to run, and gives it back. No code runs in it. The menu goes in the old way |
| `shared2` | also runs three instructions on each page of the code, then gives it back. The menu goes in the old way |
| `shared3` | leaves the menu in it |

1. `SharedMemory::create` makes the memory and fills it. `tryHere` runs code in it in the loader first, where a crash is caught.
2. `SharedGame::open` lets the game open and map it (`shareStub`), and takes the name away at once. The loader reads all of it through the system and compares.
3. The game makes the code read-only for an entry of its own, the loader gives it the right to run, and the game calls each page once (`tryStub`).
4. The menu is written through the loader's own view of the memory. The game has the code only as read and run.

When a step is refused, the game gives the memory back and the menu goes in the old way, with its limit of 0x350000 bytes. When that cannot be given back,
nothing else is put in. A crash of the game while code runs in the new memory cannot be caught. For that, `/data/<id>/loader.shared` is there from
the first try until the menu has worked for 10 seconds. When it is left over twice, that version uses the old way until somebody removes the file.

A later loader of any version takes such a menu out in the same way as the others, up to 0x1000000 bytes.

The lines `left ...` say what `sceKernelAvailableFlexibleMemorySize` and `sceKernelAvailableDirectMemorySize` answer in the game.

## Notifications

The loader has no window, so it uses notifications of the console, from `notify` in `log.cpp`. The first one shows that it is
running: *Waiting 5 minutes for the game to start*, or *Game found* when the game is there. After that it only
speaks up when it stops, with the reason. In story mode the menu itself shows which buttons open it.

## Newer versions

`update.cpp` reads one small file over HTTPS once the menu is in the game: `menu/VERSION` on the default branch, whose address
the GitHub workflow passes as `UPDATE_URL`. Other builds have no address and never look. The answer only counts when it is a
version number. The certificate is not checked here, and nothing is installed by itself. The setting `update_check=0` turns it off.
The loader shows a notification of the console, and About (`about.cpp`) a text in the game's own help box.

The request runs on a thread of its own. The libraries for it are opened before, on the main thread: that uses the same way
into the system as the work on the game, which two threads must not use at the same time.

## Installing a newer version from the menu

When that check found a newer version, About has a row that installs it. After the second press the core writes the version into
its `InstallBox`, and the loader (`install.cpp`, `web.cpp`) does the rest, on a thread of its own, so that the menu goes on meanwhile:

1. The version has to be the one that the check found, and newer than this one.
2. Two requests have to fail, or it stops: one to GitHub without any authority, and one to a server of GitHub under a name that is
   not in its certificate. So a console that does not check is noticed, see below.
3. It gets `<id>-v<version>/<name>-v<version>.elf.sha256` and then the ELF from the releases of the repository that `UPDATE_URL` belongs
   to. `gen_build.py` makes that address; for one that is not on `raw.githubusercontent.com` there is none, and no row. The tag and
   the names are those of the GitHub workflow. Redirects are followed by hand, at most three, to the same repository or
   to `*.githubusercontent.com`. All of it may take three minutes, and the ELF may have 16 MB. It stays in memory.
4. The checksum has to be right, and the file an ELF for x86-64 with all its parts and with the text of the version in it.
5. It sends the ELF to `127.0.0.1:9021`, as a computer does. When it cannot send all of it, the connection ends
   with an error and not like a whole ELF. The memory is given back right after.
6. The new loader takes the place of this one as above. It asks the menu to leave only after it is running, so by then everything
   is sent, and this loader can end at any moment. When it is still here after two minutes, About says so.

Until 7 nothing in the game changes, and every failure leaves the menu as it is. The state goes back to the core through the same box: the
core shows it in About and the help box, and also notices when the loader does not answer at all.

**Every server here has to prove that it is GitHub**, for the checksum as well, as the checksum comes the same way. `web.cpp` turns on the
checks of `libSceHttp` for the authority, the name and both dates, and loads the authorities in `authorities.hpp`: the library
brings none. When a server is refused, or the library does not take the checks, the menu says so and tells the player to send the
ELF from a computer. There is no second try without the checks. A wrong date on the console is one reason, and the menu names it. Not
checked: whether a certificate was revoked, and who may publish releases in the repository.

## The stored copy

Installing only changes what runs. The next start uses the copy that Payload Manager or an autoloader has, so that one follows
(`store.cpp`). The new version does it, not the old one, and only after its menu has worked in the game for 30 seconds: a version that
crashes never becomes the stored one.

1. While the new version is on its way, the old loader writes what the player agreed to into `/data/<id>/loader.store`: the version and the
   files that About showed. It takes that back when the new version does not come.
2. After its 30 seconds the new loader reads it, adds that the version is proven, does the work on a thread of its own, and removes it. When
   the console is turned off in between, the next loader goes on with it, also when that is the old version again.
3. PS5 Payload Manager (`manager.cpp`) is asked at `127.0.0.1:8084` with our menu id: `info`, `status` with `refresh=1`, then `update` for each copy
   that came from a list, and only when that list has the version that runs. It downloads the file itself, and its autoload and favourites stay.
   When its list is late, it is busy or has no internet, it is asked again every 5 minutes, up to 12 times. `launch` is never used, as it
   would start a second menu. Copies that were added by hand (`local`) cannot be updated that way; About says what to do.
4. Files are looked for only in `payloadFolders()` (`keep.cpp`), without the folders inside them and without links. **Nothing reads or writes
   the folders of Payload Manager or `ps5_autoloader`**: files there have checksums, and a broken one breaks every start.
5. A file counts as ours by its content (`mark.cpp`). Since 1.52.0 each payload has a mark (`own_mark.cpp`) that leads to its own first instruction
   and to a text like `leonidapro 1.52.0`, so a program that carries our payload in it is not taken for one. The 19 releases before
   that are known by their SHA-256. Check-only builds have no mark.
6. The release is downloaded and checked again as above, once for all files. It is written beside the old file as `.new` and read back, a copy
   of the old one becomes `<name>.bak`, and one rename puts the new one in its place, with the same name and permissions. Whenever that
   stops, there is a whole file. A `.bak` that is not ours stays, and then nothing is replaced.

About looks when it is opened, at most once a minute, and changes nothing then. Pressing the row "Stored copy" twice does the same work for the
running version, such as after sending a newer one from a computer. When there is surely no copy, that makes the first one as `/data/<id>/<name>.elf`, for who
wants to point an autoloader at it. `update_keep_file=1`, which has no row, makes that one after each installation too.

Two builds can have the same version. A build from a computer (`COMMIT` is not a commit, see `isReleaseBuild()`) is a test build, and its mark says so behind the
version: `build=<COMMIT>`. When a release runs and a stored file has its version but another build ID or none, the SHA-256 of the release on GitHub decides: another
one counts as older. Before anything with the same version is replaced, the download has to have the build ID of the menu that runs. A test build compares nothing,
as it cannot tell which one is newer, but About lets the player install the release with its version, and that one may take its place in the game
(`MenuRecord::isSame()`).

## The three hooks

| Hook | Place | Calls |
|---|---|---|
| Controller | import slot of `scePadReadState` | `ol_core_controller`: hides from the game what the menu uses, presses the buttons that a feature asks for, writes the sticks, and runs `ol_core_tick` with the script lock |
| Render | `Acquire` in the render context's vtable | `ol_core_render` |
| Image | `LoadProtocolImage` in the ImageCreator's vtable | `ol_core_image` |

The slots are pointers in the game's data. The core starts by itself on the first hooked call. Several calls can come per
frame, so the tick compares the game's frame number.

A backport of the game or another tool can have put a routine of its own in a slot, outside the game or right behind it.
The core then calls that one instead of the game's. Only when two of the three slots lead to the same small part of memory
is it a menu, and the loader stops.

The game goes on reading the controller in its pause menu, where its scripts stand still. So the core looks at five values
(`paused_a` to `paused_e` in the offsets) and does not tick while all of them are set. Some are
also set while the world loads. The log has a line each time the menu stops or goes on for this.

The core still has the sound hook and music, but the loader does not serve them any more: songs need writes while the game
runs. The temperatures are asked for once, and given up when the system refuses the write.

## When the menu appears

The HUD is already on during the flyover after the loading screen. `base/core/src/play.cpp` tells it from
real play with three game variables. A typical start:

| Seconds | On screen | `loading` | `focus` | `warp` |
|---|---|---|---|---|
| 6 | intro and loading art | 2 | 0, then 2 | changes |
| 32 | flyover with a tip box | 0 | 2 | 0 |
| 40 | black | 0 | 0 | 2, then 3 |
| 41 | the player, in control | 0 | 0 | 0 |

Play starts when all three have been zero for 30 frames. Scripts also use `focus` and `warp` during
play, so after that only a loading screen or a missing player ends it.

## The shared block

`SharedBlock` in `base/core/include/core/shared.hpp`. The core writes log lines into a ring of 8, and the
settings text between two steps of a counter, so the loader can tell a finished save from one in
progress. While the game closes, its memory reads as zeros; the loader checks that a save is whole
before it replaces the file.

## Music (not served by this loader)

`MusicBox` in `base/core/include/core/music_box.hpp` is the part of the shared block for songs. Each field is written by
one side only.

- The core writes which song it wants. The loader opens the file, and writes its sound into a ring for about 170 ms, at
  the 48 kHz of the game. It looks every 10 ms while a song plays.
- The core takes 256 frames from the ring each time the game makes sound, and says how far it is. When the station is
  not heard, nothing is taken and the song waits.
- `song.cpp` reads the files. To support another kind, add a `SongDecoder` for it to the list `kinds`.
- `base/third_party/` has the decoders for MP3, FLAC and Ogg Vorbis. They are not our code, are in the public domain,
  and stay as they came.

## Memory

The game has 3.4 to 4 MB left for the menu, depending on its version, and an allocation above that fails. The core with
all its arrays, the images and the shared block have to fit; `base/loader/src/map.cpp` checks it when the menu is
built. The images get 256 colours each, which `base/tools/embed_images.py` chooses, and their pixels are packed. The core
unpacks one when the game asks for it (`base/core/src/unpack.cpp`), straight into the texture. A smooth picture without noise
takes half the memory of a photo.

## When it does not work

Read `/data/<id>/loader.log`. The first line has the versions of the menu and the base, the next ones
the game version and each step.

| Log | Meaning |
|---|---|
| `is not supported` | there are no offsets for this game version; the supported ones are listed |
| `slot not ready` | the game is still starting |
| `a menu is in the game already` | another menu, or this one from before: restart the game |
| `nothing was changed` | the line before it says what was missing |
| `natives 3/4` | an address is wrong for this version, or a backport changed the native; the next lines say which. One in ten may differ |
| `of a backport or another tool` | the slot was changed before; the menu works with it |
| `something else in the game` | the address is wrong for this version |
| `memory: hooked yes, stage 0` | the game did not read the controller, or could not run the routine |
| `memory: the game ended at stage 0` | the system does not let the game run code from its data |
| `Hooks gone yes` | loading failed; restart the game to get its memory back |
| `a loader is running whose menu cannot leave` | the menu in the game is 1.48.0 or older: restart the game |
| `handover: not possible` | the menu in the game is not the one in the lock file, or another tool uses its slots; it goes on |
| `handover: no answer` | the player was not in control for 20 seconds; the old menu goes on. Send it again while playing |
| `still leads to the menu` | the game has a pointer into the old menu, so its memory stays: restart the game, and report the line |
| `handover: the memory cannot be given back` | the same for a thread or a pointer that the core knows of |
| `install: FAILED` | the line says at what; the error is of the system or the web server. The menu goes on |
| `install: FAILED ... reasons` | why a server was refused, added up: 4 its name, 8 its certificate is over, 16 it has not begun, 32 nobody known signed. With 32 GitHub may have gone to another authority: add it to `authorities.hpp` |
| `store: ... state` | a stored copy and how it stands, in the order of `StoredOne::State` in `store.hpp`: 0 as this one, 1 older, 2 added by hand, 6 the list is late, 7 busy, 8 no download, 9 updated |
| `store: ... has our name, but` | a file that is no release of ours: a test build from before the mark, or damaged |
| `nothing listens where payloads go` | no ELF loader on port 9021: start one, or send the menu from a computer |
| `another loader is already running` | it was sent twice; the first one goes on |
