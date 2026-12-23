#include "MainFrame.h"
#include "ActionButton.h"
#include "Theme.h"

#include <wx/bmpbndl.h>
#include <wx/datetime.h>
#include <wx/dataview.h>
#include <wx/display.h>
#include <wx/dcbuffer.h>
#include <wx/dnd.h>
#include <wx/imagjpeg.h>
#include <wx/imagpng.h>
#include <wx/filedlg.h>
#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/gauge.h>
#include <wx/listctrl.h>
#include <wx/log.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/statbmp.h>
#include <wx/statline.h>
#include <wx/stattext.h>
#include <wx/stdpaths.h>
#include <wx/statusbr.h>
#include <wx/textctrl.h>
#include <wx/thread.h>
#include <wx/wrapsizer.h>
#include <wx/wupdlock.h>

#include <limits>
#include <functional>
#include <utility>

namespace
{
class ImageDropTarget final : public wxFileDropTarget
{
public:
	explicit ImageDropTarget(std::function<void(const wxArrayString&)> onDrop)
		: onDrop_(std::move(onDrop)) { SetDefaultAction(wxDragCopy); }

	wxDragResult OnEnter(wxCoord, wxCoord, wxDragResult result) override
	{
		return result == wxDragNone ? wxDragNone : wxDragCopy;
	}

	wxDragResult OnDragOver(wxCoord, wxCoord, wxDragResult result) override
	{
		return result == wxDragNone ? wxDragNone : wxDragCopy;
	}

	wxDragResult OnData(wxCoord x, wxCoord y, wxDragResult result) override
	{
		return result == wxDragNone ? wxDragNone : wxFileDropTarget::OnData(x, y, wxDragCopy);
	}

	bool OnDropFiles(wxCoord, wxCoord, const wxArrayString& paths) override
	{
		if (paths.empty()) return false;
		onDrop_(paths);
		return true;
	}

private:
	std::function<void(const wxArrayString&)> onDrop_;
};

void AddImageDropTargets(wxWindow* window, const std::function<void(const wxArrayString&)>& onDrop)
{
	window->SetDropTarget(new ImageDropTarget(onDrop));
	for (auto* child : window->GetChildren()) AddImageDropTargets(child, onDrop);
}

enum Command
{
	AddImages = wxID_HIGHEST + 1, RemoveImages, ClearQueue, StartCompression,
	CancelCompression, Preview, Settings, ShowLog, SelectAllImages, DeselectAllImages
};

wxStaticText* Label(wxWindow* parent, const wxString& text, bool heading = false)
{
	auto* label = new wxStaticText(parent, wxID_ANY, text);
	label->SetForegroundColour(heading ? Theme::Text() : Theme::Muted());
	if (heading) label->SetFont(Theme::BodyFont().Bold());
	return label;
}

wxBitmapBundle LoadPanelIcon(const wxString& name)
{
	wxFileName path = wxFileName::DirName(wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath());
	path.AppendDir("resources");
	path.AppendDir("icons");
	path.AppendDir("lucide");
	path.SetFullName(name);
	wxBitmapBundle bundle;
	if (path.FileExists()) bundle = wxBitmapBundle::FromSVGFile(path.GetFullPath(), wxSize(16, 16));
	if (!bundle.IsOk()) wxLogError("Could not load panel SVG icon: %s", path.GetFullPath());
	return bundle;
}

wxBoxSizer* IconHeading(wxWindow* parent, const wxBitmapBundle& icon, wxStaticText* label)
{
	auto* row = new wxBoxSizer(wxHORIZONTAL);
	if (icon.IsOk()) {
		row->Add(new wxStaticBitmap(parent, wxID_ANY, icon), 0,
			wxALIGN_CENTER_VERTICAL | wxRIGHT, parent->FromDIP(6));
	}
	row->Add(label, 0, wxALIGN_CENTER_VERTICAL);
	return row;
}

wxStaticText* Paragraph(wxWindow* parent, const wxString& text)
{
	auto* label = Label(parent, text);
	label->Bind(wxEVT_SIZE, [label, text](wxSizeEvent& event) {
		if (event.GetSize().x > 0) {
			label->SetLabel(text);
			label->Wrap(event.GetSize().x);
		}
		event.Skip();
	});
	label->Wrap(parent->FromDIP(250));
	return label;
}

wxStaticText* Badge(wxWindow* parent, const wxString& text)
{
	auto* badge = Label(parent, text, true);
	badge->SetForegroundColour(Theme::Accent());
	badge->SetBackgroundColour(Theme::AccentSoft());
	return badge;
}

struct JobStatusStyle
{
	wxString text;
	wxColour foreground;
	wxColour background;
};

std::optional<JobStatusStyle> GetJobStatusStyle(MainFrame::JobStatus status)
{
	switch (status) {
	case MainFrame::JobStatus::Pending:
		return JobStatusStyle{"Pending", Theme::Muted(), Theme::Subtle()};
	case MainFrame::JobStatus::Processing:
		return JobStatusStyle{"Processing", Theme::Accent(), Theme::AccentSoft()};
	case MainFrame::JobStatus::Completed:
		return JobStatusStyle{"Completed", wxColour(22, 101, 52), wxColour(220, 252, 231)};
	case MainFrame::JobStatus::Failed:
		return JobStatusStyle{"Failed", wxColour(153, 27, 27), wxColour(254, 226, 226)};
	case MainFrame::JobStatus::Cancelled:
		return JobStatusStyle{"Cancelled", wxColour(146, 64, 14), wxColour(254, 243, 199)};
	}
	return std::nullopt;
}

wxPanel* Section(wxWindow* parent, const wxString& title, const wxBitmapBundle& icon)
{
	auto* card = new wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE);
	card->SetBackgroundColour(Theme::Surface());
	auto* sizer = new wxBoxSizer(wxVERTICAL);
	auto* heading = Label(card, title, true);
	heading->SetForegroundColour(Theme::Accent());
	sizer->Add(IconHeading(card, icon, heading), 0, wxALL, card->FromDIP(12));
	card->SetSizer(sizer);
	return card;
}

wxStaticText* Detail(wxPanel* card, const wxString& name, const wxString& value, bool flexible = false)
{
	auto* row = new wxBoxSizer(wxHORIZONTAL);
	row->Add(Label(card, name), 1, wxRIGHT, card->FromDIP(8));
	auto* text = flexible ? new wxStaticText(card, wxID_ANY, value, wxDefaultPosition,
		wxDefaultSize, wxST_ELLIPSIZE_MIDDLE | wxST_NO_AUTORESIZE) : Label(card, value, true);
	if (flexible) {
		text->SetFont(Theme::BodyFont().Bold());
		text->SetForegroundColour(Theme::Text());
		text->SetMinSize(wxSize(0, -1));
	}
	row->Add(text, flexible ? 2 : 0);
	card->GetSizer()->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, card->FromDIP(12));
	return text;
}

wxString FormatPropertyFileSize(std::uintmax_t bytes)
{
	wxString grouped = wxString::Format("%llu", static_cast<unsigned long long>(bytes));
	for (size_t pos = grouped.length(); pos > 3; ) {
		pos -= 3;
		grouped.insert(pos, ",");
	}
	constexpr std::uintmax_t bytesPerMB = 1048576;
	auto whole = bytes / bytesPerMB;
	auto hundredths = ((bytes % bytesPerMB) * 100 + bytesPerMB / 2) / bytesPerMB;
	if (hundredths == 100) {
		++whole;
		hundredths = 0;
	}
	return grouped + wxString::Format(" bytes (%llu.%02llu MB)",
		static_cast<unsigned long long>(whole), static_cast<unsigned long long>(hundredths));
}

bool HasVisibleSquareContent(const wxBitmap& bitmap, const wxSize& expectedSize)
{
	if (!bitmap.IsOk() || bitmap.GetSize() != expectedSize) return false;

	const wxImage image = bitmap.ConvertToImage();
	if (!image.IsOk()) return false;

	const auto* pixels = image.GetData();
	const auto* alpha = image.GetAlpha();
	int left = image.GetWidth();
	int top = image.GetHeight();
	int right = -1;
	int bottom = -1;
	for (int y = 0; y < image.GetHeight(); ++y) {
		for (int x = 0; x < image.GetWidth(); ++x) {
			const auto pixel = static_cast<size_t>(y * image.GetWidth() + x);
			const bool visible = alpha ? alpha[pixel] != 0 :
				(pixels[pixel * 3] < 245 || pixels[pixel * 3 + 1] < 245 || pixels[pixel * 3 + 2] < 245);
			if (visible) {
				left = wxMin(left, x);
				top = wxMin(top, y);
				right = wxMax(right, x);
				bottom = wxMax(bottom, y);
			}
		}
	}
	if (right < left || bottom < top) return false;

	const double aspect = static_cast<double>(right - left + 1) / (bottom - top + 1);
	return aspect >= 0.8 && aspect <= 1.2;
}
}

MainFrame::MainFrame()
	: wxFrame(nullptr, wxID_ANY, "MrSID Compressor - Image Compression Workspace")
{
	SetFont(Theme::BodyFont());
	SetBackgroundColour(Theme::Background());
	const auto workArea = wxDisplay(this).GetClientArea();
	const auto preferred = FromDIP(wxSize(1240, 820));
	const auto minimum = FromDIP(wxSize(900, 640));
	SetMinSize(wxSize(wxMin(minimum.x, workArea.width), wxMin(minimum.y, workArea.height)));
	SetSize(wxSize(wxMin(preferred.x, workArea.width), wxMin(preferred.y, workArea.height)));
	CreateMenus();
	const auto imagesIcon = LoadPanelIcon("images.svg");
	const auto imageIcon = LoadPanelIcon("image.svg");
	const auto fileImageIcon = LoadPanelIcon("file-image.svg");
	const auto activityIcon = LoadPanelIcon("activity.svg");
	const auto terminalIcon = LoadPanelIcon("terminal.svg");
	const auto slidersIcon = LoadPanelIcon("sliders-horizontal.svg");
	const auto eyeIcon = LoadPanelIcon("eye.svg");
	CreateStatusBar(2);
	const int widths[] = {-1, FromDIP(260)};
	SetStatusWidths(2, widths);
	SetStatusText("Ready | UI prototype - backend not connected", 0);
	SetStatusText("JPG / PNG  >  MrSID (.sid)", 1);

	auto* root = new wxPanel(this);
	root->SetBackgroundColour(Theme::Background());
	auto* rootSizer = new wxBoxSizer(wxVERTICAL);

	GetStatusBar()->SetFont(Theme::BodyFont().Smaller());
	GetStatusBar()->SetBackgroundColour(Theme::Subtle());
	auto* banner = new wxPanel(root);
	banner->SetBackgroundColour(Theme::Header());
	auto* bannerSizer = new wxBoxSizer(wxHORIZONTAL);
	auto* identity = new wxBoxSizer(wxVERTICAL);
	auto* title = Label(banner, "MrSID Compressor", true);
	title->SetFont(Theme::BodyFont().Larger().Larger().Bold());
	title->SetForegroundColour(*wxWHITE);
	auto* subtitle = Label(banner, "IMAGE COMPRESSION WORKSPACE");
	subtitle->SetFont(Theme::BodyFont().Smaller());
	subtitle->SetForegroundColour(Theme::HeaderMuted());
	identity->Add(title, 0, wxBOTTOM, FromDIP(4));
	identity->Add(subtitle);
	bannerSizer->Add(identity, 1, wxALL | wxALIGN_CENTER_VERTICAL, FromDIP(18));
	auto* format = Label(banner, "JPG / PNG  >  MrSID", true);
	format->SetForegroundColour(Theme::HeaderMuted());
	bannerSizer->Add(format, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(24));
	banner->SetSizer(bannerSizer);
	rootSizer->Add(banner, 0, wxEXPAND);
	auto* accent = new wxPanel(root);
	accent->SetBackgroundColour(Theme::Accent());
	rootSizer->Add(accent, 0, wxEXPAND);
	accent->SetMinSize(wxSize(-1, FromDIP(3)));

	auto* toolbar = new wxPanel(root);
	toolbar->SetBackgroundColour(Theme::Surface());
	auto* tools = new wxWrapSizer(wxHORIZONTAL);
	const auto addTool = [&](int id, const wxString& caption, ActionIcon icon,
							 const wxString& tip, bool enabled, bool primary = false) {
		auto* button = new ActionButton(toolbar, id, caption, icon, tip, primary);
		button->Enable(enabled);
		tools->Add(button, 0, wxALL, FromDIP(4));
	};
	addTool(AddImages, "Add Images", ActionIcon::Add, "Add JPG, JPEG, or PNG images to the queue", true, true);
	addTool(RemoveImages, "Remove", ActionIcon::Remove, "Remove selected images from the queue; source files are not deleted", false);
	addTool(ClearQueue, "Clear Queue", ActionIcon::Clear, "Clear all queued images; source files are not deleted", false);
	addTool(StartCompression, "Start Compression", ActionIcon::Start, "Unavailable: compression backend is not connected", false, true);
	addTool(CancelCompression, "Cancel", ActionIcon::Cancel, "No compression job is running", false);
	addTool(Preview, "Preview", ActionIcon::Preview, "Open the Preview tab", true);
	addTool(Settings, "Settings", ActionIcon::Settings, "Application settings placeholder", true);
	auto* toolbarSizer = new wxBoxSizer(wxVERTICAL);
	toolbarSizer->Add(tools, 1, wxEXPAND | wxALL, FromDIP(6));
	toolbar->SetSizer(toolbarSizer);
	rootSizer->Add(toolbar, 0, wxEXPAND | wxBOTTOM, FromDIP(12));

	auto* outer = new wxSplitterWindow(root, wxID_ANY, wxDefaultPosition,
									  wxDefaultSize, wxSP_LIVE_UPDATE | wxSP_3DSASH);
	outer->SetBackgroundColour(Theme::Border());
	outer->SetMinimumPaneSize(FromDIP(130));
	outer->SetSashGravity(1.0);
	auto* workspace = new wxSplitterWindow(outer, wxID_ANY, wxDefaultPosition,
										  wxDefaultSize, wxSP_LIVE_UPDATE | wxSP_3DSASH);
	workspace->SetBackgroundColour(Theme::Border());
	workspace->SetMinimumPaneSize(FromDIP(280));
	workspace->SetSashGravity(0.45);

	auto* queue = new wxPanel(workspace);
	queuePanel_ = queue;
	queue->SetBackgroundColour(Theme::Surface());
	auto* queueSizer = new wxBoxSizer(wxVERTICAL);
	auto* queueHeader = new wxBoxSizer(wxHORIZONTAL);
	queueHeader->Add(IconHeading(queue, imagesIcon, Label(queue, "Image / Job Queue", true)), 1, wxALIGN_CENTER_VERTICAL);
	queueCount_ = Badge(queue, "  0 IMAGES  ");
	queueHeader->Add(queueCount_, 0, wxALIGN_CENTER_VERTICAL);
	queueSizer->Add(queueHeader, 0, wxEXPAND | wxALL, FromDIP(16));
	queueSizer->Add(new wxStaticLine(queue), 0, wxEXPAND);
	auto* list = new wxListCtrl(queue, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(-1, 38)),
								wxLC_REPORT | wxBORDER_NONE);
	queueList_ = list;
	list->SetName("Image queue");
	list->SetBackgroundColour(Theme::Surface());
	list->SetForegroundColour(Theme::Text());
	list->AppendColumn("Filename", wxLIST_FORMAT_LEFT, FromDIP(150));
	list->AppendColumn("Format", wxLIST_FORMAT_LEFT, FromDIP(60));
	list->AppendColumn("Dimensions", wxLIST_FORMAT_LEFT, FromDIP(100));
	list->AppendColumn("File size", wxLIST_FORMAT_RIGHT, FromDIP(80));
	list->Bind(wxEVT_SIZE, [list](wxSizeEvent& event) {
		const int width = event.GetSize().x;
		if (width > 0) {
			const int otherColumns = list->GetColumnWidth(1) + list->GetColumnWidth(2) +
				list->GetColumnWidth(3) + list->FromDIP(8);
			list->SetColumnWidth(0, wxMax(list->FromDIP(110), width - otherColumns));
		}
		event.Skip();
	});
	const auto onSelectionChanged = [this](wxListEvent& event) {
		UpdateQueueActions();
		UpdateSelectedImageProperties();
		event.Skip();
	};
	list->Bind(wxEVT_LIST_ITEM_SELECTED, onSelectionChanged);
	list->Bind(wxEVT_LIST_ITEM_DESELECTED, onSelectionChanged);
	list->Bind(wxEVT_LIST_ITEM_FOCUSED, onSelectionChanged);
	list->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
		int command = wxID_NONE;
		const int key = event.GetKeyCode();
		if (event.ControlDown() && !event.AltDown() && !event.ShiftDown() && !event.MetaDown()) {
			if (key == 'A' || key == 1) command = SelectAllImages;
			else if (key == 'D' || key == 4) command = DeselectAllImages;
		} else if (!event.HasAnyModifiers() && key == WXK_DELETE) {
			command = RemoveImages;
		}
		if (command == wxID_NONE) {
			event.Skip();
			return;
		}
		wxCommandEvent action(wxEVT_MENU, command);
		OnCommand(action);
	});
	queueSizer->Add(list, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(8));
	auto* empty = new wxPanel(queue);
	queueEmpty_ = empty;
	empty->SetBackgroundColour(Theme::Subtle());
	auto* emptySizer = new wxBoxSizer(wxVERTICAL);
	emptySizer->AddStretchSpacer();
	emptySizer->Add(Badge(empty, "  JPG  /  PNG  "), 0, wxALIGN_CENTER | wxBOTTOM, FromDIP(12));
	auto* emptyTitle = Label(empty, "No images in queue", true);
	emptyTitle->SetFont(Theme::BodyFont().Larger().Bold());
	emptySizer->Add(emptyTitle, 0, wxALIGN_CENTER | wxBOTTOM, FromDIP(8));
	auto* emptyText = Paragraph(empty, "Images will appear here with their format, dimensions and file size.");
	emptySizer->Add(emptyText, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(24));
	emptySizer->AddStretchSpacer();
	empty->SetSizer(emptySizer);
	queueSizer->Add(empty, 1, wxEXPAND | wxALL, FromDIP(12));
	queueSizer->Add(Paragraph(queue, "Select Add Images or drop JPG or PNG files here."),
					0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(16));
	queue->SetSizer(queueSizer);
	AddImageDropTargets(queue, [this](const wxArrayString& paths) {
		CallAfter([this, paths] { ImportImages(paths); });
	});

	notebook_ = new wxNotebook(workspace, wxID_ANY, wxDefaultPosition, wxDefaultSize,
		wxNB_TOP | wxNB_FIXEDWIDTH);
	notebook_->SetFont(Theme::BodyFont().Bold());
	wxWithImages::Images tabImages;
	const auto addTabIcon = [&tabImages](const wxBitmapBundle& icon) {
		if (!icon.IsOk()) return wxNOT_FOUND;
		const int index = static_cast<int>(tabImages.size());
		tabImages.push_back(icon);
		return index;
	};
	const int propertiesIcon = addTabIcon(slidersIcon);
	const int progressIcon = addTabIcon(activityIcon);
	const int previewIcon = addTabIcon(eyeIcon);
	if (!tabImages.empty()) notebook_->SetImages(tabImages);
	auto* properties = new wxScrolledWindow(notebook_, wxID_ANY);
	properties->SetBackgroundColour(Theme::Subtle());
	properties->SetScrollRate(0, FromDIP(12));
	auto* propertiesSizer = new wxBoxSizer(wxVERTICAL);
	propertiesSizer->Add(Label(properties, "PROPERTIES", true), 0, wxALL, FromDIP(16));
	auto* imageCard = Section(properties, "01   Selected image", imageIcon);
	selectedFilename_ = Detail(imageCard, "Filename", "No image selected", true);
	selectedPath_ = Detail(imageCard, "Full file path", "Not available", true);
	selectedFormat_ = Detail(imageCard, "Format", "Not available", true);
	selectedDimensions_ = Detail(imageCard, "Dimensions", "Not available", true);
	selectedFileSize_ = Detail(imageCard, "File size", "Not available", true);
	propertiesSizer->Add(imageCard, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	auto* outputCard = Section(properties, "02   Output", fileImageIcon);
	Detail(outputCard, "File format", "MrSID (.sid)");
	Detail(outputCard, "Destination", "Not configured");
	propertiesSizer->Add(outputCard, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	auto* compressionCard = Section(properties, "03   Compression", slidersIcon);
	Detail(compressionCard, "Status", "Backend not connected");
	compressionCard->GetSizer()->Add(Paragraph(compressionCard,
		"Compression settings will become available when the backend interface is defined."),
		0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	propertiesSizer->Add(compressionCard, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	properties->SetSizer(propertiesSizer);
	auto* progress = progressPanel_ = new wxScrolledWindow(notebook_, wxID_ANY);
	progress->SetBackgroundColour(Theme::Subtle());
	progress->SetScrollRate(0, FromDIP(12));
	auto* progressSizer = new wxBoxSizer(wxVERTICAL);
	progressSizer->Add(Label(progress, "PROGRESS", true), 0, wxALL, FromDIP(16));
	auto* overallCard = Section(progress, "01   Overall progress", activityIcon);
	overallCard->SetMinSize(wxSize(0, -1));
	auto* progressSummary = new wxBoxSizer(wxHORIZONTAL);
	overallStatus_ = Badge(overallCard, "  IDLE  ");
	progressSummary->Add(overallStatus_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
	auto* percentage = overallPercentage_ = Label(overallCard, "--%", true);
	percentage->SetFont(Theme::BodyFont().Larger().Larger().Bold());
	percentage->SetToolTip("Overall percentage is unavailable until a compression job starts.");
	progressSummary->Add(percentage, 0, wxALIGN_CENTER_VERTICAL);
	overallCard->GetSizer()->Add(progressSummary, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	auto* gauge = overallGauge_ = new wxGauge(overallCard, wxID_ANY, 100);
	gauge->SetName("Overall compression progress - idle");
	gauge->SetValue(0);
	gauge->Enable(false);
	gauge->SetToolTip("No compression job is running.");
	overallCard->GetSizer()->Add(gauge, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	currentJobFile_ = Detail(overallCard, "Current file", "None", true);
	currentJobStatus_ = Detail(overallCard, "Job status", "Idle - no active job", true);
	jobElapsedTime_ = Detail(overallCard, "Elapsed time", "Not started", true);
	progressIdleNotice_ = Paragraph(overallCard,
		"No compression job is running. The compression backend is not connected.");
	progressIdleNotice_->SetMinSize(wxSize(0, -1));
	overallCard->GetSizer()->Add(progressIdleNotice_,
		0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	progressSizer->Add(overallCard, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));

	auto* summaryCard = Section(progress, "Job Summary", imagesIcon);
	summaryCard->SetMinSize(wxSize(0, -1));
	auto* summaryCounters = new wxWrapSizer(wxHORIZONTAL, wxREMOVE_LEADING_SPACES);
	size_t counterIndex = 0;
	for (const auto* caption : {"Total Images", "Pending", "Processing", "Completed", "Failed"}) {
		auto* counter = new wxPanel(summaryCard);
		counter->SetBackgroundColour(Theme::Subtle());
		counter->SetMinSize(FromDIP(wxSize(108, -1)));
		auto* counterSizer = new wxBoxSizer(wxVERTICAL);
		counterSizer->Add(Label(counter, caption), 0, wxALL, FromDIP(8));
		auto* value = jobCounters_[counterIndex++] = Label(counter, "0", true);
		value->SetFont(Theme::BodyFont().Larger().Bold());
		value->SetName(wxString(caption) + " job count");
		counterSizer->Add(value, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
		counter->SetSizer(counterSizer);
		summaryCounters->Add(counter, 0, wxALL, FromDIP(4));
	}
	summaryCard->GetSizer()->Add(summaryCounters, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
	progressSizer->Add(summaryCard, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));

	auto* jobsCard = Section(progress, "02   Per-image progress", imagesIcon);
	jobsCard->SetMinSize(wxSize(0, -1));
	auto* jobList = jobList_ = new wxDataViewListCtrl(jobsCard, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(-1, 144)),
		wxDV_ROW_LINES | wxDV_VERT_RULES | wxBORDER_NONE);
	jobList->SetName("Per-image compression progress - no jobs");
	jobList->SetFont(Theme::BodyFont());
	jobList->SetBackgroundColour(Theme::Surface());
	jobList->SetForegroundColour(Theme::Text());
	jobList->SetMinSize(FromDIP(wxSize(0, 144)));
	jobList->SetRowHeight(FromDIP(32));
	jobList->AppendTextColumn("Image Name", wxDATAVIEW_CELL_INERT, FromDIP(180));
	jobList->AppendIconTextColumn("Status", wxDATAVIEW_CELL_INERT, FromDIP(120));
	jobList->AppendProgressColumn("Progress", wxDATAVIEW_CELL_INERT, FromDIP(140));
	jobList->Bind(wxEVT_SIZE, [jobList](wxSizeEvent& event) {
		const int otherColumns = jobList->GetColumn(1)->GetWidth() + jobList->GetColumn(2)->GetWidth();
		const int imageNameWidth = wxMax(jobList->FromDIP(110), jobList->GetClientSize().x - otherColumns);
		if (jobList->GetColumn(0)->GetWidth() != imageNameWidth) {
			jobList->GetColumn(0)->SetWidth(imageNameWidth);
		}
		event.Skip();
	});
	jobsCard->GetSizer()->Add(jobList, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	jobsCard->GetSizer()->Add(Label(jobsCard, "STATUS KEY"), 0,
		wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	auto* statusKey = new wxWrapSizer(wxHORIZONTAL, wxREMOVE_LEADING_SPACES);
	const auto addStatus = [&](const wxString& text, const wxColour& foreground, const wxColour& background) {
		auto* indicator = Badge(jobsCard, "  " + text + "  ");
		indicator->SetFont(Theme::BodyFont().Smaller().Bold());
		indicator->SetForegroundColour(foreground);
		indicator->SetBackgroundColour(background);
		statusKey->Add(indicator, 0, wxRIGHT | wxBOTTOM, FromDIP(6));
	};
	for (auto status : {JobStatus::Pending, JobStatus::Processing, JobStatus::Completed,
		JobStatus::Failed, JobStatus::Cancelled}) {
		const auto style = GetJobStatusStyle(status).value();
		addStatus(style.text, style.foreground, style.background);
	}
	jobsCard->GetSizer()->Add(statusKey, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(12));
	jobsEmptyNotice_ = Paragraph(jobsCard,
		"No compression jobs yet. Image status and progress bars will appear here when real job data is available.");
	jobsEmptyNotice_->SetMinSize(wxSize(0, -1));
	jobsCard->GetSizer()->Add(jobsEmptyNotice_,
		0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	progressSizer->Add(jobsCard, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	progress->SetSizer(progressSizer);
	progress->Bind(wxEVT_SIZE, [progress](wxSizeEvent& event) {
		event.Skip();
		progress->CallAfter([progress] {
			// Recalculate wrapped heights after children receive their new widths.
			progress->GetSizer()->InformFirstDirection(wxHORIZONTAL, progress->GetClientSize().x, -1);
			progress->FitInside();
			progress->Layout();
		});
	});
	UpdateOverallProgress({});
	UpdateImageJobProgress({});
	auto* preview = new wxPanel(notebook_);
	preview->SetBackgroundColour(Theme::Subtle());
	auto* previewSizer = new wxBoxSizer(wxVERTICAL);
	auto* previewHeading = Label(preview, "Image preview", true);
	previewHeading->SetFont(Theme::BodyFont().Larger().Bold());
	previewSizer->Add(previewHeading, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(12));
	previewSizer->Add(Paragraph(preview, "Select a queued image to preview."),
		0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(8));
	preview->SetSizer(previewSizer);
	wxFileName executable(wxStandardPaths::Get().GetExecutablePath());
	wxFileName svgFile = wxFileName::DirName(executable.GetPath());
	svgFile.AppendDir("resources");
	svgFile.AppendDir("icons");
	svgFile.AppendDir("lucide");
	svgFile.SetFullName("image-plus.svg");
	const wxString svgPath = svgFile.GetFullPath();
	wxBitmapBundle svgBundle;
	wxBitmap icon16;
	wxBitmap icon20;
	wxSize requested16 = FromDIP(wxSize(16, 16));
	wxSize requested20 = FromDIP(wxSize(20, 20));
	if (wxFileExists(svgPath)) {
		svgBundle = wxBitmapBundle::FromSVGFile(svgPath, wxSize(24, 24));
		if (svgBundle.IsOk()) {
			icon16 = svgBundle.GetBitmap(requested16);
			icon20 = svgBundle.GetBitmap(requested20);
		}
	}
	const bool icon16Valid = HasVisibleSquareContent(icon16, requested16);
	const bool icon20Valid = HasVisibleSquareContent(icon20, requested20);
	const bool svgTestPassed = icon16Valid && icon20Valid;
	if (svgTestPassed) {
		svgSmokeTestResult_ = wxString::Format(
			"PASS: SVG found beside executable; 16 DIP rendered %dx%d px and 20 DIP rendered %dx%d px.",
			icon16.GetWidth(), icon16.GetHeight(), icon20.GetWidth(), icon20.GetHeight());
	} else if (!wxFileExists(svgPath)) {
		svgSmokeTestResult_ = "FAIL: SVG resource not found beside executable: " + svgPath;
	} else if (!svgBundle.IsOk()) {
		svgSmokeTestResult_ = "FAIL: wxBitmapBundle::FromSVGFile() could not load " + svgPath;
	} else {
		svgSmokeTestResult_ = wxString::Format(
			"FAIL: SVG bitmap validation failed (16 DIP: %dx%d, 20 DIP: %dx%d).",
			icon16.GetWidth(), icon16.GetHeight(), icon20.GetWidth(), icon20.GetHeight());
	}
	auto* previews = new wxBoxSizer(wxHORIZONTAL);
	for (const auto* caption : {"INPUT IMAGE", "OUTPUT SID"}) {
		auto* well = new wxPanel(preview, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE);
		well->SetBackgroundColour(Theme::Background());
		auto* wellSizer = new wxBoxSizer(wxVERTICAL);
		const auto& icon = wxString(caption) == "INPUT IMAGE" ? imageIcon : fileImageIcon;
		wellSizer->Add(IconHeading(well, icon, Label(well, caption, true)), 0, wxALL, FromDIP(12));
		if (wxString(caption) == "INPUT IMAGE") {
			inputPreview_ = new wxPanel(well);
			inputPreview_->SetLabel("Input image preview: no image selected");
			inputPreview_->SetBackgroundStyle(wxBG_STYLE_PAINT);
			inputPreview_->Bind(wxEVT_PAINT, &MainFrame::PaintImagePreview, this);
			inputPreview_->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
				inputPreview_->Refresh();
				event.Skip();
			});
			wellSizer->Add(inputPreview_, 1, wxEXPAND | wxALL, FromDIP(8));
		} else {
			wellSizer->AddStretchSpacer();
			wellSizer->Add(Label(well, "No preview"), 0, wxALIGN_CENTER | wxALL, FromDIP(12));
			wellSizer->AddStretchSpacer();
		}
		well->SetSizer(wellSizer);
		previews->Add(well, 1, wxEXPAND | wxALL, FromDIP(6));
	}
	preview->GetSizer()->Add(previews, 1, wxEXPAND | wxALL, FromDIP(8));
	// Native notebook padding doesn't control the gap between its image and text.
	notebook_->AddPage(properties, "  Properties", true, propertiesIcon);
	notebook_->AddPage(progress, "  Progress", false, progressIcon);
	notebook_->AddPage(preview, "  Preview", false, previewIcon);
	notebook_->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [this](wxBookCtrlEvent& event) {
		RequestPreviewUpdate();
		event.Skip();
	});
	UpdateNotebookTabSize();
	Bind(wxEVT_DPI_CHANGED, [this](wxDPIChangedEvent& event) {
		event.Skip();
		CallAfter([this] { UpdateNotebookTabSize(); });
	});

	auto* logPanel = new wxPanel(outer);
	logPanel->SetBackgroundColour(Theme::Surface());
	auto* logSizer = new wxBoxSizer(wxVERTICAL);
	auto* logHeader = new wxBoxSizer(wxHORIZONTAL);
	logHeader->Add(IconHeading(logPanel, terminalIcon, Label(logPanel, "Output / Log", true)), 1, wxALIGN_CENTER_VERTICAL);
	logHeader->Add(Badge(logPanel, "  SESSION ACTIVITY  "), 0, wxALIGN_CENTER_VERTICAL);
	logSizer->Add(logHeader, 0, wxEXPAND | wxALL, FromDIP(12));
	logSizer->Add(new wxStaticLine(logPanel), 0, wxEXPAND);
	log_ = new wxTextCtrl(logPanel, wxID_ANY, wxEmptyString, wxDefaultPosition,
						  wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP | wxBORDER_NONE);
	log_->SetFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE).FaceName("Consolas"));
	log_->SetBackgroundColour(Theme::Subtle());
	log_->SetForegroundColour(Theme::Text());
	logSizer->Add(log_, 1, wxEXPAND | wxALL, FromDIP(10));
	logPanel->SetSizer(logSizer);

	workspace->SplitVertically(queue, notebook_, FromDIP(500));
	outer->SplitHorizontally(workspace, logPanel, -FromDIP(175));
	rootSizer->Add(outer, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
	root->SetSizer(rootSizer);
	auto* frameSizer = new wxBoxSizer(wxVERTICAL);
	frameSizer->Add(root, 1, wxEXPAND);
	SetSizer(frameSizer);

	Bind(wxEVT_MENU, &MainFrame::OnCommand, this);
	Bind(wxEVT_BUTTON, &MainFrame::OnCommand, this);
	AppendLog("[INFO] Application shell ready. No compression backend is connected.");
	AppendLog("[INFO] JPG/PNG image import is available; compression is not connected.");
	AppendLog("[SVG] " + svgSmokeTestResult_);
	Centre();
	CallAfter([this, outer, workspace] {
		Layout();
		outer->SetSashPosition(outer->GetClientSize().y - FromDIP(175));
		workspace->SetSashPosition(workspace->GetClientSize().x * 45 / 100);
	});
}

void MainFrame::UpdateOverallProgress(const OverallProgress& progress)
{
	if (!wxIsMainThread()) {
		wxLogError("UpdateOverallProgress must be called on the UI thread.");
		return;
	}
	const auto style = progress.status ? GetJobStatusStyle(*progress.status) : std::nullopt;
	if ((progress.status && !style) ||
		(progress.percentage && (!progress.status || *progress.percentage < 0 || *progress.percentage > 100))) {
		AppendLog("[ERROR] Invalid overall job status or percentage; progress display was not changed.");
		return;
	}

	wxWindowUpdateLocker lock(progressPanel_);
	overallStatus_->SetLabel(style ? "  " + style->text.Upper() + "  " : "  IDLE  ");
	overallStatus_->SetForegroundColour(style ? style->foreground : Theme::Accent());
	overallStatus_->SetBackgroundColour(style ? style->background : Theme::AccentSoft());
	overallStatus_->Refresh();
	overallPercentage_->SetLabel(progress.percentage ? wxString::Format("%d%%", *progress.percentage) : "--%");
	overallPercentage_->SetToolTip(progress.percentage ? "Overall compression progress." :
		(progress.status ? "Overall percentage is not available." :
			"Overall percentage is unavailable until a compression job starts."));
	overallGauge_->SetValue(progress.percentage.value_or(0));
	overallGauge_->Enable(progress.percentage.has_value());
	overallGauge_->SetName(progress.status ? "Overall compression progress" : "Overall compression progress - idle");
	overallGauge_->SetToolTip(progress.status ? "Overall compression progress." : "No compression job is running.");
	currentJobFile_->SetLabel(progress.currentFile);
	currentJobFile_->SetToolTip(progress.currentFile);
	currentJobStatus_->SetLabel(style ? style->text : "Idle - no active job");
	currentJobStatus_->SetToolTip(currentJobStatus_->GetLabel());
	jobElapsedTime_->SetLabel(progress.elapsedTime);
	jobElapsedTime_->SetToolTip(progress.elapsedTime);
	progressIdleNotice_->Show(!progress.status);
	progressPanel_->Layout();
	progressPanel_->FitInside();
}

void MainFrame::UpdateImageJobProgress(const std::vector<ImageJobProgress>& jobs)
{
	if (!wxIsMainThread()) {
		wxLogError("UpdateImageJobProgress must be called on the UI thread.");
		return;
	}
	if (jobs.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
		AppendLog("[ERROR] Too many image jobs for the progress table; display was not changed.");
		return;
	}

	// Total includes cancelled jobs; the four status counters show only their named states.
	std::array<size_t, 5> counts{jobs.size(), 0, 0, 0, 0};
	for (const auto& job : jobs) {
		if (!GetJobStatusStyle(job.status) || job.percentage < 0 || job.percentage > 100) {
			AppendLog("[ERROR] Invalid image job status or percentage; progress table was not changed.");
			return;
		}
		switch (job.status) {
		case JobStatus::Pending: ++counts[1]; break;
		case JobStatus::Processing: ++counts[2]; break;
		case JobStatus::Completed: ++counts[3]; break;
		case JobStatus::Failed: ++counts[4]; break;
		case JobStatus::Cancelled: break;
		}
	}

	wxWindowUpdateLocker lock(progressPanel_);
	while (static_cast<size_t>(jobList_->GetItemCount()) > jobs.size()) {
		jobList_->DeleteItem(jobList_->GetItemCount() - 1);
	}
	for (size_t row = 0; row < jobs.size(); ++row) {
		const auto& job = jobs[row];
		wxVariant status;
		status << wxDataViewIconText(GetJobStatusStyle(job.status)->text);
		if (row == static_cast<size_t>(jobList_->GetItemCount())) {
			wxVector<wxVariant> values;
			values.push_back(wxVariant(job.imageName));
			values.push_back(status);
			values.push_back(wxVariant(static_cast<long>(job.percentage)));
			jobList_->AppendItem(values);
		} else {
			const auto index = static_cast<unsigned int>(row);
			jobList_->SetTextValue(job.imageName, index, 0);
			jobList_->SetValue(status, index, 1);
			jobList_->SetValue(wxVariant(static_cast<long>(job.percentage)), index, 2);
		}
	}
	for (size_t index = 0; index < counts.size(); ++index) {
		jobCounters_[index]->SetLabel(wxString::Format("%llu", static_cast<unsigned long long>(counts[index])));
	}
	jobList_->SetName(jobs.empty() ? "Per-image compression progress - no jobs" : "Per-image compression progress");
	jobsEmptyNotice_->Show(jobs.empty());
	progressPanel_->Layout();
	progressPanel_->FitInside();
}

void MainFrame::UpdateNotebookTabSize()
{
	int textWidth = 0;
	int textHeight = 0;
	for (size_t i = 0; i < notebook_->GetPageCount(); ++i) {
		const auto extent = notebook_->GetTextExtent(notebook_->GetPageText(i));
		textWidth = wxMax(textWidth, extent.x);
		textHeight = wxMax(textHeight, extent.y);
	}
	const int width = wxMax(notebook_->FromDIP(120), textWidth + notebook_->FromDIP(44));
	const int height = wxMax(notebook_->FromDIP(32), textHeight + notebook_->FromDIP(12));
	notebook_->SetPadding(notebook_->FromDIP(wxSize(8, 9)));
	notebook_->SetTabSize(wxSize(width, height));
}

void MainFrame::CreateMenus()
{
	auto* menus = new wxMenuBar();
	auto* file = new wxMenu();
	file->Append(AddImages, "&Add Images...\tCtrl+O", "Add JPG, JPEG, or PNG images");
	file->AppendSeparator();
	file->Append(wxID_EXIT, "E&xit\tAlt+F4");
	menus->Append(file, "&File");
	auto* jobs = new wxMenu();
	jobs->Append(SelectAllImages, "Select &All Images (Ctrl+A in queue)", "Select all images in the queue");
	jobs->Append(DeselectAllImages, "&Deselect All Images (Ctrl+D in queue)", "Deselect all images in the queue");
	jobs->Append(RemoveImages, "&Remove Images (Delete in queue)");
	jobs->Append(ClearQueue, "C&lear Queue");
	jobs->AppendSeparator();
	jobs->Append(StartCompression, "&Start Compression");
	jobs->Append(CancelCompression, "&Cancel");
	for (int id : {SelectAllImages, DeselectAllImages, RemoveImages, ClearQueue, StartCompression, CancelCompression}) jobs->Enable(id, false);
	menus->Append(jobs, "&Jobs");
	auto* options = new wxMenu();
	options->Append(Settings, "&Settings...");
	menus->Append(options, "&Options");
	auto* tools = new wxMenu();
	tools->Append(Preview, "&Preview");
	tools->Append(ShowLog, "Show Output / &Log");
	menus->Append(tools, "&Tools");
	auto* help = new wxMenu();
	help->Append(wxID_ABOUT, "&About MrSID Compressor");
	menus->Append(help, "&Help");
	SetMenuBar(menus);
}

void MainFrame::ShowAddImagesDialog()
{
	wxFileDialog dialog(this, "Add Images", wxEmptyString, wxEmptyString,
		"Image files (*.jpg;*.jpeg;*.png)|*.jpg;*.jpeg;*.png|All files (*.*)|*.*",
		wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
	if (dialog.ShowModal() != wxID_OK) return;

	wxArrayString paths;
	dialog.GetPaths(paths);
	ImportImages(paths);
}

void MainFrame::ImportImages(const wxArrayString& paths)
{
	if (paths.empty()) return;

	wxString failures;
	size_t added = 0;
	size_t duplicates = 0;
	size_t failed = 0;
	for (const auto& path : paths) {
		ImageMetadata image;
		wxString error;
		if (!ReadImageMetadata(path, image, error)) {
			AppendLog("[ERROR] " + path + ": " + error);
			failures += path + ": " + error + "\n";
			++failed;
			continue;
		}
		bool duplicate = false;
		for (const auto& existing : images_) {
			if (existing.path.CmpNoCase(image.path) == 0) {
				duplicate = true;
				break;
			}
		}
		if (duplicate) {
			++duplicates;
			continue;
		}
		const long row = queueList_->InsertItem(queueList_->GetItemCount(), image.filename);
		if (row == -1) {
			error = "Could not add the image to the queue display.";
			AppendLog("[ERROR] " + image.path + ": " + error);
			failures += image.path + ": " + error + "\n";
			++failed;
			continue;
		}
		queueList_->SetItem(row, 1, image.format);
		queueList_->SetItem(row, 2, wxString::Format("%u x %u", image.width, image.height));
		queueList_->SetItem(row, 3, wxString::Format("%llu bytes", static_cast<unsigned long long>(image.fileSize)));
		images_.push_back(image);
		++added;
	}
	UpdateQueueView();
	const auto summary = wxString::Format("Image import complete: %llu added, %llu duplicates skipped, %llu failed.",
		static_cast<unsigned long long>(added), static_cast<unsigned long long>(duplicates),
		static_cast<unsigned long long>(failed));
	AppendLog(wxString(failed ? "[WARN] " : "[INFO] ") + summary);
	SetStatusText(summary, 0);
	if (!failures.empty()) {
		wxMessageBox("Some files could not be imported:\n\n" + failures,
			"Image import", wxOK | wxICON_WARNING, this);
	}
}

void MainFrame::UpdateQueueActions()
{
	const bool hasSelection = queueList_->GetSelectedItemCount() > 0;
	const bool hasImages = !images_.empty();
	FindWindow(RemoveImages)->Enable(hasImages && hasSelection);
	FindWindow(ClearQueue)->Enable(hasImages);
	GetMenuBar()->Enable(SelectAllImages, hasImages);
	GetMenuBar()->Enable(DeselectAllImages, hasImages && hasSelection);
	GetMenuBar()->Enable(RemoveImages, hasImages && hasSelection);
	GetMenuBar()->Enable(ClearQueue, hasImages);
}

void MainFrame::UpdateQueueView()
{
	const bool empty = images_.empty();
	queueEmpty_->Show(empty);
	queuePanel_->GetSizer()->GetItem(queueList_)->SetProportion(empty ? 0 : 1);
	queueCount_->SetLabel(wxString::Format("  %llu %s  ",
		static_cast<unsigned long long>(images_.size()), images_.size() == 1 ? "IMAGE" : "IMAGES"));
	for (int column = 1; column < 4; ++column) {
		const int minimum = column == 1 ? 60 : (column == 2 ? 100 : 80);
		if (empty) {
			queueList_->SetColumnWidth(column, FromDIP(minimum));
		} else {
			queueList_->SetColumnWidth(column, wxLIST_AUTOSIZE);
			queueList_->SetColumnWidth(column, wxMax(FromDIP(minimum), queueList_->GetColumnWidth(column)));
		}
	}
	queuePanel_->Layout();
	const int otherColumns = queueList_->GetColumnWidth(1) + queueList_->GetColumnWidth(2) +
		queueList_->GetColumnWidth(3) + FromDIP(8);
	queueList_->SetColumnWidth(0, wxMax(FromDIP(110), queueList_->GetClientSize().x - otherColumns));
	UpdateQueueActions();
	UpdateSelectedImageProperties();
}

const ImageMetadata* MainFrame::GetSelectedImage() const
{
	long row = queueList_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_FOCUSED);
	if (row == -1 || !(queueList_->GetItemState(row, wxLIST_STATE_SELECTED) & wxLIST_STATE_SELECTED)) {
		row = queueList_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
	}
	return row >= 0 && static_cast<size_t>(row) < images_.size() ? &images_[row] : nullptr;
}

void MainFrame::UpdateSelectedImageProperties()
{
	RequestPreviewUpdate();
	const ImageMetadata* image = GetSelectedImage();
	const auto setValue = [](wxStaticText* label, const wxString& value) {
		label->SetLabelText(value);
		label->SetToolTip(value);
	};
	setValue(selectedFilename_, image ? image->filename : "No image selected");
	setValue(selectedPath_, image ? image->path : "Not available");
	setValue(selectedFormat_, image ? image->format : "Not available");
	setValue(selectedDimensions_, image ? wxString::Format("%u x %u", image->width, image->height) : "Not available");
	setValue(selectedFileSize_, image ? FormatPropertyFileSize(image->fileSize) : "Not available");
}

void MainFrame::RequestPreviewUpdate()
{
	// Selection notifications can arrive while rows and metadata are being removed.
	if (previewUpdatePending_) return;
	previewUpdatePending_ = true;
	CallAfter([this] {
		previewUpdatePending_ = false;
		UpdateImagePreview();
	});
}

void MainFrame::UpdateImagePreview()
{
	const auto* selected = GetSelectedImage();
	const wxString path = selected ? selected->path : wxString();
	if (notebook_->GetSelection() != 2 || path.empty()) {
		previewPath_.clear();
		previewImage_ = wxNullImage;
		previewBitmap_ = wxNullBitmap;
		previewMessage_ = "No image selected";
		inputPreview_->SetLabel("Input image preview: no image selected");
		inputPreview_->Refresh();
		return;
	}
	if (path == previewPath_) return;
	previewPath_ = path;
	previewImage_ = wxNullImage;
	previewBitmap_ = wxNullBitmap;
	previewMessage_ = "Preview unavailable\nSee Output / Log";
	ImageMetadata current;
	wxString error;
	if (ReadImageMetadata(path, current, error)) {
		if (!wxImage::FindHandler(wxBITMAP_TYPE_JPEG)) wxImage::AddHandler(new wxJPEGHandler());
		if (!wxImage::FindHandler(wxBITMAP_TYPE_PNG)) wxImage::AddHandler(new wxPNGHandler());
		// JPEG can downsample during decoding; other handlers are bounded after decoding.
		previewImage_.SetOption(wxIMAGE_OPTION_MAX_WIDTH, 2048);
		previewImage_.SetOption(wxIMAGE_OPTION_MAX_HEIGHT, 2048);
		bool loaded;
		{
			wxLogNull suppressDecoderDialogs;
			loaded = previewImage_.LoadFile(path, current.format == "JPEG" ? wxBITMAP_TYPE_JPEG : wxBITMAP_TYPE_PNG);
		}
		if (!loaded || !previewImage_.IsOk()) {
			previewImage_ = wxNullImage;
			error = "The image could not be decoded (invalid, corrupted, or unreadable file).";
		}
	}
	if (!error.empty()) {
		AppendLog("[ERROR] Preview: " + path + ": " + error);
		inputPreview_->SetLabel("Input image preview: unavailable");
	} else {
		previewMessage_.clear();
		inputPreview_->SetLabel("Input image preview: " + current.filename);
	}
	inputPreview_->Refresh();
}

void MainFrame::PaintImagePreview(wxPaintEvent&)
{
	wxAutoBufferedPaintDC dc(inputPreview_);
	dc.SetBackground(wxBrush(Theme::Background()));
	dc.Clear();
	const auto area = inputPreview_->GetClientSize();
	if (area.x <= 0 || area.y <= 0) return;
	if (!previewImage_.IsOk()) {
		dc.SetFont(Theme::BodyFont());
		dc.SetTextForeground(Theme::Muted());
		dc.DrawLabel(previewMessage_, wxRect(wxPoint(0, 0), area), wxALIGN_CENTER);
		return;
	}
	const double scale = wxMin(static_cast<double>(area.x) / previewImage_.GetWidth(),
		static_cast<double>(area.y) / previewImage_.GetHeight());
	const wxSize size(wxMax(1, static_cast<int>(previewImage_.GetWidth() * scale)),
		wxMax(1, static_cast<int>(previewImage_.GetHeight() * scale)));
	if (!previewBitmap_.IsOk() || previewBitmap_.GetSize() != size) {
		previewBitmap_ = wxBitmap(previewImage_.Scale(size.x, size.y, wxIMAGE_QUALITY_HIGH));
		if (!previewBitmap_.IsOk()) {
			AppendLog("[ERROR] Could not render image preview: " + previewPath_);
			previewImage_ = wxNullImage;
			previewMessage_ = "Preview unavailable\nSee Output / Log";
			inputPreview_->SetLabel("Input image preview: unavailable");
			inputPreview_->Refresh();
			return;
		}
	}
	dc.DrawBitmap(previewBitmap_, (area.x - size.x) / 2, (area.y - size.y) / 2, true);
}

void MainFrame::RemoveSelectedImages()
{
	std::vector<long> selected;
	long row = -1;
	while ((row = queueList_->GetNextItem(row, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED)) != -1) {
		if (static_cast<size_t>(row) >= images_.size()) {
			AppendLog("[ERROR] Cannot remove images: queue selection is out of range.");
			SetStatusText("Cannot remove images: invalid queue selection.", 0);
			return;
		}
		selected.push_back(row);
	}
	if (selected.empty()) {
		SetStatusText("Select one or more images to remove.", 0);
		UpdateQueueActions();
		return;
	}
	// Snapshot selections and delete backwards so remaining row indices stay valid.
	size_t removed = 0;
	for (auto it = selected.rbegin(); it != selected.rend(); ++it) {
		const auto path = images_[*it].path;
		if (!queueList_->DeleteItem(*it)) {
			AppendLog("[ERROR] Could not remove queue entry: " + path);
			SetStatusText("Could not remove a queue entry. See Output / Log.", 0);
			UpdateQueueView();
			return;
		}
		images_.erase(images_.begin() + *it);
		++removed;
	}
	UpdateQueueView();
	const auto message = wxString::Format("Removed %llu image(s) from the queue.",
		static_cast<unsigned long long>(removed));
	AppendLog("[INFO] " + message);
	SetStatusText(message, 0);
}

void MainFrame::ClearImageQueue()
{
	if (images_.empty()) {
		UpdateQueueView();
		SetStatusText("The image queue is already empty.", 0);
		return;
	}
	const auto count = images_.size();
	if (!queueList_->DeleteAllItems()) {
		AppendLog("[ERROR] Could not clear the image queue.");
		SetStatusText("Could not clear the queue. See Output / Log.", 0);
		return;
	}
	images_.clear();
	UpdateQueueView();
	const auto message = wxString::Format("Cleared queue: %llu image(s) removed.",
		static_cast<unsigned long long>(count));
	AppendLog("[INFO] " + message);
	SetStatusText(message, 0);
}

void MainFrame::OnCommand(wxCommandEvent& event)
{
	switch (event.GetId()) {
	case wxID_EXIT: Close(); break;
	case Preview: notebook_->SetSelection(2); notebook_->SetFocus(); break;
	case ShowLog: log_->SetFocus(); break;
	case AddImages:
		ShowAddImagesDialog();
		break;
	case SelectAllImages: {
		const long count = queueList_->GetItemCount();
		if (count == 0) {
			SetStatusText("The image queue is empty.", 0);
			break;
		}
		bool success = true;
		for (long row = 0; row < count; ++row) {
			if (!queueList_->SetItemState(row, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED)) {
				success = false;
				break;
			}
		}
		UpdateQueueActions();
		UpdateSelectedImageProperties();
		if (!success) {
			AppendLog("[ERROR] Could not select every image in the queue.");
			SetStatusText("Could not select every image. See Output / Log.", 0);
		} else {
			SetStatusText(wxString::Format("Selected %ld image(s).", count), 0);
		}
		break;
	}
	case DeselectAllImages: {
		bool success = true;
		for (long row = queueList_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
			 row != -1; row = queueList_->GetNextItem(row, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED)) {
			if (!queueList_->SetItemState(row, 0, wxLIST_STATE_SELECTED)) {
				success = false;
				break;
			}
		}
		UpdateQueueActions();
		UpdateSelectedImageProperties();
		if (!success) {
			AppendLog("[ERROR] Could not deselect every image in the queue.");
			SetStatusText("Could not deselect every image. See Output / Log.", 0);
		} else {
			SetStatusText("Image selection cleared.", 0);
		}
		break;
	}
	case RemoveImages:
		RemoveSelectedImages();
		break;
	case ClearQueue:
		ClearImageQueue();
		break;
	case Settings:
		wxMessageBox("Settings will be added in a later phase.\nNo configuration has been changed.",
					 "Settings - UI prototype", wxOK | wxICON_INFORMATION, this);
		break;
	case wxID_ABOUT:
		wxMessageBox("MrSID Compressor\nStandalone C++ / wxWidgets application\n\nPhase 1: Main Application Shell\nCompression backend not connected.",
					 "About MrSID Compressor", wxOK | wxICON_INFORMATION, this);
		break;
	default: event.Skip(); break;
	}
}

void MainFrame::AppendLog(const wxString& message)
{
	log_->AppendText("[" + wxDateTime::Now().FormatISOTime() + "] " + message + "\n");
}
