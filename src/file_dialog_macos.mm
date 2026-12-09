#include "file_dialog.hpp"
#include <wx/weakref.h>
#include <wx/window.h>
#import <AppKit/AppKit.h>

void chooseFile(wxWindow* parent,FilePurpose purpose,FileCallback done,
    const std::filesystem::path& directory,const std::string& filename) {
    @autoreleasepool {
        bool saving=purpose==FilePurpose::SaveEsx || purpose==FilePurpose::SaveWav;
        NSSavePanel* panel=saving?[NSSavePanel savePanel]:[NSOpenPanel openPanel];
        NSString* message=nil;
        switch(purpose) {
            case FilePurpose::OpenEsx:message=@"Apri libreria ESX-1";break;
            case FilePurpose::OpenWav:message=@"Importa un WAV PCM a 16 bit";break;
            case FilePurpose::ReplaceWav:message=@"Sostituisci il campione con un WAV PCM a 16 bit";break;
            case FilePurpose::SaveEsx:message=@"Salva una copia ESX";break;
            case FilePurpose::SaveWav:message=@"Esporta il campione completo in WAV";break;
        }
        panel.message=message;
        // Validate the actual file format in the ESX/WAV reader, rather than
        // relying on LaunchServices declarations for uncommon extensions.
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
        auto* top=wxGetTopLevelParent(parent);
        NSView* view=top?top->GetHandle():nil;
        NSWindow* window=view.window;
        wxWeakRef<wxWindow> owner(parent);
        if(!window || window.attachedSheet) {
            if(owner) owner->CallAfter([done]{done(std::nullopt);});
            return;
        }
        // Accessibility actions can invoke a command while the app is in the
        // background. Give the native file panel an active, key parent window.
        [NSApp activate];
        [window makeKeyAndOrderFront:nil];
        // AppKit manages modality for the parent window. wxWindowDisabler
        // creates a separate Cocoa modal session and must not wrap this sheet.
        // Return to the application's main loop: AppKit must own the event
        // routing for this sheet and its nested Go to Folder panel.
        [panel beginSheetModalForWindow:window completionHandler:^(NSModalResponse response) {
            FileSelection selected;
            if(response==NSModalResponseOK && panel.URL)
                selected=std::filesystem::u8path(panel.URL.path.UTF8String);
            [panel orderOut:nil];
            // AppKit can still be dismissing the sheet during this callback.
            // Start the next wx dialog/action only after it has returned.
            if(owner) owner->CallAfter([done,selected]{done(selected);});
        }];
    }
}
