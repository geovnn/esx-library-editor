#pragma once
#include <filesystem>
#include <functional>
#include <memory>
class wxFrame;

// AppKit owns the title's document popover; wx retains window lifetime,
// editing, undo and verified copy-only saving.
class DocumentWindow {
public:
    virtual ~DocumentWindow() = default;
    virtual void update(const std::filesystem::path& file,bool modified) = 0;
    virtual void flushMetadata(std::function<void(bool)> done) = 0;
    virtual void rename() = 0;
    virtual void move() = 0;
    static std::unique_ptr<DocumentWindow> create(wxFrame* frame,const std::filesystem::path& file,
        std::function<bool()> available,
        std::function<void(const std::filesystem::path&)> relocated,
        std::function<void()> saveCopy);
};
