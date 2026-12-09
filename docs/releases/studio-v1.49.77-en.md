# Patchy Super 1.49.77

> Local trial build for Apple silicon Mac and 64-bit Windows. This release consolidates everything from 1.49.75–1.49.77. The brand is renamed from Patchy Pro to Patchy Super and the GitHub repository is now cybershenyi/Patchy-Super.

## Image creation and Poker Dealer

- Reopening Image Studio returns to the composer rather than leaving it on the API Console.
- Newly added OpenAI-compatible image providers are available when replacing a Dealer model.
- Poker Dealer includes distinct character avatars; the Card themes menu now offers "Use software icons for avatars" so you can return to product icons even after installing a pack.
- While the Dealer board is open, pasting a clipboard image adds it to the board's shared reference area instead of the canvas; the Paste button no longer stays grey when focus is in the editor.
- After closing a zoomed reference preview, the Dealer window is raised back in front of the main window instead of being hidden behind it.
- Clicking a reference thumbnail in the Dealer opens a zoom preview; Space or Esc closes it, and the × only removes that reference.
- Consecutive F10/F12 exports: within one PSD only the latest card remains; cards from different PSDs stack in the top-right corner and can be dragged out together.

## Supplemental asset download

- The supplemental-assets dialog uses an editable, taller address field prefilled with the official pack, so your own HTTPS link is easy to paste.
- Added a real download progress bar and turned the timeout into an idle timer for more reliable large downloads.
- The official pack URL, repository and release links all point to cybershenyi/Patchy-Super.

## Editor details

- Line-height and letter-spacing inputs support wheel adjustments with consistent numeric alignment.
- Once you confirm a supplemental download, the validated ZIP imports automatically; the confirmation points to Replace card face without changing any cards.

## Interface and branding

- Renamed the app, window titles, welcome page and release notes to Patchy Super, with a brand-new application icon.
- Hid the Bilibili link on the welcome page, refreshed the description for Patchy Super, and pointed the GitHub and release links at the Patchy-Super project.
