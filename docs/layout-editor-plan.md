# Plan: interactive layout editor

Replaces the automatic "pieces to layout" step with an editor: an initial automatic
arrangement, followed by drag, rotate, mirror and the other usual functions.

## Approach

The existing autoplacer (`VLayoutGenerator`) stays. Today
`MainWindowsNoGUI::LayoutSettings()` turns its result straight into read-only scenes.
Instead, the result fills an editable layout model, and the scenes, export and print
data are built from that model.

```text
pieces -> VLayoutGenerator (autoplace) -> LayoutModel <-> editor (drag, rotate, ...)
                                              |
                           papers / pieces / piecesOnLayout -> export and print (as now)
```

## Phases

Phase 5 is to be built directly after phase 2, so that edits survive closing the
application as soon as editing works.

### 1. Layout model, no visible change

- Give `VLayoutPiece` the pattern piece's ID. It has none today, and the input order
  comes from a `QHash`, so it isn't stable.
- Add `LayoutModel` in `src/libs/vlayout`: sheets, unplaced pieces, and for each piece
  its sheet, center position, angle and mirror flag.
- Store these values instead of the raw transform, so a placement survives a change in
  the piece's shape.
- Build the current `papers`, `pieces`, `scenes` and `piecesOnLayout` from the model.
- Add unit tests in `Seamly2DTest`, including that exported positions match today's.

### 2. Basic editing

- One editor scene per sheet, with selectable and movable piece items in place of the
  static ones.
- Single, multi and rubber-band selection, plus drag.
- Rotate by handle, by 90/180 degree keys and by typed angle. Mirror.
- Arrow-key nudge, with Shift for larger steps.
- Undo and redo on a separate stack, so layout edits don't mix with pattern edits or
  mark the pattern layout as stale.

### 3. Constraints and feedback

- Highlight overlaps and off-sheet pieces, using bounding boxes first and then the
  allowance outlines.
- Check how the autoplacer applies the piece gap, so the editor follows the same rule.
- Respect "forbid flipping".
- Optionally lock rotation to the grainline (0/180 degrees).
- Snap to sheet margins and neighboring pieces.
- Warn before exporting or printing with overlaps.

### 4. Workflow

- Drag pieces between sheets and an "unplaced" tray; add and remove sheets.
- Lock pieces.
- "Auto-arrange all" and "Arrange unlocked". The second is the hardest item, because the
  autoplacer only builds one outline outward and can't yet work around fixed pieces.
- Align and distribute, and show used length and fabric utilization.
- After a pattern or size change, keep placements by piece ID, put new pieces in the
  tray and recheck overlaps.

### 5. Saving, in a separate layout file

- **Location:** next to the pattern, with the same base name (`shirt.sm2d` gets
  `shirt.sm2dlayout`; the extension is a proposal). "Save As" on the pattern copies it.
- **Contents:** a format version, the paper settings (size, margins, gap), the sheets,
  and each piece's ID, sheet, center position, angle, mirror and lock state. No piece
  shapes, which always come from the pattern.
- **Saving:** written when the user saves. Unsaved layout edits count when the
  application asks about saving before closing. Layout edits don't change the pattern
  file.
- **Loading:** pieces are matched by ID. New pieces go to the tray, deleted ones are
  dropped, and overlaps are rechecked.
- **Problems:** if the file is missing, the autoplacer runs. If it is damaged or from a
  newer version, show a warning and don't overwrite it without confirmation.
- **Multisize patterns:** one shared placement to begin with. Separate layouts per size
  can be added to the same format later.

## Points to watch

- "Unite pages" and auto-crop currently change the sheets after placement. Apply them
  only at export and print, so the editor always shows the real sheets.
- Command-line and batch export keep using the autoplacer alone at first. Batch export
  by size therefore ignores manual edits, and should say so.
- The autoplacer can be slow, so it runs only on first entry or on request, not every
  time the pattern changes.
