# PicoOS Notepad

Notepad edits one UTF-8 text file at a time. The default name is `notes.txt`.
Files are stored through PicoOS's application-scoped file service, which maps to
the Notepad data directory on the PicoCalc SD card and uses atomic replacement
for saves.

- Type in the filename or document fields.
- Enter creates a new line in the document.
- Arrow keys move the document cursor; Tab changes controls.
- New clears the current document, Load reads the named file, and Save replaces it.
- Export first saves the document, then opens PicoOS's destination picker. The
  picker offers the public Shared folder and configured SMB shares without
  exposing share paths or credentials to Notepad.
- Escape cancels an active export or returns from Notepad; F10 is the resident
  global app-exit shortcut. Unsaved New, Load, and Escape-return actions require
  confirmation.
- F2 opens the resident character grid for inserting supported symbols.

The document limit is 8 KiB. Text is validated UTF-8, cursor movement and
deletion operate on complete code points, and CRLF files are normalized when
loaded. Only Enter inserts a stored newline; word wrapping is visual and leaves
the saved text unchanged.

Editing and focus changes use the shared Form's partial repainting. The symbol
picker is a registered overlay: selection repaints its changed cells/description,
and closing it restores the covered document without clearing the whole screen.

Network export is optional. When PicoOS does not advertise its file-exchange
service, the Export button remains disabled and local editing, loading, and
saving continue to work.
