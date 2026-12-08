#include "file_dialog.hpp"
#include <wx/evtloop.h>
#include <wx/window.h>
#include <wx/utils.h>
#include <memory>
#import <AppKit/AppKit.h>

namespace {
NSModalResponse showPanel(NSSavePanel* panel,wxWindow* parent) {
    auto* top=wxGetTopLevelParent(parent);
    NSView* view=top?top->GetHandle():nil;
    NSWindow* window=view.window;
    if(!window) return NSModalResponseCancel;

    // Keep wxWidgets in charge of the nested event loop. AppKit owns the sheet
    // and its Go to Folder subdialog; runModal() would add a second, independent
    // application-modal loop inside a wx event/accessibility callback.
    wxEventLoop loop;
    struct Result {
        wxEventLoop* pending=nullptr;
        NSModalResponse response=NSModalResponseCancel;
        bool finished=false;
    };
    auto result=std::make_shared<Result>();
    result->pending=&loop;
    wxWindowDisabler disableWindows;
    [panel beginSheetModalForWindow:window completionHandler:^(NSModalResponse resultCode) {
        result->response=resultCode;
        result->finished=true;
        [panel orderOut:nil];
        if(result->pending && result->pending->IsRunning()) result->pending->Exit();
    }];
    auto dismiss=[&] {
        // The completion block can outlive an interrupted wx event loop.
        result->pending=nullptr;
        if(!result->finished) {
            [window endSheet:panel returnCode:NSModalResponseCancel];
            [panel orderOut:nil];
        }
    };
    try {
        if(!result->finished) loop.Run();
    } catch(...) {
        dismiss();
        throw;
    }
    dismiss();
    return result->response;
}
}

std::optional<std::filesystem::path> chooseFile(wxWindow* parent,FilePurpose purpose,
    const std::filesystem::path& directory,const std::string& filename) {
    @autoreleasepool {
        bool saving=purpose==FilePurpose::SaveEsx || purpose==FilePurpose::SaveWav;
        NSSavePanel* panel=saving?[NSSavePanel savePanel]:[NSOpenPanel openPanel];
        NSString* message=nil;
        switch(purpose) {
            case FilePurpose::OpenEsx:message=@"Apri libreria ESX-1";break;
            case FilePurpose::OpenWav:message=@"Importa un WAV PCM a 16 bit";break;
            case FilePurpose::SaveEsx:message=@"Salva una copia ESX";break;
            case FilePurpose::SaveWav:message=@"Esporta il campione completo in WAV";break;
        }
        panel.message=message;
        // Validate the actual file format in the ESX/WAV reader, rather than
        // relying on LaunchServices declarations for uncommon extensions.
        panel.allowedContentTypes=@[];
        panel.allowsOtherFileTypes=YES;
        panel.treatsFilePackagesAsDirectories=NO;
        panel.canCreateDirectories=YES;
        if(!directory.empty()) panel.directoryURL=[NSURL fileURLWithPath:[NSString stringWithUTF8String:directory.u8string().c_str()] isDirectory:YES];
        if(saving) {
            panel.nameFieldStringValue=[NSString stringWithUTF8String:filename.c_str()];
            panel.canSelectHiddenExtension=NO;
            panel.extensionHidden=NO;
        } else {
            NSOpenPanel* open=(NSOpenPanel*)panel;
            open.canChooseDirectories=NO;open.canChooseFiles=YES;
            open.allowsMultipleSelection=NO;open.resolvesAliases=YES;
        }
        auto response=showPanel(panel,parent);
        if(response!=NSModalResponseOK || !panel.URL) return std::nullopt;
        return std::filesystem::u8path(panel.URL.path.UTF8String);
    }
}
