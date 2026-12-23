#include "ImageMetadata.h"

#include <array>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <limits>
#include <system_error>
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace
{
class ComScope
{
public:
	ComScope() : result_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
	~ComScope() { if (SUCCEEDED(result_)) CoUninitialize(); }
	bool IsReady() const { return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE; }
	HRESULT Result() const { return result_; }
private:
	HRESULT result_;
};

wxString ErrorCode(const wxString& message, HRESULT result)
{
	return wxString::Format("%s (0x%08lX)", message, static_cast<unsigned long>(result));
}

bool HasValidEndMarker(const std::filesystem::path& path, bool jpeg, wxString& error)
{
	std::ifstream stream(path, std::ios::binary);
	if (!stream) {
		error = "Cannot read image file contents.";
		return false;
	}

	constexpr std::array<unsigned char, 12> pngEndMarker{
		0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82
	};
	const std::streamoff markerSize = jpeg ? 2 : static_cast<std::streamoff>(pngEndMarker.size());
	stream.seekg(-markerSize, std::ios::end);
	std::array<unsigned char, 12> marker{};
	stream.read(reinterpret_cast<char*>(marker.data()), markerSize);
	if (!stream || (jpeg ? (marker[0] != 0xFF || marker[1] != 0xD9) :
		!std::equal(pngEndMarker.begin(), pngEndMarker.end(), marker.begin()))) {
		error = jpeg ? "JPEG is missing its end-of-image marker; the file may be truncated." :
			"PNG is missing its terminal IEND chunk; the file may be truncated.";
		return false;
	}
	return true;
}
}

bool ReadImageMetadata(const wxString& path, ImageMetadata& metadata, wxString& error)
{
	metadata = {};
	error.clear();
	const std::filesystem::path input(path.ToStdWstring());
	std::error_code ec;
	const auto canonical = std::filesystem::canonical(input, ec);
	if (ec) {
		error = wxString::Format("Cannot resolve or access the file: %s", wxString::FromUTF8(ec.message()));
		return false;
	}
	const auto ext = wxString(canonical.extension().wstring()).Lower();
	const bool jpeg = ext == ".jpg" || ext == ".jpeg";
	if (!jpeg && ext != ".png") {
		error = "Unsupported file extension; select a JPG, JPEG, or PNG image.";
		return false;
	}
	if (!std::filesystem::is_regular_file(canonical, ec) || ec) {
		error = ec ? wxString::FromUTF8(ec.message()) : "The path is not a regular file.";
		return false;
	}
	const auto size = std::filesystem::file_size(canonical, ec);
	if (ec) {
		error = wxString::Format("Cannot read the file size: %s", wxString::FromUTF8(ec.message()));
		return false;
	}

	ComScope com;
	if (!com.IsReady()) {
		error = ErrorCode("Cannot initialize Windows image metadata support", com.Result());
		return false;
	}
	Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
	HRESULT result = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
		IID_PPV_ARGS(factory.GetAddressOf()));
	if (FAILED(result)) {
		error = ErrorCode("Cannot create Windows image decoder", result);
		return false;
	}
	Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
	result = factory->CreateDecoderFromFilename(canonical.c_str(), nullptr, GENERIC_READ,
		WICDecodeMetadataCacheOnDemand, decoder.GetAddressOf());
	if (FAILED(result)) {
		error = ErrorCode("Cannot open image or read its header", result);
		return false;
	}
	GUID container{};
	result = decoder->GetContainerFormat(&container);
	if (FAILED(result)) {
		error = ErrorCode("Cannot identify image format", result);
		return false;
	}
	if ((jpeg && container != GUID_ContainerFormatJpeg) || (!jpeg && container != GUID_ContainerFormatPng)) {
		error = "Image content does not match the JPG/PNG file extension.";
		return false;
	}
	if (!HasValidEndMarker(canonical, jpeg, error)) return false;

	Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
	result = decoder->GetFrame(0, frame.GetAddressOf());
	if (FAILED(result)) {
		error = ErrorCode("Cannot read image frame", result);
		return false;
	}
	UINT width = 0;
	UINT height = 0;
	result = frame->GetSize(&width, &height);
	if (FAILED(result) || width == 0 || height == 0) {
		error = FAILED(result) ? ErrorCode("Cannot read image dimensions", result) : "Image dimensions are invalid.";
		return false;
	}
	const auto maxDimension = static_cast<UINT>((std::numeric_limits<int>::max)());
	if (width > maxDimension || height > maxDimension) {
		error = "Image dimensions exceed the supported display range.";
		return false;
	}
	const auto maxImageBytes = (std::numeric_limits<size_t>::max)();
	if (static_cast<size_t>(width) > maxImageBytes / static_cast<size_t>(height) / 3) {
		error = "Image dimensions exceed the supported image-buffer size.";
		return false;
	}
	metadata.path = wxString(canonical.wstring());
	metadata.filename = wxString(canonical.filename().wstring());
	metadata.format = jpeg ? "JPEG" : "PNG";
	metadata.width = width;
	metadata.height = height;
	metadata.fileSize = size;
	error.clear();
	return true;
}
