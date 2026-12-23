#pragma once

#include <wx/colour.h>
#include <wx/font.h>

namespace Theme
{
inline wxColour Background() { return wxColour(236, 241, 247); }
inline wxColour Surface() { return wxColour(255, 255, 255); }
inline wxColour Subtle() { return wxColour(246, 248, 252); }
inline wxColour Text() { return wxColour(28, 44, 65); }
inline wxColour Muted() { return wxColour(85, 104, 127); }
inline wxColour Border() { return wxColour(216, 225, 236); }
inline wxColour Accent() { return wxColour(29, 103, 189); }
inline wxColour AccentSoft() { return wxColour(230, 240, 253); }
inline wxColour Header() { return wxColour(25, 45, 69); }
inline wxColour HeaderMuted() { return wxColour(192, 210, 231); }
inline wxFont BodyFont()
{
	return wxFontInfo(10).Family(wxFONTFAMILY_SWISS).FaceName("Segoe UI");
}
}
