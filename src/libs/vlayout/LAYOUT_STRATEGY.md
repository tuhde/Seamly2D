# How Seamly2D brings pieces into a layout

This describes what the code does today (`src/libs/vlayout`, `src/app/seamly2d/dialogs/layoutsettings_dialog.*`,
`mainwindow*.cpp`). It was read from the source, not measured; places where behaviour looks surprising are collected
under "Things to know" at the end.

Pieces are placed by a **greedy, one-piece-at-a-time "touch the outline" packer**. There is no global optimisation,
no nesting search over orders, and no piece quantity: every piece that is in the layout is placed exactly once.

## 1. The pipeline

```
pieces with "in layout" ticked
   -> VLayoutPiece::Create        (outline + seam allowance, one layout piece per pattern piece)
   -> VLayoutGenerator::Generate  (settings from the dialog; loops over sheets)
        -> VBank                  (decides the ORDER in which pieces are tried)
        -> VLayoutPaper           (one sheet; places pieces on it one by one)
             -> VPosition         (one thread per candidate: sheet edge x piece edge)
             -> VBestSquare       (keeps the best candidate)
             -> VContour          (the sheet's growing outline that the next piece must touch)
   -> optional: gather strips, unite pages, auto-crop
   -> sheets (QGraphicsItems) shown in the layout view / exported / printed
```

Which pieces go in: only pieces whose "in layout" flag is set (`VPiece::isInLayout`). Layout mode refuses to open when
the pattern has no pieces, or none are included.

## 2. Preparing the pieces (`VBank::Prepare`)

For every piece the bank:

1. Sets the **gap** on the piece and builds its *layout outline*: the seam-allowance outline (or, without a seam
   allowance or when it is built in, the cut outline) pushed outwards by the gap (`SetLayoutAllowancePoints`,
   `Equidistant`). All collision tests and the sheet outline use this outline, not the bare piece.
2. Measures it: **area** of the layout outline (used for ordering) and the **diagonal** of its bounding box (the
   biggest diagonal is remembered for strip optimisation).
3. Fails the whole layout (`PrepareLayoutError`) if the gap is 0 or less, there are no pieces, or a piece has no area.

Because every piece is padded by the gap on all sides, two pieces end up **2 x gap** apart; a piece next to the sheet
edge ends up one gap from it. The dialog shows this with a "x2" label next to *Gap width*.

## 3. Choosing the next piece (`VBank`, option "Rule for choosing the next workpiece")

The generator asks the bank for a piece, tries to place it, and either marks it arranged or puts it back as "not
arranged" (it is retried on the next sheet).

| Rule | What happens |
|---|---|
| **Descending area** (default) | Always the piece with the largest area still left. Classic "big first" packing. |
| **Two groups: big, small** | Pieces are split at the midpoint between the smallest and the largest area (`>=` goes to *big*). All *big* pieces are tried before any *small* one. |
| **Three groups: big, middle, small** | The area range is split in thirds; *big*, then *middle*, then *small*. |

Inside a group the next piece is the first entry of a hash table, i.e. **in no meaningful order** (not sorted, not the
order of the pattern). Only *Descending area* is a strict order. A piece that could not be placed on a sheet returns to
the unsorted pool and the groups are rebuilt when the current groups run out.

## 4. Filling one sheet (`VLayoutPaper::arrangePiece` / `addToSheet`)

A sheet keeps a **contour**: the polygon that is the outer boundary of everything placed so far (empty at the start).
A new piece is only allowed to touch this boundary, never to overlap it.

For a piece, the sheet creates one `VPosition` job per pair *(edge of the sheet contour) x (edge of the piece)* and runs
them in parallel on the global thread pool, polling every 250 ms. On an empty sheet there are 10 virtual edges along
the top of the sheet (width minus 5 px) and the piece's own cut edges are used; later the contour edges and the
piece's layout-outline edges.

Each job tries two kinds of candidate:

1. **Combine** (edge fit). Move the piece so its edge ends at the end of the sheet edge and rotate it so the two edges
   lie on each other. If that overlaps the contour or leaves the sheet, **mirror the piece across the sheet edge** and
   test again (not allowed for pieces marked *forbid flipping*). A valid result is a *Combine* candidate.
2. **Rotation** (only if rotation is on, or the sheet is still empty). The same anchor point, but the piece is
   additionally turned through 0, increment, 2 x increment ... below 360 degrees; every non-overlapping result is a
   *Rotation* candidate.

A candidate must lie fully inside the page (page = paper minus margins) and must not intersect the contour (bounding
boxes first, then the exact outline paths).

**Scoring (`VBestSquare`).** A candidate is scored by the bounding rectangle of the new sheet contour (everything
placed, including this piece). It replaces the best so far only if (a) its area is not larger, and (b) its type is not
lower (*Combine* counts higher than *Rotation*). The initial best is the sheet size plus 10, so only candidates that
fit can win. With **Save length of the sheet** the score ignores width and uses the occupied *length* only, so the
packer minimises how far down the roll the pieces reach.

The winner is applied (`saveResult`): the piece gets the transform and mirror flag, and the sheet contour is rebuilt
(`VContour::UniteWithContour`): for a rotation result the piece's whole layout outline is spliced in, for an edge-fit
result its remaining edges. **Shift/Offset length** subdivides those edges into pieces of about that length, which gives
later pieces more contour edges to attach to (finer, slower search). With shift 0 an edge is one segment.

If no candidate is valid the piece is "not arranged". The sheet is done when the bank has nothing left to try; a
finished sheet is stored and a new one is started. A sheet that ends up with **no piece** at all means the next piece
does not fit even on an empty sheet and generation stops with `EmptyPaperError` (this is the "piece does not fit"
case).

## 5. After placement (`Generate`)

* **Strip optimisation** (`gatherPages`) - see the option below.
* **Unite pages** (`unitePages`) - see the option below.
* Auto-crop is applied when the sheet items are built (`getPaperItem`), not during placement.
* Finally `GetPapersItems` / `getAllPieceItems` / `getAllPieces` hand sheets and pieces to the layout view, exporters
  and printing. Text can be turned into paths at this stage.

## 6. Every option in the Layout settings dialog

Units: paper size is in the *paper unit* (millimetres, centimetres, inches, pixels); gap, shift and margins are in the
*layout unit* (centimetres, millimetres, inches). Internally everything is pixels. OK writes all values to the
settings (not in command-line/MCP mode); *Restore defaults* resets them.

### Paper format

| Control | Effect |
|---|---|
| **Templates** | A0, A1, A2, A3, A4, Letter, Legal, Tabloid, ANSI C, ANSI D, ANSI E, roll widths 24, 30, 36, 42 and 44 in, or Custom. Choosing sets width and height; editing the size selects the matching template or Custom. **Rolls** have a fixed width and a height of 32768 px (the image limit, i.e. effectively endless) and turn **on** Auto crop, Save length, Unite pages and Strip optimisation; the sheet formats turn those four **off**. You can still change them afterwards. |
| **Portrait / Landscape** | Swaps width and height. |
| **Width, Height** | Custom size, minimum 1 px, maximum 32768 px converted to the unit, 2 decimals (5 for inches). |
| **Paper size unit** | mm, cm, inch or px. Converts the current values. |
| **Printer** | Lists installed printers (or "None"). Choosing one fills the margins with that printer's margins. |

### Margins

| Control | Effect |
|---|---|
| **Left, Right, Top, Bottom** | Unusable border of the sheet. The page that pieces may use is paper minus margins. Each margin can be at most 40% of the paper's width/height. |
| **Ignore margins** | The fields are disabled and the generator uses zero margins. Otherwise, if a printer is selected and a margin is smaller than the printer's minimum, OK asks "Margins go beyond printing. Apply settings anyway?": *No* raises the margins to the printer minimum, *Yes* keeps them but marks them as not matching the printer. |

### Text

| Control | Effect |
|---|---|
| **Export text as paths** | Labels and text are drawn as outlines instead of text objects (stable look in exports, no font needed). Default off. |

### Layout options

| Control | Effect |
|---|---|
| **Gap width** | Padding added around every piece (section 2); spacing between pieces is twice this. Must be above 0 (minimum 1 px). Default 2.5 mm. |
| **Shift/Offset length** | Subdivision length for edges added to the sheet contour (section 4). 0 = off (default). |
| **Layout unit** | cm, mm or inch for gap, shift and margins. |
| **Save length of the sheet** | Score by used length only (section 4). Default off. |

### Rotate workpiece

| Control | Effect |
|---|---|
| **Rotate workpiece** (group checkbox) | Allows the *Rotation* candidates. Off by default. Off does **not** mean pieces are never turned: edge fitting still rotates a piece to lie on an edge, the first piece on a sheet is always rotated, and a piece marked *forbid flipping* is rotated in 180 degree steps to make up for not being mirrored. |
| **Rotate by (degrees)** | Step of the extra rotations: 1, 2, 3, 4, 5, 6, 8, 9, 10, 12, 15, 18, 20, 24, 30, 36, 40, 45, 60, 72, 90 or 180 (the divisors of 360 up to 180). Default 180. Smaller steps try more angles and take proportionally longer. |

### Rule for choosing the next workpiece

Three radio buttons - *Three groups*, *Two groups*, *Descending area* (default); see section 3.

### After placement

| Control | Effect |
|---|---|
| **Auto crop unused length** | Each sheet is cut to the length the pieces actually use (only if shorter than the paper). Default off. |
| **Unite pages (if possible)** | Stacks all sheets below each other into one tall page, with 2 x gap between consecutive sheets (each sheet is cropped to its pieces first if Auto crop is on). A new united page starts when the stack would exceed 32768 px. Default off. |

### Divide into strips (group checkbox)

| Control | Effect |
|---|---|
| **Divide into strips** | For sheets that are much taller than the biggest piece: if the page height is at least twice *b*, the sheet is laid out in shorter strips of height / floor(height / *b*), where *b* = biggest piece diagonal x multiplier + gap. The strips are then stacked back into real pages (`gatherPages`). Each placement then works on a small contour, which is faster. Default off. |
| **Multiplier** | The factor in *b*, 1 to 10 (the generator clamps to this range). Default 1. |

## 7. Other entry points

* **Command line / export**: the same `LayoutSettingsDialog` is created without being shown, loaded with defaults, and
  `DialogAccepted()` pushes the values to the generator.
* **MCP tool `export_layout`** uses that same model but exposes only: paper template or `paper_width`/`paper_height`
  and `paper_unit`, `margin` (all four sides), `gap` (mm), `rotate` and `crop`. The grouping rule, rotation step, shift,
  save length, unite pages, strips and text-as-paths cannot be set through it and stay at their defaults.

## 8. Things to know

* **Order inside groups is arbitrary** in the two- and three-group rules (hash order). Results can differ between
  runs or builds; *Descending area* is the deterministic choice.
* **Greedy and edge-based**: a piece is only ever tried against edges of the existing outline and a bad early choice
  is never revisited, so pockets that the outline has already enclosed are probably not reused (inferred from the
  algorithm, not tested).
* **Margins are always subtracted from the page**, also when "use printer fields" is false; that flag only matters for
  printing afterwards.
* **Unit of the margins in the dialog**: changing the paper unit converts the margin boxes with the *paper* unit, but
  they are read back with the *layout* unit. If the two units differ the margins could be interpreted in the wrong
  unit. I have not tested this at runtime.
* **Cost** grows with (sheet contour edges) x (piece edges) per placed piece, and with a small rotation step or a
  small shift. Large layouts with rotation by 1-5 degrees and shift > 0 are the slow case; Strip optimisation and
  a larger step are the remedies.
* **No quantity / copies**: there is no per-piece quantity in this path; use several pieces if you need copies.
* **A piece that does not fit** an empty sheet ends the whole run with an error rather than being skipped.
