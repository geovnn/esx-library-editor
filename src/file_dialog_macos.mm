#include "file_dialog.hpp"
#import <AppKit/AppKit.h>

std::optional<std::filesystem::path> chooseFile(wxWindow*,FilePurpose purpose,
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
        if([panel runModal]!=NSModalResponseOK || !panel.URL) return std::nullopt;
        return std::filesystem::u8path(panel.URL.path.UTF8String);
    }
}
