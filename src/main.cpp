#include "MainFrame.h"

#include <wx/wx.h>

class MrSIDCompressorApp final : public wxApp
{
public:
	bool OnInit() override
	{
		if (!wxApp::OnInit()) return false;
		SetAppName("MrSID Compressor");
		auto* frame = new MainFrame();
		SetTopWindow(frame);
		frame->Show();
		return true;
	}
};

wxIMPLEMENT_APP(MrSIDCompressorApp);
