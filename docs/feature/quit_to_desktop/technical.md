# Save and Quit to Desktop: technical notes

Status: in progress on `feature/quit-to-desktop`. The close flow and the text are done; the pause Save box button waits on step 0, which needs a Windows codegen tree.

## Decisions (2026-12-29)

- One button, **Save and Quit to Desktop**: it saves first, so nothing is lost.
- In the pause menu's Save box, after Save and Quit.
- Always on: no `[patches]` key (like the title screen's Quit).

## How it works

The Hardcore window close (`docs/feature/difficulty_settings/technical.md` 23.3) already does a Save and Quit and closes the window once the front end is up and a new `mainsave.bin` exists. The button reuses it:

1. **Guest thread.** The button's handler calls `fable2::difficulty::RequestSaveAndClose()`. It sets `g_save_before_close` and asks for a window close (`SetCloseWindow`'s function, which posts `RequestClose` to the UI thread). It does no file I/O.
2. **UI thread.** `OnWindowCloseRequested()` holds the close when `SavingLocked()` **or** `g_save_before_close` is set and a hero exists. From there it's the Hardcore path, unchanged: `ServiceCloseRequest` (world update, or the pad read while paused) runs `SaveManager_Save_824E8990` then `Game_QuitToFrontEnd_8233CAC8`, and `PollClose` closes the window.
3. The notice at the top of the screen says "Saving before the game closes" (`Game_QuitToDesktop_Closing_Title`), not the Hardcore title. The 15 s second-close escape stays.

Log lines say `[difficulty] Save and Quit to Desktop: ...` instead of `[difficulty] Hardcore saving: ...` when the button started the close.

## Step 0: read on Windows before writing the button

`generated/` is needed (any build on the Windows PC). Look up these, in `generated/default/fable_2_recomp.*.cpp`:

1. **`GuiMenu_AddButton_82408338`**: what it passes to `GuiMenu_SpawnButton_824083C0`:
   - the item name (`r4`): a fixed string, or built from the index in `r7`?
   - the parent (`r7`), the icon (`r6`), the ids (`r8`) and the event type (`r9`);
   - how the label key in `r4` turns into the wide text in `r5`.
2. **`PauseMenu_HandleEvent_82412378`**: where it reads the type-2 event's id (0/1/2, at event `+8`), and what an id it doesn't know (3) does.
3. **In game:** whether the Save box draws a fourth button at all, or has room for only three. If it can't, stop: the fallback is an item on the pause wheel, which needs its own research.

## Still to do

- `src/menu/pause_menu.cpp`: add the button after Save and Quit (from the `GuiMenu_AddButton_82408338` override in `Difficulty.cpp`, return address `0x82842A00`), and override `PauseMenu_HandleEvent_82412378` for id 3.
- Manifest comments on `GuiMenu_AddButton_82408338`, `GuiMenu_SpawnButton_824083C0` and `PauseMenu_HandleEvent_82412378` with what step 0 finds.
- `overview.md`, the `docs/README.md` row, and the in-game tests.
