#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <functional>
class wxWindow;
enum class FilePurpose { OpenEsx, OpenWav, SaveEsx, SaveWav, ReplaceWav };
using FileSelection=std::optional<std::filesystem::path>;
using FileCallback=std::function<void(FileSelection)>;
void chooseFile(wxWindow* parent,FilePurpose purpose,FileCallback done,
    const std::filesystem::path& directory={},const std::string& filename={});
