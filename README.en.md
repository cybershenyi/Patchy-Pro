# Patchy Pro

[中文](README.md) · [Downloads](https://github.com/ikun2027/Patchy-Pro/releases) · [Release notes](docs/releases/studio-v1.47.57-en.md)

**An open-source PSD editor for macOS and Windows, built on Patchy.**

I've made **97 improvements** to the original. Some fix things that used to drive me up the wall. Others are there for the sheer pleasure of using them. A lot of the work is in the details, but a few features earned names of their own, like Poker Dealer, Big Bang, and OneStep. (Yep, a lot of the inspiration came from SmartisanOS.)

- 🃏 **Poker Dealer** — Bring your own API keys, make one selection, and write one prompt. Deal it to several AI models at once and compare their images side by side. Zoom in on a favorite, then use Deep Blend to work it back into the original, or open it as a new document.
- 💥 **Big Bang** — Pick text right off the canvas. Click a word to copy it, turn it into an editable text layer, or save a phrase you know you'll need again.
- 👣 **OneStep** — With several PSDs open, you can see each document in the sidebar. Drag a layer onto the thumbnail of the one you want, and it's there.
- 🎨 **Color, type, and properties** — I borrowed a few interactions I love from Figma. Sample several colors in a row, hover over a font to see it on the canvas, or stack fills and strokes on a single shape.
- ⚡ **Quick Export** — Hit F10 to file the layered PSD under today's date, then F12 to export. A thumbnail pops up in the corner. Click it for a closer look or drag it straight into a chat. That's a pretty satisfying little combo.

That's just a handful of them. After working on tens of thousands of PSDs, I remember every button I had to click again, every window I had to switch back to, and every time I thought, “Why am I still doing this part by hand?” 😭 I hope a few of these changes fix something that's been bugging you too, and a few more make you go, “Damn, that felt good.” 😁

Thanks to the open-source community. And to Luo Yonghao's underpants.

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
