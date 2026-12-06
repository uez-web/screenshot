# VeilShot interface colors

Use the exact values below for new or updated interface styles, including web prototypes and native controls. The palette comes from `design/veilshot-logo-transparent.png`, with one explicit addition for the canvas.

| Color | Hex | RGB |
| --- | --- | --- |
| Navy · primary | `#08172E` | `8, 23, 46` |
| Highlight white · background | `#FDFCFC` | `253, 252, 252` |
| Canvas background | `#F5F5F6` | `245, 245, 246` |
| Pink | `#EC4D99` | `236, 77, 153` |
| Teal | `#11B6B4` | `17, 182, 180` |
| Orange | `#F9791F` | `249, 121, 31` |
| Amber | `#FCA215` | `252, 162, 21` |
| Yellow | `#FCDB01` | `252, 219, 1` |

The logo colors use the most frequent pixel color from a sample inside each distinct logo region. Transparent pixels and antialiased edges are excluded. Preserve original colors in screenshots, imported images, and third-party content.

Use navy for interface text on light surfaces and highlight white for text on dark surfaces. Operation capsule groups use the canvas background. Selected controls use a navy fill with highlight-white text and icons. Unselected controls have transparent backgrounds.

## Floating panels and custom controls

- Measure localized text with the rendered font and give it room for glyph overhang, control gaps, and DPI scaling. Check the longest labels before shipping. Size panels from their contents and retain the specified inner and outer padding.
- Paint floating cards with antialiased corners. If a native child needs a window region for clipping, paint the visible silhouette in the parent and keep the child region inside it.
- Draw custom switches without the native dotted focus rectangle. Use the component's own focus indicator, and paint its surface, track, and thumb in a single buffered update. Avoid background erase and redundant redraws on press, focus, and state changes.
- Give custom dropdown fields a single buffered paint path. Keep closed-field painting separate from popup item drawing, and batch programmatic selection changes such as resetting defaults. Use the component's own keyboard focus indicator for shortcut controls.
- Draw buttons that float over the canvas in the workbench paint pass. Check default, hover, pressed, and selected states on both the blank canvas and an image. The only selected fill is the navy capsule, with no opaque backing rectangle.
- Dismiss transient panels on an outside click or Escape. Keep interaction inside the panel and its dropdowns intact, and consume an outside canvas press so it does not start an edit. A click on another panel's trigger should switch panels directly.
- Verify the complete interaction sequence before packaging, including opening, rapid toggling, moving focus by mouse and keyboard, clicking outside, and reopening. Cover layout and hit-testing regressions in the existing self-test when practical.
