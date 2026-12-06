# Patchy Pro

[中文](README.md) · [Downloads](https://github.com/ikun2027/Patchy-Pro/releases) · [Release notes](docs/releases/studio-v1.47.57-en.md)

**Patchy Pro is a free, open-source editor for layered PSD files on macOS and Windows.**

This fork documents 97 improvements to Patchy, including text recognition with editable type layers, cross-document layer dragging, parallel image generation, quick export and project accounting.

![Eight model cards in Poker Dealer](docs/releases/images/studio54-dealer-dark.png)

## Changes in 1.47.57 Beta

New point text uses your chosen paragraph alignment around the click position. Zoom either pane in Content-Aware Fill with the wheel. The result preview keeps its zoom and position across sampling edits.

Release screenshots support zoom and pan. Weekend dates follow the calendar palette, and model cards preserve their full artwork.

Right-aligned point text keeps its right edge when you type. Framed paragraphs align within their text box. Set to 300 PPI preserves your chosen units and original pixels. Daily and monthly income use the amounts entered for each order. Poker Dealer gives model labels and returned images their own space. OneStep hides document tabs on Home, and the ambience mixer has square corners.

## Install

On Apple silicon, open the DMG and drag Patchy Pro into Applications. On 64-bit Windows, extract the entire ZIP before running patchy.exe. The Mac build is locally signed.

The Properties panel brings together fills, strokes, corner radii and typography, drawing on Figma’s Inspect and Properties panels.

## Quick export

![Quick export animation showing the image moving from the canvas into a floating preview](docs/images/studio-overview/quick-export.gif)

## Use Poker Dealer

Make a canvas selection, open Poker Dealer and configure your image accounts. Add references and a prompt, flip the cards you want to use, then deal. Each selected model returns its results to separate layers. API charges are handled by your chosen provider.

The Doubao card offers Miss Doubao (short black hair and a red scarf) and the Seed character holding a plush. Choose one to eight seats at the top of Poker Dealer. Hold and drag a card to move its seat. Its context menu lets you switch artwork or use a different model. The model name opens the available versions for the current account.

See the [source license](LICENSE) and [third-party notices](NOTICE-THIRD-PARTY.md).
