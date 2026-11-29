/* Classic 16-color constants plus a Windows 11-style modern UI scheme. */
#ifndef _GFX_COLORS_H
#define _GFX_COLORS_H

#define GFX_BLACK        0x000000
#define GFX_MAROON       0x800000
#define GFX_GREEN        0x008000
#define GFX_OLIVE        0x808000
#define GFX_NAVY         0x000080
#define GFX_PURPLE       0x800080
#define GFX_TEAL         0x008080
#define GFX_SILVER       0xC0C0C0
#define GFX_GRAY         0x808080
#define GFX_RED          0xFF0000
#define GFX_LIME         0x00FF00
#define GFX_YELLOW       0xFFFF00
#define GFX_BLUE         0x0000FF
#define GFX_FUCHSIA      0xFF00FF
#define GFX_AQUA         0x00FFFF
#define GFX_WHITE        0xFFFFFF

/* Modern dark UI scheme. Legacy 16-color constants above remain available. */
#define UI_DESKTOP       0x1F1F1F
#define UI_FACE          0x202020         /* window and control surface */
#define UI_HILIGHT       0x3A3A3A         /* subtle top edge / hover */
#define UI_LIGHT         0x3A3A3A
#define UI_SHADOW        0x0A0A0A
#define UI_DKSHADOW      0x0A0A0A
#define UI_TITLE         0x202020         /* transparent-looking title bar */
#define UI_TITLE2        0x202020
#define UI_TITLE_INACT   0x1F1F1F
#define UI_TITLE_INACT2  0x1F1F1F
#define UI_TITLE_TEXT    GFX_WHITE
#define UI_TEXT          GFX_WHITE
#define UI_SELECT        0x0067C0         /* Windows 11 accent */
#define UI_SELECT_TEXT   GFX_WHITE
#define UI_FIELD         0x2B2B2B         /* edit / list background */
#define UI_DISABLED      0x7A7A7A
#define UI_ACCENT        0x4CC2FF
#define UI_ACCENT_HOVER  0x60CDFF
#define UI_HOVER         0x333333
#define UI_OUTLINE       0x3A3A3A
#define UI_WINDOW        0x202020
#define UI_TASKBAR       0x1C1C1C

#endif
