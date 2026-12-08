#pragma once
#include <filesystem>
#include <optional>
#include <string>
class wxWindow;
enum class FilePurpose { OpenEsx, OpenWav, SaveEsx, SaveWav };
std::optional<std::filesystem::path> chooseFile(wxWindow* parent,FilePurpose purpose,
    const std::filesystem::path& directory={},const std::string& filename={});
