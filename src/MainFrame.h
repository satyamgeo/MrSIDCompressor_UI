#pragma once

#include "ImageMetadata.h"

#include <wx/frame.h>
#include <wx/image.h>
#include <wx/bitmap.h>
#include <wx/string.h>
#include <array>
#include <optional>
#include <vector>

class wxDataViewListCtrl;
class wxGauge;
class wxScrolledWindow;
class wxListCtrl;
class wxNotebook;
class wxPanel;
class wxStaticText;
class wxTextCtrl;

class MainFrame final : public wxFrame
{
public:
	MainFrame();

	enum class JobStatus { Pending, Processing, Completed, Failed, Cancelled };
	struct ImageJobProgress
	{
		wxString imageName;
		JobStatus status = JobStatus::Pending;
		int percentage = 0;
	};
	struct OverallProgress
	{
		std::optional<JobStatus> status;
		std::optional<int> percentage;
		wxString currentFile = "None";
		wxString elapsedTime = "Not started";
	};

	// UI-thread only. Default overall data and an empty image list restore idle UI.
	void UpdateOverallProgress(const OverallProgress& progress);
	void UpdateImageJobProgress(const std::vector<ImageJobProgress>& jobs);

private:
	void CreateMenus();
	void UpdateNotebookTabSize();
	void ShowAddImagesDialog();
	void ImportImages(const wxArrayString& paths);
	void RemoveSelectedImages();
	void ClearImageQueue();
	void UpdateQueueView();
	void UpdateQueueActions();
	const ImageMetadata* GetSelectedImage() const;
	void UpdateSelectedImageProperties();
	void RequestPreviewUpdate();
	void UpdateImagePreview();
	void PaintImagePreview(wxPaintEvent& event);
	void OnCommand(wxCommandEvent& event);
	void AppendLog(const wxString& message);

	std::vector<ImageMetadata> images_;
	wxListCtrl* queueList_ = nullptr;
	wxPanel* queuePanel_ = nullptr;
	wxPanel* queueEmpty_ = nullptr;
	wxStaticText* queueCount_ = nullptr;
	wxStaticText* selectedFilename_ = nullptr;
	wxStaticText* selectedPath_ = nullptr;
	wxStaticText* selectedFormat_ = nullptr;
	wxStaticText* selectedDimensions_ = nullptr;
	wxStaticText* selectedFileSize_ = nullptr;
	wxNotebook* notebook_ = nullptr;
	wxScrolledWindow* progressPanel_ = nullptr;
	wxStaticText* overallStatus_ = nullptr;
	wxStaticText* overallPercentage_ = nullptr;
	wxGauge* overallGauge_ = nullptr;
	wxStaticText* currentJobFile_ = nullptr;
	wxStaticText* currentJobStatus_ = nullptr;
	wxStaticText* jobElapsedTime_ = nullptr;
	wxStaticText* progressIdleNotice_ = nullptr;
	std::array<wxStaticText*, 5> jobCounters_{};
	wxDataViewListCtrl* jobList_ = nullptr;
	wxStaticText* jobsEmptyNotice_ = nullptr;
	wxPanel* inputPreview_ = nullptr;
	wxImage previewImage_;
	wxBitmap previewBitmap_;
	wxString previewPath_;
	wxString previewMessage_ = "No image selected";
	bool previewUpdatePending_ = false;
	wxTextCtrl* log_ = nullptr;
	wxString svgSmokeTestResult_;
};
