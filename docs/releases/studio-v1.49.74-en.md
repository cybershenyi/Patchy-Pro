# Patchy Pro 1.49.74

> Cumulative changes since GitHub release 1.48.70. Builds for Apple silicon Mac and Windows x64.

## Layers, Smart Objects, and Actions

- Reopen Free Transform to recover a Smart Object’s last perspective corners. Mesh Warp on a perspective-transformed Smart Object remains unsupported on the same layer.
- The Layers panel lists Layer Styles above Smart Filters and indents individual filters. Drag filters to change processing order, or reorder repeated effects of the same kind. Different effect kinds retain PSD compositing order.
- Option-drag (Alt-drag on Windows) can append an individual effect to another layer or copy a filter between Smart Objects without replacing unrelated effects.
- Record and replay conversion to Smart Object, effect or filter additions and settings, visibility, and supported reordering. Actions can also enter a child PSB, crop or resize its canvas, and return to the parent with or without saving.

## Type and Workspace

- Character, Paragraph, and Properties share pixel and percentage controls for line height and tracking. New text starts at Auto and 0%. PSD/PSB saves use Photoshop-native metrics, so reopening can show converted units.
- OneStep’s large two-column view groups parents and children with gaps when needed. Drag thumbnails into tiled layouts to replace or swap panes. Right-click or middle-click to close one document. The tiled pane close icon is centered.
- The PSD/PSB status bar shows the current editing session. Click to see this device’s totals and past sessions. New timing data stays local rather than being embedded in the document.
- Adjustment and Edge Fusion sliders share the same theme style. Fixed a macOS crash when accepting a name suggestion for a dropped image.

## AI Image Tools

- The canvas launcher is labeled AI. Its prompt expands and contracts as you type and avoids unnecessary refreshes for long text.
- Dealer defaults no longer change with the UI theme. Replace or reset individual cards, import card themes, and recognize models by distinct small icons. Hunyuan has a new jade-ring card.
- Image Studio starts with a solid idle preview. Most bundled character artwork without confirmed permission was removed.

## Upstream Patchy 1.49

- Recent files mark open documents and PDFs and switch to the matching window. The Move tool waits for a layer pick before showing its transform box in a newly opened document, and nudges and alignment no longer leave handle trails.
- Improvements to Bevel and Emboss contours, missing-font suggestions, PSD channel identifiers, and Photoshop PDF open notices.

[Read the full upstream Patchy 1.49 notes](https://github.com/SethRobinson/Patchy/releases/tag/v1.49).
