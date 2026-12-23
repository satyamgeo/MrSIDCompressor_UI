#pragma once

#include <wx/string.h>
#include <cstdint>

struct ImageMetadata
{
	wxString path;
	wxString filename;
	wxString format;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::uintmax_t fileSize = 0;
};

bool ReadImageMetadata(const wxString& path, ImageMetadata& metadata, wxString& error);
