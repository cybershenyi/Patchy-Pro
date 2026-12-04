# Patchy Pro branding

The authored 512 px transparent master is `patchy-pro.png`. The application icon, welcome page and About panel display this PNG. The original folded SVG supplies the separate pieces for the opening animation before the finished icon appears.

Run `python -m pip install Pillow` and `python scripts/dev/generate-branding.py` after replacing the master. The generator creates the Windows ICO, multi-resolution macOS ICNS, Linux PNGs and an SVG wrapper, and web icons. The macOS bundle insets the complete artwork inside its transparent canvas.

`rtsoft-mark.png` (71 x 119 px) is the RTsoft mark that Help > About shows above
the rtsoft.com address. It is first-party artwork: the logo of Robinson
Technologies (RTsoft), the company of Patchy's author Seth A. Robinson, included
by its owner. Source: `media/interface/ipad/logo_rtsoft.png` (131 x 196 px) in
<https://github.com/SethRobinson/RTDink>, cropped to the mark at (30, 30) to
(101, 149), which leaves out the "RT soft" lettering and the glow around it.
Nothing else was changed, and no third-party content is involved. The same mark
appears at <https://www.rtsoft.com/graphics/logo.gif>. `src/ui/icons.qrc` embeds
it as `:/patchy/branding/rtsoft-mark.png`; `generate-branding.py` does not touch
it. It is a logo, not an interface icon: use it only to credit and link RTsoft.
