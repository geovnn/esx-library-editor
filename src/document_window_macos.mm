#include "document_window.hpp"
#include <wx/frame.h>
#include <wx/weakref.h>
#import <AppKit/AppKit.h>

namespace {
NSError* documentError(NSString* message) {
    return [NSError errorWithDomain:@"OpenElectribe.Document" code:1
        userInfo:@{NSLocalizedDescriptionKey:message}];
}
}

@interface ESXTitleDocument : NSDocument
@property(copy) BOOL (^available)(void);
@property(copy) void (^relocated)(NSURL*);
@property(copy) void (^saveCopy)(void);
@property BOOL contentEdited;
@end

@implementation ESXTitleDocument
// AppKit enables the full title popover only for modern document classes.
// AppKit saves Finder metadata by carrying forward the existing disk bytes.
// Sample edits are never serialized by this bridge.
+ (BOOL)autosavesInPlace { return YES; }
+ (BOOL)autosavesDrafts { return NO; }
+ (NSSet<NSString*>*)keyPathsForValuesAffectingDocumentEdited { return [NSSet setWithObject:@"contentEdited"]; }
+ (NSArray<NSString*>*)readableTypes { return @[@"local.openelectribe.esx"]; }
+ (NSArray<NSString*>*)writableTypes { return [self readableTypes]; }
- (NSString*)fileNameExtensionForType:(NSString*)type saveOperation:(NSSaveOperationType)operation { return @"esx"; }
- (NSString*)autosavingFileType { return self.fileType; }
- (void)autosaveWithImplicitCancellability:(BOOL)cancel completionHandler:(void (^)(NSError*))completion {
    [super autosaveWithImplicitCancellability:cancel completionHandler:^(NSError* error) {
        for(NSWindowController* controller in self.windowControllers)
            [controller setDocumentEdited:self.isDocumentEdited];
        if(completion) completion(error);
    }];
}
- (BOOL)isDocumentEdited { return self.contentEdited || [super isDocumentEdited]; }
- (BOOL)hasUndoManager { return NO; }
- (BOOL)readFromURL:(NSURL*)url ofType:(NSString*)type error:(NSError**)error {
    // The C++ document has already read and validated the complete ESX.
    return YES;
}
- (BOOL)isEntireFileLoaded { return YES; }
- (BOOL)validateUserInterfaceItem:(id<NSValidatedUserInterfaceItem>)item {
    SEL action=item.action;
    if(action==@selector(renameDocument:) || action==@selector(moveDocument:))
        return self.available && self.available();
    // Saving remains in the editor's verified copy workflow. Do not expose
    // NSDocument's unrelated revert, version, duplicate or locking workflows.
    if(action==@selector(saveDocument:) || action==@selector(saveDocumentAs:))
        return self.available && self.available();
    if(action==@selector(revertDocumentToSaved:) || action==@selector(browseDocumentVersions:)
        || action==@selector(duplicateDocument:) || action==@selector(lockDocument:)
        || action==@selector(unlockDocument:)) return NO;
    return self.available && self.available() && [super validateUserInterfaceItem:item];
}
- (void)saveDocument:(id)sender { if(self.available && self.available() && self.saveCopy) self.saveCopy(); }
- (void)saveDocumentAs:(id)sender { [self saveDocument:sender]; }
- (BOOL)writeToURL:(NSURL*)url ofType:(NSString*)type forSaveOperation:(NSSaveOperationType)operation
    originalContentsURL:(NSURL*)original error:(NSError**)error {
    if(operation!=NSAutosaveInPlaceOperation) {
        if(error) *error=documentError(@"Per conservare le modifiche usa File → Salva copia ESX…");
        return NO;
    }
    // Let AppKit apply the native popover's pending tags/metadata to its
    // staged replacement. Copy the on-disk bytes, never the edited ESX model.
    // AppKit provides originalContentsURL even if it has staged a backup.
    NSData* bytes=[NSData dataWithContentsOfURL:original ?: self.fileURL options:0 error:error];
    return bytes && [bytes writeToURL:url options:0 error:error];
}
- (void)moveToURL:(NSURL*)url completionHandler:(void (^)(NSError*))completion {
    // Title popover renames arrive here too. Move the existing on-disk file
    // without serializing unsaved samples or replacing an existing target.
    if(!self.available || !self.available()) {
        if(completion) completion(documentError(@"Completa prima l’operazione aperta nell’editor."));
        return;
    }
    if(!url.isFileURL || ![url.pathExtension.lowercaseString isEqualToString:@"esx"]) {
        if(completion) completion(documentError(@"Il nome della libreria deve mantenere l’estensione .esx."));
        return;
    }
    NSURL* source=self.fileURL;
    if([source.URLByStandardizingPath isEqual:url.URLByStandardizingPath]) {
        if(completion) completion(nil);
        return;
    }
    __block NSError* failure=nil;
    NSFileCoordinator* coordinator=[[NSFileCoordinator alloc] initWithFilePresenter:nil];
    [coordinator coordinateWritingItemAtURL:source options:NSFileCoordinatorWritingForMoving
        writingItemAtURL:url options:0 error:&failure byAccessor:^(NSURL* from,NSURL* to) {
        if(![[NSFileManager defaultManager] moveItemAtURL:from toURL:to error:&failure]) return;
        try {
            if(self.relocated) self.relocated(to);
        } catch(const std::exception& e) {
            NSError* rollback=nil;
            [[NSFileManager defaultManager] moveItemAtURL:to toURL:from error:&rollback];
            failure=rollback ?: documentError([NSString stringWithUTF8String:e.what()]);
            return;
        }
        [coordinator itemAtURL:from didMoveToURL:to];
        self.fileURL=to;
    }];
    if(completion) completion(failure);
}
@end

@interface ESXTitleWindowController : NSWindowController <NSUserInterfaceValidations>
@end
@implementation ESXTitleWindowController
- (void)renameDocument:(id)sender { [self.document renameDocument:sender]; }
- (void)moveDocument:(id)sender { [self.document moveDocument:sender]; }
- (BOOL)validateUserInterfaceItem:(id<NSValidatedUserInterfaceItem>)item {
    return [self.document validateUserInterfaceItem:item];
}
@end

namespace {
class MacDocumentWindow final : public DocumentWindow {
    ESXTitleDocument* document_;
    NSWindowController* controller_;
    __weak NSWindow* window_;
    __weak NSResponder* previousNext_;
    wxWeakRef<wxFrame> frame_;
public:
    MacDocumentWindow(wxFrame* frame,const std::filesystem::path& file,std::function<bool()> available,
        std::function<void(const std::filesystem::path&)> relocated,std::function<void()> saveCopy) {
        frame_=frame;
        NSView* view=frame->GetHandle(); window_=view.window;
        NSURL* url=[NSURL fileURLWithPath:[NSString stringWithUTF8String:file.u8string().c_str()]];
        document_=[[ESXTitleDocument alloc] initWithContentsOfURL:url ofType:@"local.openelectribe.esx" error:nil];
        document_.available=^BOOL { return available(); };
        document_.relocated=^(NSURL* url) { relocated(std::filesystem::u8path(url.path.UTF8String)); };
        document_.saveCopy=^{saveCopy();};
        // Preserve wx's NSWindow delegate: it controls closing, sizing and
        // event delivery. NSWindowController supplies only document services.
        id delegate=window_.delegate;
        previousNext_=window_.nextResponder;
        controller_=[[ESXTitleWindowController alloc] initWithWindow:window_];
        window_.delegate=delegate;
        [document_ addWindowController:controller_];
        window_.nextResponder=controller_;
        controller_.nextResponder=previousNext_;
        [[NSDocumentController sharedDocumentController] addDocument:document_];
        window_.releasedWhenClosed=NO;
    }
    ~MacDocumentWindow() override {
        document_.available=nil; document_.relocated=nil; document_.saveCopy=nil;
        [[NSDocumentController sharedDocumentController] removeDocument:document_];
        window_.nextResponder=previousNext_;
        [document_ removeWindowController:controller_];
        controller_.window=nil;
    }
    void update(const std::filesystem::path& file,bool modified) override {
        NSURL* url=[NSURL fileURLWithPath:[NSString stringWithUTF8String:file.u8string().c_str()]];
        if(![document_.fileURL isEqual:url]) document_.fileURL=url;
        document_.contentEdited=modified;
        [controller_ synchronizeWindowTitleWithDocumentName];
        window_.documentEdited=document_.isDocumentEdited;
    }
    void rename() override { if(document_.available()) [document_ renameDocument:nil]; }
    void move() override { if(document_.available()) [document_ moveDocument:nil]; }
    void flushMetadata(std::function<void(bool)> done) override {
        wxWeakRef<wxFrame> owner=frame_;
        ESXTitleDocument* native=document_;
        [native autosaveWithImplicitCancellability:NO completionHandler:^(NSError* error) {
            if(error) [native presentError:error];
            bool ok=error==nil;
            if(owner) owner->CallAfter([done,ok]{done(ok);});
        }];
    }
};
}

std::unique_ptr<DocumentWindow> DocumentWindow::create(wxFrame* frame,const std::filesystem::path& file,
    std::function<bool()> available,std::function<void(const std::filesystem::path&)> relocated,
    std::function<void()> saveCopy) {
    return std::make_unique<MacDocumentWindow>(frame,file,std::move(available),std::move(relocated),std::move(saveCopy));
}
