#include "ActionButton.h"
#include "Theme.h"

#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/filename.h>
#include <wx/image.h>
#include <wx/log.h>
#include <wx/stdpaths.h>

namespace
{
const char* IconFileName(ActionIcon icon)
{
	switch (icon) {
	case ActionIcon::Add: return "image-plus.svg";
	case ActionIcon::Remove: return "image-minus.svg";
	case ActionIcon::Clear: return "trash-2.svg";
	case ActionIcon::Start: return "play.svg";
	case ActionIcon::Cancel: return "square.svg";
	case ActionIcon::Preview: return "eye.svg";
	case ActionIcon::Settings: return "sliders-horizontal.svg";
	}
	return nullptr;
}
}

ActionButton::ActionButton(wxWindow* parent, wxWindowID id, const wxString& label,
						   ActionIcon icon, const wxString& tooltip, bool primary)
	: wxControl(parent, id, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
	  primary_(primary)
{
	const char* iconFile = IconFileName(icon);
	if (iconFile) {
		wxFileName path = wxFileName::DirName(wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath());
		path.AppendDir("resources");
		path.AppendDir("icons");
		path.AppendDir("lucide");
		path.SetFullName(iconFile);
		iconPath_ = path.GetFullPath();
		if (path.FileExists()) iconBundle_ = wxBitmapBundle::FromSVGFile(iconPath_, wxSize(18, 18));
		if (!iconBundle_.IsOk()) wxLogError("Could not load toolbar SVG icon: %s", iconPath_);
	} else {
		wxLogError("Invalid toolbar icon for button: %s", label);
	}

	SetLabel(label);
	SetName(label);
	SetToolTip(tooltip);
	SetFont(Theme::BodyFont());
	SetBackgroundStyle(wxBG_STYLE_PAINT);
	const auto textSize = GetTextExtent(label);
	SetMinSize(wxSize(textSize.x + FromDIP(48), FromDIP(36)));
	Bind(wxEVT_DPI_CHANGED, [this](wxDPIChangedEvent& event) {
		SetMinSize(wxSize(GetTextExtent(GetLabel()).x + FromDIP(48), FromDIP(36)));
		InvalidateBestSize();
		GetParent()->Layout();
		Refresh();
		event.Skip();
	});

	Bind(wxEVT_PAINT, &ActionButton::Paint, this);
	Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent&) { hovered_ = true; Refresh(); });
	Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { hovered_ = false; Refresh(); });
	Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent&) {
		if (!IsEnabled()) return;
		SetFocus();
		mousePressed_ = true;
		CaptureMouse();
		Refresh();
	});
	Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
		const bool activate = mousePressed_ && GetClientRect().Contains(event.GetPosition());
		ResetPress();
		if (activate && IsEnabled()) Activate();
	});
	Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) {
		mousePressed_ = false;
		Refresh();
	});
	Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent& event) { Refresh(); event.Skip(); });
	Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& event) { ResetPress(); event.Skip(); });
	Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
		if (event.GetKeyCode() == WXK_SPACE) { spacePressed_ = true; Refresh(); }
		else if (event.GetKeyCode() == WXK_RETURN) { if (IsEnabled()) Activate(); }
		else event.Skip();
	});
	Bind(wxEVT_KEY_UP, [this](wxKeyEvent& event) {
		if (event.GetKeyCode() == WXK_SPACE) {
			const bool activate = spacePressed_;
			ResetPress();
			if (activate && IsEnabled()) Activate();
		} else event.Skip();
	});
}

bool ActionButton::Enable(bool enable)
{
	if (!enable) ResetPress();
	const bool changed = wxControl::Enable(enable);
	Refresh();
	return changed;
}

void ActionButton::ResetPress()
{
	mousePressed_ = false;
	spacePressed_ = false;
	if (HasCapture()) ReleaseMouse();
	Refresh();
}

void ActionButton::Activate()
{
	wxCommandEvent event(wxEVT_BUTTON, GetId());
	event.SetEventObject(this);
	ProcessWindowEvent(event);
}

const wxBitmap& ActionButton::IconBitmap(const wxColour& colour)
{
	const wxSize size = FromDIP(wxSize(18, 18));
	if (!iconBundle_.IsOk() || (iconBitmapSize_ == size && iconBitmapColour_ == colour)) return iconBitmap_;

	iconBitmapSize_ = size;
	iconBitmapColour_ = colour;
	iconBitmap_ = wxNullBitmap;
	const wxBitmap raster = iconBundle_.GetBitmap(size);
	if (raster.IsOk()) {
		wxImage image = raster.ConvertToImage();
		if (image.IsOk() && image.HasAlpha()) {
			auto* pixels = image.GetData();
			const size_t count = static_cast<size_t>(image.GetWidth()) * image.GetHeight();
			for (size_t i = 0; i < count; ++i) {
				pixels[i * 3] = colour.Red();
				pixels[i * 3 + 1] = colour.Green();
				pixels[i * 3 + 2] = colour.Blue();
			}
			iconBitmap_ = wxBitmap(image);
		}
	}
	if (!iconBitmap_.IsOk()) wxLogError("Could not rasterize toolbar SVG icon: %s", iconPath_);
	return iconBitmap_;
}

void ActionButton::Paint(wxPaintEvent&)
{
	wxAutoBufferedPaintDC buffer(this);
	wxGCDC dc(buffer);
	dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
	dc.Clear();
	wxColour fill = primary_ ? Theme::Accent() : Theme::Surface();
	wxColour ink = primary_ ? *wxWHITE : Theme::Text();
	if (!IsEnabled()) {
		fill = primary_ ? wxColour(225, 235, 248) : Theme::Subtle();
		ink = wxColour(112, 129, 150);
	} else if (mousePressed_ || spacePressed_) {
		fill = primary_ ? wxColour(20, 72, 143) : wxColour(215, 227, 242);
	} else if (hovered_) {
		fill = primary_ ? wxColour(24, 84, 162) : Theme::AccentSoft();
		ink = primary_ ? *wxWHITE : Theme::Accent();
	}
	const auto size = GetClientSize();
	const auto outline = HasFocus() || (hovered_ && IsEnabled()) ? Theme::Accent() : Theme::Border();
	dc.SetPen(wxPen(outline, FromDIP(1)));
	dc.SetBrush(wxBrush(fill));
	dc.DrawRoundedRectangle(1, 1, size.x - 2, size.y - 2, FromDIP(7));
	if (HasFocus()) {
		dc.SetPen(wxPen(ink, 1, wxPENSTYLE_DOT));
		dc.SetBrush(*wxTRANSPARENT_BRUSH);
		dc.DrawRoundedRectangle(FromDIP(3), FromDIP(3), size.x - FromDIP(6),
								size.y - FromDIP(6), FromDIP(4));
	}

	const wxBitmap& icon = IconBitmap(ink);
	if (icon.IsOk()) {
		dc.DrawBitmap(icon, FromDIP(20) - icon.GetWidth() / 2,
					  (size.y - icon.GetHeight()) / 2, true);
	}
	dc.SetFont(GetFont());
	dc.SetTextForeground(ink);
	const auto extent = dc.GetTextExtent(GetLabel());
	dc.DrawText(GetLabel(), FromDIP(36), (size.y - extent.y) / 2);
}
