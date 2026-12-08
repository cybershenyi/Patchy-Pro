# Patchy Pro 1.49.71

> Integrates upstream Patchy 1.49 on top of Patchy Pro 1.48.70.

## Studio fixes and improvements

- Reopening Free Transform on a perspective-transformed Smart Object restores the previous corner positions.
- Option-drag (Alt-drag on Windows) copies a Smart Filter and its settings to another Smart Object without changing the source.
- Actions can record and play back Convert to Smart Object.
- Fixed a macOS crash when clicking Rename on the name suggestion for a dropped image.

## Upstream changes

- Recent files mark open documents and PDFs. Selecting one switches to the existing tab or viewer.
- The Move tool waits for a layer pick before showing its transform box in a newly opened document. Nudging and alignment no longer leave handle trails.
- Custom Bevel and Emboss contours preserve their shading. Missing-font suggestions better recognize related font releases.
- PSD channel identifiers and PDF open notices behave more like Photoshop.

[Read the upstream Patchy 1.49 release notes](https://github.com/SethRobinson/Patchy/releases/tag/v1.49).
