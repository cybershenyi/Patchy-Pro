# Patchy Pro

[中文](README.md) · [Downloads](https://github.com/ikun2027/Patchy-Pro/releases) · [Release notes](docs/releases/studio-v1.47.64-en.md)

**Patchy Pro is an open-source PSD editor for macOS and Windows. I maintain it independently as a fork of Seth A. Robinson’s Patchy.**

I've made **97 improvements** to the original. Some fix things that used to drive me up the wall. Others are there for the sheer pleasure of using them. A lot of the work is in the details, but a few features earned names of their own, like Poker Dealer, Big Bang, and OneStep. (Yep, a lot of the inspiration came from SmartisanOS.)

- 🃏 **Poker Dealer** — Bring your own API keys, make one selection, and write one prompt. Deal it to several AI models at once and compare their images side by side. Zoom in on a favorite, then use Deep Blend to work it back into the original, or open it as a new document.
- 💥 **Big Bang** — Pick text right off the canvas. Click a word to copy it, turn it into an editable text layer, or save a phrase you know you'll need again.
- 👣 **OneStep** — With several PSDs open, you can see each document in the sidebar. Drag a layer onto the thumbnail of the one you want, and it's there.
- 🎨 **Color, type, and properties** — I borrowed a few interactions I love from Figma. Sample several colors in a row, hover over a font to see it on the canvas, or stack fills and strokes on a single shape.
- ⚡ **Quick Export** — Hit F10 to file the layered PSD under today's date, then F12 to export. A thumbnail pops up in the corner. Click it for a closer look or drag it straight into a chat.

That's just a handful of them. After working on tens of thousands of PSDs, I remember every button I had to click again, every window I had to switch back to, and every time I thought, “Why am I still doing this part by hand?” 😭 I hope a few of these changes fix something that's been bugging you too, and a few more make you go, “Damn, that felt good.” 😁

Thanks to the open-source community. And to Luo Yonghao's underpants.

Four refreshed relay cards feature Doubao’s side-swept fringe and Grok’s crimson accents.

![Patchy Pro workspace showing UFO results in Poker Dealer and a photo critique in AI Assistant](docs/images/studio-overview/workspace-en.png)

## 🏠 Welcome screen

- **🗂️ Find projects and templates.** Pin folders you use often, browse their subfolders by thumbnail, or open a PSD or PSB from today's archive. Each section remembers where you were and how large you like your thumbnails.
- **🧾 Check time and income.** Pick a day on the calendar to see each project's amount, editing time, and effective hourly rate. The amount you enter counts toward your daily and monthly income. Double-click a cell to correct a record.
- **⚙️ Set up your workspace.** The optional first-run guide helps you choose where to archive PSDs and export finished images, adjust the UI scale, and find your keyboard shortcuts. You can skip it and start editing right away.
- **🔎 Explore features up close.** Browse update screenshots by feature, open one, then scroll to zoom and drag to pan. The Welcome screen also links to the Telegram user group.

You can also check how much space the scratch disk is using and how much is free.

## Install

On Apple silicon, open the DMG and drag Patchy Pro into Applications. On 64-bit Windows, extract the entire ZIP before running patchy.exe. The Mac build is locally signed.

The Properties panel brings together fills, strokes, corner radii and typography, drawing on Figma’s Inspect and Properties panels.

## Quick export

![Quick export animation showing the image moving from the canvas into a floating preview](docs/images/studio-overview/quick-export.gif)

## AI image tools and Poker Dealer

<table>
  <tr>
    <td width="50%" align="center"><a href="docs/releases/images/studio63-image-studio-dark.png"><img src="docs/releases/images/studio63-image-studio-dark.png" alt="AI image tools" width="100%"></a><br><strong>AI image tools</strong></td>
    <td width="50%" align="center"><a href="docs/releases/images/studio63-dealer-dark.png"><img src="docs/releases/images/studio63-dealer-dark.png" alt="Poker Dealer" width="100%"></a><br><strong>Poker Dealer</strong></td>
  </tr>
</table>

Make a canvas selection, open Poker Dealer and configure your image accounts. Add references and a prompt, flip the cards you want to use, then deal. Each selected model returns its results to separate layers. API charges are handled by your chosen provider.

The Doubao card offers Miss Doubao (short black hair and a red scarf) and the Seed character holding a plush. Choose one to eight seats at the top of Poker Dealer. Hold and drag a card to move its seat. Its context menu lets you switch artwork or use a different model. The model name opens the available versions for the current account.

## 💥 Big Bang and Ultimate Big Bang

- **Big Bang** recognizes text on the canvas. Click a word to copy it, drag across several words, or split a word into individual characters.
- **Ultimate Big Bang** lets you edit text where it appears in the image. Scan the canvas, double-click an underlined passage, then adjust its size or color in the Character panel.

## Other editor features

- **🏷️ Automatic file naming (macOS).** Drag an image with a random-looking filename into the editor as a new document. Patchy Pro reads the title and keywords on your Mac and suggests a name beside the document tab. Choose **Rename** to update both the tab and the file on disk, keeping its folder and extension. Choose **Ignore** or let the suggestion fade to keep the original name.

- **Batch document naming (macOS).** With several images open, right-click a document tab to generate names from the contents of each canvas. Edit the suggestions row by row and apply just the ones you select.
- **🗂️ Organize layers with AI.** Open the tool beside the layer locks to preview suggested names and groups of adjacent layers. Apply the changes together, or undo the whole operation in one step.
- 🔎 **Find fonts by pinyin, brand, or app.** In the Character panel, type a Chinese font name in pinyin, or search your installed fonts by association. Try “苹果” (Apple) to find PingFang and SF Pro, or “小米” (Xiaomi) to find MiSans. Only remember which app you saw a font in? Try its name and see what turns up. You can also pick a font again from the recent fonts list. I’ll leave the other keywords for you to discover 😁
- **Keep AI alternatives in one layer.** Switch between generated images in place. Save the project and you can keep comparing those versions the next time you open it.
- **Track PSD editing time across sessions.** Reopen a PSD to pick up its timer. Check your current session, the previous session, or the total time spent editing.
- **Canvas AI Assistant.** Open the assistant in the upper-right corner of the canvas and choose Photo Critique. With an image-capable model and your own API key, you can get a score from 1 to 10 and shooting suggestions for the whole photo or a selection.

- **Selection toolbar.** Make a selection to access AI fill, AI removal, and content-aware fill. Drag the toolbar where you need it or pin it in place.
- **Text toolbar.** Select a text layer with the Type tool to adjust its font, size, color, and alignment on the canvas. You can drag or pin this toolbar too.
- **Ambient sound and online music.** Open either from the bottom bar. Mix up to three ambient sounds and adjust each volume independently.

See the [source license](LICENSE) and [third-party notices](NOTICE-THIRD-PARTY.md).
