# cubix interface notes

## Session restore

When cubix quits, it saves the session in `~/.cubix_session` and restores it at the next launch:
- **The ROOT file shown in the file list** is reopened.
- **The tool tabs** of the left panel (Files, WS Manager, Analysis Suite, Peak Fitter, Editor…) are reopened, and the one that was shown is selected again. Tabs that were closed stay closed. Their contents are not saved: the Peak Fitter starts with its default settings.
- **The canvas tabs** (*Canvas* and *MultiPad* tabs) are recreated with the same pad grid, and the tab that was shown is selected again.
- **The histograms of each pad** are read again from their files and drawn with the same draw option, overlays included. The x range (and the y range when it was set), and the log scales are kept.

What is not restored:
- **Histograms made in cubix** (projections, sums, background-subtracted spectra…) are skipped, because they have no file to be read from.
- **Fits, peak markers and other drawn objects** are not restored. The peak markers of the open analysis suite come back by themselves.
- **The special tabs** (GxG, RadGG, RadCube, angular correlations) are not restored.

If a file or histogram has been moved or deleted, cubix prints a warning and skips it. A file given on the command line (`cubix file.root`) is opened after the restore and replaces the file in the file list.

The last analysis suite is also reopened (see [AnalysisSuite.md §2](AnalysisSuite.md#2-opening-the-suite-tab)).

`.cubixrc` keys (true/false, default true):

| Key | Effect |
|---|---|
| `Restore_Session` | Restore the file, the tool tabs, the canvas tabs and the histograms |
| `Reopen_Last_Suite` | Reopen the last analysis suite (ignored when `Default_Suite` is set) |

## Tool sidebar width

The sidebar holding the tool tabs (Files, Analysis Suite, Peak Fitter…) is never narrower than its open tabs need: no button, label or entry of an open tab is cut off. This holds when the window is resized or maximized and when the splitter is dragged. The splitter can still make the sidebar wider, and it keeps that width. Opening a tab that needs more room widens the sidebar.

## File browser

The tree of the Files tab starts at the directory cubix was launched in, not at `/`. The `..` item above it moves the top of the tree one directory up: double click it. The directory you came from stays open and highlighted. At `/` there is no `..`.

## Histogram Actions menu

**Histogram Actions** in the menu bar holds the right-click menu of the histogram in the selected pad (the first histogram of the pad, as for the other tools). It is rebuilt every time it opens, so it always matches the histogram currently shown. Its title line gives the class and the name of the histogram.

It has the same entries as a right-click on the histogram. These are cubix's entries (*Show Background*, *Find Peaks*, *Find Peaks…*, *Fit Peaks*, *Scale*, *Rebin*, *Normalize*…) and ROOT's (*SetMaximum*, *Smooth*, *SaveAs*…). Entries with arguments open the same dialog.

When the pad is empty, the menu says so.

## Bin width in the y-axis title

When a 1D histogram is drawn, its y-axis title shows the bin width, for example `Counts/2 keV`. The title is recomputed after **Rebin** and after **Apply calibration**, since both change the bin width.

## Rebin

**Rebin** (right-click or Histogram Actions) keeps the view:
- **x range:** the zoomed range stays, widened to the nearest edges of the new bins, e.g. 1003–1097 keV rebinned by 2 shows 1002–1098 keV. An unzoomed histogram stays unzoomed.
- **y range:** a fixed y range (*SetMaximum*, *SetMinimum*, or a y zoom) is multiplied by the rebin factor, since the counts per bin grow by that factor.
- **Other objects:** the histogram is not redrawn, so overlays, fits and peak markers in the pad stay.
- **Leftover bins:** when the number of bins is not a multiple of the factor, ROOT drops the last bins.

- The unit comes from the x-axis title: `Energy (keV)` or `Energy [keV]` gives keV. Without a unit there, the title is just the number, e.g. `Counts/2`.
- Only an empty title or one starting with *Counts*, *Entries* or *Events* is changed; any other title (e.g. *Efficiency*) is kept.
- With variable bins, the title is `Counts/bin`.
- A restored session reads histograms again from their files, so a rebin is not kept, and the title shows the original width.
