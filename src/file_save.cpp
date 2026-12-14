#include "esx.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <system_error>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <random>
#else
#include <fcntl.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif
#endif

namespace esx {
namespace {
namespace fs = std::filesystem;
[[noreturn]] void ioError(const char* operation) {
#ifdef _WIN32
    auto code = static_cast<int>(GetLastError());
#else
    auto code = errno;
#endif
    throw std::runtime_error(std::string(operation)+": "+std::system_category().message(code));
}
class StagedFile {
public:
    fs::path path;
#ifdef _WIN32
    HANDLE handle=INVALID_HANDLE_VALUE;
#else
    int handle=-1;
#endif
    explicit StagedFile(const fs::path& folder) {
#ifdef _WIN32
        std::random_device random;
        for(int i=0;i<32;++i) {
            path=folder/(L".esx-library-editor-"+std::to_wstring(random())+L".tmp");
            handle=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(handle!=INVALID_HANDLE_VALUE) return;
            if(GetLastError()!=ERROR_FILE_EXISTS) ioError("Cannot create the temporary file");
        }
        ioError("Cannot create the temporary file");
#else
        auto pattern=(folder/".esx-library-editor-XXXXXX").string();
        std::vector<char> chars(pattern.begin(),pattern.end()); chars.push_back(0);
        handle=mkstemp(chars.data());
        if(handle<0) ioError("Cannot create the temporary file");
        path=chars.data();
#endif
    }
    ~StagedFile() {
#ifdef _WIN32
        if(handle!=INVALID_HANDLE_VALUE) CloseHandle(handle);
#else
        if(handle>=0) ::close(handle);
#endif
        if(!path.empty()) { std::error_code ignored; fs::remove(path,ignored); }
    }
    void write(const std::vector<std::uint8_t>& bytes) {
        std::size_t offset=0;
        while(offset<bytes.size()) {
#ifdef _WIN32
            DWORD count=0;
            if(!WriteFile(handle,bytes.data()+offset,static_cast<DWORD>(bytes.size()-offset),&count,nullptr) || !count)
                ioError("ESX write failed");
#else
            auto count=::write(handle,bytes.data()+offset,bytes.size()-offset);
            if(count<0 && errno==EINTR) continue;
            if(count<=0) ioError("ESX write failed");
#endif
            offset+=static_cast<std::size_t>(count);
        }
#ifdef _WIN32
        if(!FlushFileBuffers(handle)) ioError("ESX sync failed");
        if(!CloseHandle(handle)) { handle=INVALID_HANDLE_VALUE; ioError("ESX close failed"); }
        handle=INVALID_HANDLE_VALUE;
#else
        if(fsync(handle)!=0) ioError("ESX sync failed");
        auto fd=handle; handle=-1;
        if(::close(fd)!=0) ioError("ESX close failed");
#endif
    }
    void commit(const fs::path& destination,bool overwrite) {
#ifdef _WIN32
        if(!MoveFileExW(path.c_str(),destination.c_str(),MOVEFILE_WRITE_THROUGH|(overwrite?MOVEFILE_REPLACE_EXISTING:0)))
            ioError("Cannot complete the ESX save");
#elif defined(__APPLE__)
        if(renamex_np(path.c_str(),destination.c_str(),overwrite?0:RENAME_EXCL)!=0)
            ioError("Cannot complete the ESX save");
#elif defined(__linux__) && defined(SYS_renameat2)
        if(syscall(SYS_renameat2,AT_FDCWD,path.c_str(),AT_FDCWD,destination.c_str(),overwrite?0:1)!=0)
            ioError("Cannot complete the ESX save");
#else
        if(overwrite) {
            if(::rename(path.c_str(),destination.c_str())!=0) ioError("Cannot complete the ESX save");
        } else {
            if(::link(path.c_str(),destination.c_str())!=0) ioError("Cannot complete the ESX save");
            ::unlink(path.c_str());
        }
#endif
        path.clear();
    }
};
}

void Document::relocateOrigin(const fs::path& path) {
    if(origin_.empty()) throw std::runtime_error("The library has no source file.");
    auto location=fs::canonical(path);
    if(!fs::is_regular_file(location)) throw std::runtime_error("The source must be an ESX file.");
    origin_=std::move(location);
}

void Document::saveCopy(const fs::path& requested,bool overwrite) const {
    if(requested.empty() || requested.filename().empty()) throw std::runtime_error("Choose a name for the new ESX file.");
    auto destination=fs::canonical(fs::absolute(requested).parent_path())/requested.filename();
    auto checkDestination=[&] {
        if(!origin_.empty() && (destination==origin_ || (fs::exists(destination) && fs::equivalent(destination,origin_))))
            throw std::runtime_error("Save to a new file: the original library must stay untouched.");
        if(fs::is_symlink(fs::symlink_status(destination))) throw std::runtime_error("Choose an ESX file that is not a symbolic link.");
        if(fs::exists(destination) && (!overwrite || !fs::is_regular_file(destination)))
            throw std::runtime_error("The destination already exists. Choose another name or confirm replacing a copy.");
    };
    checkDestination();
    auto bytes=serialize();
    // Validate the edited structure before creating anything on disk.
    Document::parse(bytes);
    StagedFile temporary(destination.parent_path());
    temporary.write(bytes);
    auto verified=Document::load(temporary.path);
    if(verified.originalBytes()!=bytes) throw std::runtime_error("Verification of the written ESX file failed.");
    checkDestination();
    temporary.commit(destination,overwrite);
}
} // namespace esx
