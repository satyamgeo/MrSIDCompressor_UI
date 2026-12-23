#pragma once

#include <wx/bmpbndl.h>
#include <wx/control.h>

enum class ActionIcon { Add, Remove, Clear, Start, Cancel, Preview, Settings };

class ActionButton final : public wxControl
{
public:
	ActionButton(wxWindow* parent, wxWindowID id, const wxString& label,
				 ActionIcon icon, const wxString& tooltip, bool primary = false);
	bool Enable(bool enable = true) override;
	bool AcceptsFocus() const override { return IsEnabled(); }

private:
	void Paint(wxPaintEvent& event);
	void Activate();
	void ResetPress();
	const wxBitmap& IconBitmap(const wxColour& colour);

	wxBitmapBundle iconBundle_;
	wxBitmap iconBitmap_;
	wxSize iconBitmapSize_ = wxDefaultSize;
	wxColour iconBitmapColour_;
	wxString iconPath_;
	bool primary_;
	bool hovered_ = false;
	bool mousePressed_ = false;
	bool spacePressed_ = false;
};
